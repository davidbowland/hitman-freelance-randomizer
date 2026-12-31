// Suspect look marks and tell checks (see SuspectLooks.h). Every raw engine read follows the guard pattern in Guard.h;
// the decisions are fr::looks' (qol/core/SuspectLooks.h), fr::tells' (qol/core/SuspectTells.h) and fr::view's
// (qol/core/SuspectView.h).

#include "SuspectLooks.h"

#include "ActorReads.h"
#include "EngineText.h"  // FaultText
#include "EntityReads.h" // ReadPosition
#include "EntityWalk.h"  // FindSetupBrickEntities, LocateProperty, ReadEngineBytes, ReadProperty
#include "Guard.h"
#include "KeywordReads.h"
#include "ModLog.h"
#include "QolLogTopics.h"
#include "SceneKinds.h" // fr::IsShowdownScene
#include "SceneOf.h"

#include "HudNotice.h" // fr::HudNoticeFontScale
#include "../core/KeywordHolders.h"

#include <Functions.h>
#include <Globals.h>
#include <IModSDK.h>

#include <Glacier/ZActor.h>
#include <Glacier/ZCameraEntity.h>
#include <Glacier/ZCollision.h>
#include <Glacier/ZMath.h>

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <span>
#include <string_view>

namespace {

using fr::looks::Look;

constexpr std::string_view kTag = "suspect marks";
constexpr uint64_t kPhotoModeId = 0x6c7e3b1d473caa51ull; // IsPhotoModeActive, in the evergreen_setup brick
constexpr double kNameReadGap = 5.0; // s between keyword name reads while the look keywords are missing
constexpr size_t kMaxNameReads = 6;  // such reads per scene

// Green and red fills, white strokes, a dark outline; the fallback's text on black at 60%.
const ImU32 kHasFill = IM_COL32(47, 158, 91, 255);
const ImU32 kLacksFill = IM_COL32(198, 40, 40, 255);
const ImU32 kOutline = IM_COL32(0, 0, 0, 179);
const ImU32 kTextBack = IM_COL32(0, 0, 0, 153);

using Clock = std::chrono::steady_clock;

int64_t SteadyNow() {
    return Clock::now().time_since_epoch().count();
}

double SteadySeconds() {
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

// --- The camera ---

struct CameraOut {
    ZEntityType** entity;
};

__declspec(noinline) void CameraOf(CameraOut* p_Out) {
    ZCameraEntity* const s_Camera = Functions::GetCurrentCamera->Call();

    if (!s_Camera)
        return;

    p_Out->entity = &static_cast<ZEntityImpl*>(s_Camera)->m_pEntityType;
}

__declspec(noinline) DWORD SafeCamera(CameraOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        CameraOf(p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// The current camera's position (its cached transform, never refreshed: no write), or why not.
struct CameraRead {
    std::optional<fr::looks::Vec3> at;
    std::string_view why;       // with no position
    uint32_t cameraFault = 0;   // GetCurrentCamera faulted
    uint32_t positionFault = 0; // reading its transform faulted
};

CameraRead ReadCamera() {
    CameraRead s_Read;
    CameraOut s_Camera {};

    if (!Functions::GetCurrentCamera) {
        s_Read.why = "no current camera";
        return s_Read;
    }

    if (const DWORD s_Code = SafeCamera(&s_Camera)) {
        s_Read.cameraFault = s_Code;
        s_Read.why = "reading the current camera faulted";
        return s_Read;
    }

    if (!s_Camera.entity) {
        s_Read.why = "no current camera";
        return s_Read;
    }

    const PositionRead s_Eye = ReadPosition(s_Camera.entity, false);
    s_Read.positionFault = s_Eye.faultCode;

    if (!s_Eye.at) {
        s_Read.why = "the camera's position is not readable";
        return s_Read;
    }

    s_Read.at = fr::looks::Vec3 {s_Eye.at->x, s_Eye.at->y, s_Eye.at->z};
    return s_Read;
}

// --- The ray ---

struct RayCall {
    const ZRayQueryInput* input;
    ZRayQueryOutput* output;
    bool noManager;
    bool returned; // RayCastClosestHit's result
};

__declspec(noinline) void CastRayOf(RayCall* p_Call) {
    ZCollisionManager* const s_Manager = Globals::CollisionManager ? *Globals::CollisionManager : nullptr;

    if (!s_Manager) {
        p_Call->noManager = true;
        return;
    }

    p_Call->returned = s_Manager->RayCastClosestHit(*p_Call->input, p_Call->output);
}

__declspec(noinline) DWORD SafeCastRay(RayCall* p_Call) {
    DWORD s_Code = 0;

    __try {
        CastRayOf(p_Call);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// p_Entity or one of its logical parents is p_Ancestor.
bool IsPartOf(ZEntityType** p_Entity, ZEntityType** p_Ancestor) {
    for (int i = 0; p_Entity && p_Ancestor && i < 10; ++i) {
        if (p_Entity == p_Ancestor)
            return true;

        ZEntityType** s_Parent = nullptr;

        if (ReadLogicalParent(p_Entity, &s_Parent))
            return false;

        p_Entity = s_Parent;
    }

    return false;
}

float Distance(const fr::looks::Vec3& p_A, const fr::looks::Vec3& p_B) {
    return std::hypot(p_A.x - p_B.x, p_A.y - p_B.y, p_A.z - p_B.z);
}

std::string LookNames(const std::vector<Look>& p_Looks) {
    std::string s_Out;

    for (const Look s_Look : p_Looks)
        s_Out += fmt::format("{}{}", s_Out.empty() ? "" : ", ", fr::looks::LookName(s_Look));

    return s_Out;
}

// --- Drawing ---

ImVec2 ToImVec2(const fr::looks::ScreenPoint& p_Point) {
    return {p_Point.x, p_Point.y};
}

void DrawMark(ImDrawList* p_Draw, bool p_Has, const fr::looks::ScreenPoint& p_Center, float p_Diameter,
              float p_ViewHeight) {
    const fr::looks::MarkShape s_Shape = fr::looks::ShapeOfMark(p_Has, p_Center, p_Diameter, p_ViewHeight);

    if (!(s_Shape.radius > 0.0f))
        return;

    p_Draw->AddCircleFilled(ToImVec2(s_Shape.center), s_Shape.radius, p_Has ? kHasFill : kLacksFill);
    p_Draw->AddCircle(ToImVec2(s_Shape.center), s_Shape.radius, kOutline, 0, s_Shape.outline);

    for (const fr::looks::MarkShape::Stroke& s_Stroke : s_Shape.strokes) {
        std::array<ImVec2, 3> s_Points {};

        for (size_t i = 0; i < s_Stroke.size(); ++i)
            s_Points[i] = ToImVec2(s_Stroke[i]);

        p_Draw->AddPolyline(s_Points.data(), static_cast<int>(s_Stroke.size()), IM_COL32_WHITE, s_Shape.stroke);

        // Round ends and joints.
        for (size_t i = 0; i < s_Stroke.size(); ++i)
            p_Draw->AddCircleFilled(s_Points[i], s_Shape.stroke / 2.0f, IM_COL32_WHITE);
    }
}

} // namespace

// --- Entry points ---

void SuspectLookMarks::OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    // A load begins: a restart may come without a scene clear.
    if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded)
        Forget();

    if (!p_Context || p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
        return;

    Contained(kTag, "loading stage", [&] {
        m_Playing = fr::IsShowdownScene(SceneOf(p_Context));

        if (m_Playing && m_On.load(std::memory_order_relaxed))
            LogTo(fr::topics::Loadout, "suspect marks: a showdown: on{}{}",
                  m_RaysOff ? "; no marks (a ray faulted earlier this session)" : "",
                  m_CameraOff ? "; no marks (reading the camera faulted earlier this session)" : "");
    });
}

void SuspectLookMarks::OnSceneClear(const SceneClear&) noexcept {
    Forget();
}

void SuspectLookMarks::Forget() {
    m_Playing = false;
    m_CameraUp.store(false, std::memory_order_relaxed);
    m_PinsOn.store(false, std::memory_order_relaxed);
    m_CameraActor.store(nullptr, std::memory_order_relaxed);
    m_BoxPinLogged.store(false, std::memory_order_relaxed);
    Contained(kTag, "forget", [&] {
        m_Scene = Scene();
        ++m_Generation;
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache = Cache();
        m_Seen = Seen();
    });
}

void SuspectLookMarks::OnFrame(double) noexcept {
    m_LastTick.store(SteadyNow(), std::memory_order_relaxed);

    if (!m_Playing)
        return;

    // Off: no lock, no work. Draw shows nothing while the setting is off; the marks are cleared when it comes on.
    if (!m_On.load(std::memory_order_relaxed)) {
        m_WasOff = true;
        m_CameraUp.store(false, std::memory_order_relaxed);
        m_PinsOn.store(false, std::memory_order_relaxed);
        return;
    }

    if (m_WasOff) {
        m_WasOff = false;
        // The camera may have been handed another since.
        m_CameraActor.store(nullptr, std::memory_order_relaxed);
        Contained(kTag, "on", [&] { Clear("the setting was off"); });
    }

    m_PinsOn.store(true, std::memory_order_relaxed);

    const bool s_Ok = Contained(kTag, "tick", [&] {
        const double s_Now = SteadySeconds();
        std::optional<Origins> s_Origins; // the poll's read, when it got that far

        if (m_Scene.poll.Due(s_Now)) {
            Poll(s_Now, &s_Origins);
        }
        else if (m_CameraUp.load(std::memory_order_relaxed) && ReadPhoto() != true) {
            // One byte (or its getter) a frame: the marks go the frame after the camera comes down.
            m_CameraUp.store(false, std::memory_order_relaxed);
            Clear("the camera is down");
        }

        // After the poll, so the origins follow the list it may have just rebuilt; the poll's own read when it made
        // one, so Draw projects the origins the rays were cast to.
        if (m_CameraUp.load(std::memory_order_relaxed))
            PublishOrigins(s_Origins ? *s_Origins : ReadOrigins());

        // Before the search, so one frame has a slice of only one of them.
        PollView(s_Now);
        SearchTells();
        LogPick(s_Now);
    });

    if (!s_Ok)
        Contained(kTag, "clear", [&] { Clear("the poll failed"); });
}

void SuspectLookMarks::Fault(const char* p_Step, uint32_t p_Code) {
    Fault(p_Step, FaultText(p_Code));
}

void SuspectLookMarks::Fault(const char* p_Step, const std::string& p_Why) {
    if (m_Scene.faults.insert(p_Step).second)
        LogTo(fr::topics::Loadout, "suspect marks: {} {}; logged once per scene", p_Step, p_Why);
}

// --- The poll ---

void SuspectLookMarks::Poll(double p_Now, std::optional<Origins>* p_Origins) {
    if (!m_Scene.photoSearched)
        FindPhoto();

    const std::optional<bool> s_Photo = ReadPhoto();
    m_CameraUp.store(s_Photo.value_or(false), std::memory_order_relaxed);

    if (!s_Photo) {
        Clear("IsPhotoModeActive is not readable");
        return;
    }

    // No looks reads or rays while the camera is down.
    if (!*s_Photo) {
        Clear("the camera is down");
        return;
    }

    if (m_RaysOff) {
        Clear("a ray faulted earlier this session, so no rays");
        return;
    }

    ReadLookIds(p_Now);

    if (m_Scene.lookIds.empty()) {
        Clear("the look keywords are not registered");
        return;
    }

    RefreshSuspects(p_Now);

    if (m_Scene.suspects.empty()) {
        Clear("no suspects found");
        return;
    }

    // An uncounted suspect could be the one in the reticle beside the picked one.
    if (m_Scene.overCap) {
        Clear(fmt::format("more than {} suspects, so some are not counted", fr::looks::kMaxSuspects));
        return;
    }

    ReadLooks(p_Now);
    std::vector<Look> s_Clues;

    if (const std::optional<std::string> s_NoClues = LeaderClues(&s_Clues)) {
        Clear(*s_NoClues);
        return;
    }

    if (m_CameraOff) {
        Clear("reading the current camera faulted earlier this session");
        return;
    }

    const CameraRead s_Camera = ReadCamera();
    NoteCameraFaults(s_Camera.cameraFault, s_Camera.positionFault);

    if (!s_Camera.at) {
        Clear(std::string(s_Camera.why));
        return;
    }

    const fr::looks::Vec3& s_From = *s_Camera.at;

    // Which suspects the render thread saw in the circle on any frame since the last poll, taken so the next poll
    // starts afresh. Seen is for the list last published to Cache, used while fresh; each suspect of this list finds
    // its reading by entity, so a rescan that changed the list keeps the gates of those still on it. Else none in the
    // circle. The confirmed ones are matched the same way.
    Seen s_Seen;
    {
        std::lock_guard s_Lock(m_CacheMutex);
        s_Seen = m_Seen;
        m_Seen.inCircle = {};
    }

    const bool s_SeenUsable =
        fr::looks::ReadingUsable(s_Seen.generation, s_Seen.at, m_Scene.publishedGeneration, p_Now);
    const size_t s_Count = std::min(m_Scene.suspects.size(), fr::looks::kMaxSuspects);
    FlagPerSuspect s_SeenInCircle {};
    FlagPerSuspect s_Confirmed {}; // in confirmed plain view, in this list

    for (size_t i = 0; s_SeenUsable && i < s_Count; ++i) {
        const Suspect& s_Suspect = m_Scene.suspects[i];

        for (size_t j = 0; j < std::min(s_Seen.count, m_Scene.publishedCount); ++j) {
            const Published& s_Was = m_Scene.published[j];

            if (s_Was.entity == s_Suspect.entity && s_Was.actor == s_Suspect.actor) {
                s_SeenInCircle[i] = s_Seen.inCircle[j];
                // pickable is still the last poll's: false when that poll stopped early or the marks were cleared
                // since. The reading may then be from before the camera went down, of suspects no longer in view, so
                // none of them earns anything.
                s_Confirmed[i] = m_Scene.pickable && s_Seen.picked.confirmed[j];
                break;
            }
        }
    }

    PollTells(s_Clues, s_Confirmed);

    // The same origins PublishOrigins hands Draw this tick.
    const Origins& s_Origins = p_Origins->emplace(ReadOrigins());

    // Each suspect (standing, knocked out or dead) in the circle within range: rays up its body until one is clear,
    // debounced. Any other gets its gate reset, so a return waits for rays and the settle again.
    for (size_t i = 0; i < s_Count; ++i) {
        Suspect& s_Suspect = m_Scene.suspects[i];
        s_Suspect.marks = {};

        for (const fr::looks::Mark& s_Mark : fr::looks::Marks(s_Clues, s_Suspect.looks))
            s_Suspect.marks.push_back(s_Mark);

        s_Suspect.sight = fr::looks::Sight::Unjudged;
        s_Suspect.clearNow = false;

        const std::optional<fr::looks::Vec3>& s_At = s_Origins[i];

        if (!s_SeenInCircle[i] || !s_At) {
            s_Suspect.gate.Reset();
            continue;
        }

        const fr::looks::Vec3 s_Origin = *s_At;
        const float s_Meters = Distance(s_From, {s_Origin.x, s_Origin.y, s_Origin.z + 1.0f});

        if (s_Meters > fr::looks::kSightRangeMeters) {
            s_Suspect.sight = fr::looks::Sight::OutOfRange;
            s_Suspect.gate.Reset();
            continue;
        }

        bool s_Clear = false;

        for (const float s_Height : fr::looks::kRayHeights) {
            s_Clear = RayClear(s_From, {s_Origin.x, s_Origin.y, s_Origin.z + s_Height}, s_Suspect.entity);

            if (m_RaysOff) {
                Clear("a ray faulted, so no rays");
                return;
            }

            if (s_Clear)
                break;
        }

        s_Suspect.gate.Update(p_Now, s_Clear, s_Meters);
        s_Suspect.sight = fr::looks::Sight::Judged;
        s_Suspect.clearNow = s_Clear;
    }

    m_Scene.pickable = true;
    m_Scene.publishedGeneration = m_Generation;
    m_Scene.publishedCount = s_Count;

    for (size_t i = 0; i < s_Count; ++i)
        m_Scene.published[i] = {m_Scene.suspects[i].entity, m_Scene.suspects[i].actor};

    const std::optional<size_t> s_Box = BoxIndex(); // in this list
    std::lock_guard s_Lock(m_CacheMutex);
    // A new list: the old list's origins are replaced by this tick's, so Draw projects the new list's suspects even
    // before PublishOrigins.
    const bool s_NewList = m_Cache.generation != m_Generation || m_Cache.count != s_Count;
    m_Cache.generation = m_Generation;
    m_Cache.pickable = true;
    m_Cache.count = s_Count;
    m_Cache.box = s_Box;

    for (size_t i = 0; i < s_Count; ++i) {
        const Suspect& s_Suspect = m_Scene.suspects[i];
        CachedSuspect& s_Out = m_Cache.suspects[i];

        if (s_NewList)
            s_Out.origin = s_Origins[i];

        s_Out.sight = s_Suspect.sight;
        s_Out.visible = s_Suspect.gate.Shown();
        s_Out.clearNow = s_Suspect.clearNow;
        s_Out.marks = s_Suspect.marks;
        s_Out.tellChecks = s_Suspect.tellChecks;
    }
}

// --- The tells ---

TellReads& SuspectLookMarks::Tells() {
    if (!m_Scene.tells)
        m_Scene.tells.emplace([this](const char* p_Step, const std::string& p_Why) { Fault(p_Step, p_Why); });

    return *m_Scene.tells;
}

// A slice of the search for the tells' bools and the suspects logic, every frame the camera is up until it is done.
// Contained by itself, so nothing here clears the look marks.
void SuspectLookMarks::SearchTells() {
    if (m_Scene.tellsSearched || !m_CameraUp.load(std::memory_order_relaxed))
        return;

    bool s_Done = true; // also when the slice fails: the polls use what was found before

    Contained(kTag, "tell search", [&] {
        s_Done = Tells().SearchSlice();

        if (!s_Done)
            return;

        const TellReads::Found& s_Found = Tells().Result();
        LogTo(fr::topics::Loadout,
              "suspect marks: tells: {} target dramas ({} with no number), {} organizer dramas; {} bools ({} read "
              "through a getter), {} left out; {:.2f} ms over {} frames, {:.2f} ms at most",
              s_Found.targetDramas, s_Found.unnumbered, s_Found.organizerDramas, s_Found.bools, s_Found.getters,
              s_Found.missing, s_Found.seconds * 1'000.0, s_Found.slices, s_Found.worstSlice * 1'000.0);
    });

    m_Scene.tellsSearched = s_Done;
}

// Notes what each suspect in the game's view, or confirmed by our own check, is seen doing, then works out every
// suspect's tell checks for the rows the camera lists. Contained by itself, so nothing here clears the look marks.
void SuspectLookMarks::PollTells(const std::vector<Look>& p_Clues, const FlagPerSuspect& p_Confirmed) {
    for (Suspect& s_Suspect : m_Scene.suspects)
        s_Suspect.tellChecks = {};

    Contained(kTag, "tells", [&] {
        const std::span<const fr::view::Helper> s_Helpers =
            m_Scene.helpers ? std::span<const fr::view::Helper>(*m_Scene.helpers) : std::span<const fr::view::Helper>();

        for (size_t i = 0; i < std::min(m_Scene.suspects.size(), p_Confirmed.size()); ++i) {
            if (fr::view::SeenByAny(m_Scene.suspects[i].entity, p_Confirmed[i], s_Helpers))
                NoteActs(i);
        }

        const std::optional<fr::tells::Rows> s_Rows = ReadRows(p_Clues);

        if (!s_Rows)
            return;

        for (Suspect& s_Suspect : m_Scene.suspects) {
            if (s_Suspect.targetNumber)
                s_Suspect.tellChecks = fr::tells::RowChecks(*s_Rows, m_Scene.notes.Of(*s_Suspect.targetNumber));
        }
    });
}

// p_Index: the suspect's place in the list. Its acts are noted whether the camera lists them or not, so a row revealed
// later has its check.
void SuspectLookMarks::NoteActs(size_t p_Index) {
    const Suspect& s_Suspect = m_Scene.suspects[p_Index];
    const fr::tells::Viewing s_Viewing {.alive = s_Suspect.alive, .target = s_Suspect.targetNumber};

    // Not read for a suspect who can earn nothing.
    if (!s_Viewing.alive || !s_Viewing.target)
        return;

    const fr::tells::ActSet s_New =
        fr::tells::Earn(m_Scene.notes, s_Viewing, Tells().Performing(*s_Viewing.target, s_Suspect.entity));

    for (size_t i = 0; i < fr::tells::kActCount; ++i) {
        if (const auto s_Act = static_cast<fr::tells::Act>(i); s_New.Has(s_Act))
            LogTo(fr::topics::Loadout, "suspect marks: suspect {} of {} (target {}) seen: {}", p_Index + 1,
                  m_Scene.suspects.size(), *s_Viewing.target, fr::tells::ActName(s_Act));
    }
}

// The camera's agenda and tell rows; none when unreadable or not to be trusted. Logged on change, a refusal once.
std::optional<fr::tells::Rows> SuspectLookMarks::ReadRows(const std::vector<Look>& p_Clues) {
    const std::optional<std::array<int8_t, 7>> s_Bytes = Tells().RowBytes();

    if (!s_Bytes)
        return std::nullopt;

    const std::optional<fr::tells::Rows> s_Rows = fr::tells::ParseRows(*s_Bytes, p_Clues);

    if (!s_Rows) {
        if (m_Scene.faults.insert("rows not used").second) {
            std::string s_Read;
            std::string s_Listed;

            for (const int8_t s_Byte : *s_Bytes)
                s_Read += fmt::format(" {}", static_cast<int>(s_Byte));

            for (const Look s_Look : p_Clues)
                s_Listed += fmt::format(" {}", static_cast<int>(s_Look));

            LogTo(fr::topics::Loadout,
                  "suspect marks: the camera's rows are not used, so no tell checks: agenda, two tells and four looks "
                  "read{}; the clue list is{} ({}); logged once per scene",
                  s_Read, s_Listed, LookNames(p_Clues));
        }

        return std::nullopt;
    }

    std::string s_Text;

    for (const std::optional<fr::tells::Act>& s_Act : s_Rows->acts)
        s_Text += fmt::format("{}{}", s_Text.empty() ? "" : ", ",
                              s_Act ? fr::tells::ActName(*s_Act) : std::string_view("none"));

    if (s_Text != m_Scene.loggedRows) {
        m_Scene.loggedRows = s_Text;
        LogTo(fr::topics::Loadout, "suspect marks: the camera's agenda and tell rows: {}", s_Text);
    }

    return s_Rows;
}

// --- The camera's own view ---

// Any thread, for every output pin of a showdown: the id first, as nearly all are others'.
bool SuspectLookMarks::OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) {
    if (!IsBoxActorPin(p_PinId) || !p_Entity.m_pObj || m_BoxPinOff.load(std::memory_order_relaxed))
        return false;

    Contained(kTag, "the camera's actor pin", [&] {
        const BoxActorRead s_Read = ReadBoxActor(p_Entity, p_Data);

        if (s_Read.fault) {
            m_CameraActor.store(nullptr, std::memory_order_relaxed);

            if (!m_BoxPinOff.exchange(true, std::memory_order_relaxed))
                LogTo(fr::topics::Loadout,
                      "suspect marks: reading the actor the camera was handed {}; not read again this session",
                      FaultText(s_Read.fault));

            return;
        }

        if (!s_Read.sent)
            return;

        m_CameraActor.store(s_Read.actor, std::memory_order_relaxed);

        if (!s_Read.why.empty() && !m_BoxPinLogged.exchange(true, std::memory_order_relaxed))
            LogTo(fr::topics::Loadout, "suspect marks: the actor the camera was handed: {}; logged once per scene",
                  s_Read.why);
    });
    return false;
}

// The tagging helpers once the search is done, then 10 times a second who the game has in view and whom the STATUS box
// is about. Contained by itself: when it fails, the marks go by our own pick.
void SuspectLookMarks::PollView(double p_Now) {
    if (!m_Scene.tellsSearched || !m_CameraUp.load(std::memory_order_relaxed))
        return;

    const bool s_Ok = Contained(kTag, "the camera's view", [&] {
        if (!m_Scene.viewSearched) {
            FindView();
            return;
        }

        if (!m_Scene.view || !m_Scene.viewPoll.Due(p_Now))
            return;

        m_Scene.helpers = m_Scene.view->Read();

        if (!m_Scene.helpers) {
            StopView();
            return;
        }

        m_Scene.box.Update(p_Now,
                           fr::view::BoxSuspect(*m_Scene.helpers, m_CameraActor.load(std::memory_order_relaxed)));
        const std::optional<size_t> s_Box = BoxIndex();
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache.box = s_Box;
    });

    if (!s_Ok)
        StopView();
}

// A slice of the lookup of the tagging helpers. Logs once per scene what it found.
void SuspectLookMarks::FindView() {
    const TellReads::SuspectsLogic& s_Logic = Tells().Logic();

    if (s_Logic.entity) {
        if (!m_Scene.view)
            m_Scene.view.emplace([this](const char* p_Step, const std::string& p_Why) { Fault(p_Step, p_Why); });

        if (!m_Scene.view->FindSlice(s_Logic))
            return;

        if (!m_Scene.view->Usable())
            m_Scene.view.reset();
    }

    m_Scene.viewSearched = true;
    LogTo(fr::topics::Loadout, "suspect marks: the suspects logic {}; {}", s_Logic.entity ? "found" : "not found",
          m_Scene.view ? fmt::format("its {} tagging helpers are readable: the marks follow the camera's STATUS box",
                                     kViewHelpers)
                       : std::string("no view of the camera's STATUS box: the marks go by our own pick"));
}

// Nobody in the game's view, and nobody in the box.
void SuspectLookMarks::DropView() {
    m_Scene.helpers.reset();
    m_Scene.box = {};
    std::lock_guard s_Lock(m_CacheMutex);
    m_Cache.box.reset();
}

// After a failure: the box is not followed again this scene.
void SuspectLookMarks::StopView() {
    m_Scene.viewSearched = true;
    m_Scene.view.reset();
    DropView();
    LogTo(fr::topics::Loadout, "suspect marks: the camera's STATUS box is no longer followed: the marks go by our own "
                               "pick for the rest of the scene");
}

// The place in the suspect list of the one the STATUS box is about.
std::optional<size_t> SuspectLookMarks::BoxIndex() const {
    std::array<fr::view::Actor, fr::looks::kMaxSuspects> s_Actors {};
    const size_t s_Count = std::min(m_Scene.suspects.size(), s_Actors.size());

    for (size_t i = 0; i < s_Count; ++i)
        s_Actors[i] = m_Scene.suspects[i].entity;

    return fr::view::IndexOf(std::span<const fr::view::Actor>(s_Actors.data(), s_Count), m_Scene.box.Shown());
}

SuspectLookMarks::Origins SuspectLookMarks::ReadOrigins() {
    const size_t s_Count = std::min(m_Scene.suspects.size(), fr::looks::kMaxSuspects);
    Origins s_Origins {};

    for (size_t i = 0; i < s_Count; ++i) {
        const PositionRead s_At = ReadPosition(m_Scene.suspects[i].entity, false);

        if (s_At.faultCode)
            Fault("reading a suspect's position", s_At.faultCode);

        if (s_At.at)
            s_Origins[i] = fr::looks::Vec3 {s_At.at->x, s_At.at->y, s_At.at->z};
    }

    return s_Origins;
}

// Every frame while the camera is up: each listed suspect's origin (ReadOrigins), for Draw to project. A suspect whose
// origin is unreadable is not projected, so not in the reticle.
void SuspectLookMarks::PublishOrigins(const Origins& p_Origins) {
    const size_t s_Count = std::min(m_Scene.suspects.size(), fr::looks::kMaxSuspects);
    std::lock_guard s_Lock(m_CacheMutex);

    // A list the poll has not judged yet is not pickable: its marks and sight would be another list's.
    if (m_Cache.generation != m_Generation || m_Cache.count != s_Count)
        m_Cache.pickable = false;

    for (size_t i = 0; i < s_Count; ++i)
        m_Cache.suspects[i].origin = p_Origins[i];
}

// Every frame while marks may show: what Draw last found in the reticle and drew, to the log, when it is for this
// list, fresh and changed.
void SuspectLookMarks::LogPick(double p_Now) {
    if (!m_Scene.pickable)
        return;

    Seen s_Seen;
    {
        std::lock_guard s_Lock(m_CacheMutex);
        s_Seen = m_Seen;
    }

    if (!fr::looks::ReadingUsable(s_Seen.generation, s_Seen.at, m_Generation, p_Now))
        return;

    // The drawn suspect's checks and X count, so a change in them is logged too.
    const std::optional<size_t>& s_Suspect = s_Seen.drawn.suspect;
    size_t s_Checks = 0;
    size_t s_MarkCount = 0;

    if (s_Suspect && *s_Suspect < m_Scene.suspects.size()) {
        const MarkList& s_List = m_Scene.suspects[*s_Suspect].marks;
        s_Checks = static_cast<size_t>(
            std::count_if(s_List.begin(), s_List.end(), [](const fr::looks::Mark& p_Mark) { return p_Mark.has; }));
        s_MarkCount = s_List.size();
    }

    const PickKey s_Key {s_Seen.picked, s_Seen.drawn, m_Scene.suspects.size(), s_Checks, s_MarkCount - s_Checks};

    if (m_Scene.pickKey != s_Key) {
        m_Scene.pickKey = s_Key;
        const std::string s_Shown = fmt::format(
            "shown for suspect {} of {} ({}): {} checks, {} X", s_Suspect.value_or(0) + 1, m_Scene.suspects.size(),
            s_Seen.drawn.fromBox ? "the camera's STATUS box" : "our own pick", s_Checks, s_MarkCount - s_Checks);

        constexpr const char* kLooksUnread = "none: the looks of the suspect in view are not read";

        // The box's suspect, whatever our pick says.
        if (s_Seen.drawn.fromBox) {
            m_Scene.pickLine = s_MarkCount > 0 ? s_Shown : kLooksUnread;
        }
        else {
            switch (s_Seen.picked.pick) {
                case fr::looks::Pick::Sole: m_Scene.pickLine = s_Shown; break;
                case fr::looks::Pick::NoneInCircle: m_Scene.pickLine = "none: no suspect in the reticle"; break;
                case fr::looks::Pick::OutOfRange:
                    m_Scene.pickLine =
                        fmt::format("none: no suspect in the reticle within {:.0f} m", fr::looks::kSightRangeMeters);
                    break;
                case fr::looks::Pick::TwoOrMore: m_Scene.pickLine = TwoOrMoreLine(s_Seen); break;
                case fr::looks::Pick::NotSeenYet:
                    m_Scene.pickLine = "none: no suspect in the reticle in plain view yet";
                    break;
                case fr::looks::Pick::LooksUnread: m_Scene.pickLine = kLooksUnread; break;
            }
        }
    }

    // Offered every frame: MarksLog writes it once it is the last line and its gap has passed.
    LogMarks(m_Scene.pickLine);
}

// With two or more suspects in the reticle: which they are, and the tell checks shown for all of them, if any.
std::string SuspectLookMarks::TwoOrMoreLine(const Seen& p_Seen) const {
    constexpr std::array<std::string_view, 3> kRowNames {"agenda", "first tell", "second tell"};
    std::string s_Who;
    std::string s_Rows;

    for (size_t i = 0; i < p_Seen.picked.maybeSeen.size(); ++i) {
        if (p_Seen.picked.maybeSeen[i])
            s_Who += fmt::format("{}{}", s_Who.empty() ? "" : ", ", i + 1);
    }

    for (size_t r = 0; r < p_Seen.drawn.tellChecks.size(); ++r) {
        if (p_Seen.drawn.tellChecks[r])
            s_Rows += fmt::format("{}{}", s_Rows.empty() ? "" : ", ", kRowNames[r]);
    }

    if (s_Rows.empty())
        return fmt::format("none: suspects {} of {} in the reticle in plain view, or coming into it, and no tell check "
                           "to show for all of them",
                           s_Who, m_Scene.suspects.size());

    return fmt::format("shown for suspects {} of {} together: tell checks on the rows all of them earned ({}), no look "
                       "marks",
                       s_Who, m_Scene.suspects.size(), s_Rows);
}

// Game-thread camera faults: one reading the current camera stops camera reads for the session; one reading its
// position is logged once per scene.
void SuspectLookMarks::NoteCameraFaults(uint32_t p_CameraFault, uint32_t p_PositionFault) {
    if (p_CameraFault) {
        m_CameraOff = true;
        LogTo(fr::topics::Loadout, "suspect marks: reading the current camera {}; not read again this session",
              FaultText(p_CameraFault));
    }

    if (p_PositionFault)
        Fault("reading the camera's position", p_PositionFault);
}

void SuspectLookMarks::FindPhoto() {
    m_Scene.photoSearched = true;
    ZEntitySceneContext* const s_Context = CurrentSceneContext();

    if (!s_Context) {
        LogTo(fr::topics::Loadout, "suspect marks: no scene context; IsPhotoModeActive not looked up");
        return;
    }

    const std::array<uint64_t, 1> s_Ids {kPhotoModeId};
    std::vector<ZEntityType**> s_Found;

    if (const std::string s_Why = FindSetupBrickEntities(s_Context->m_aLoadedBricks, s_Ids, s_Found); !s_Why.empty())
        LogTo(fr::topics::Loadout, "suspect marks: IsPhotoModeActive: {}", s_Why);

    ZEntityType** const s_Entity = s_Found.empty() ? nullptr : s_Found[0];

    if (!s_Entity) {
        LogTo(fr::topics::Loadout, "suspect marks: IsPhotoModeActive not found; no marks this scene");
        return;
    }

    const PropertyLocation s_Value = LocateProperty(s_Entity, "m_bValue");

    if (s_Value.status == PropertyLocation::Status::Ok && s_Value.typeSize == 1) {
        m_Scene.photoValue = s_Value.address;
    }
    else if (s_Value.status == PropertyLocation::Status::HasGetter) {
        m_Scene.photoGetter = true;
    }
    else {
        LogTo(fr::topics::Loadout,
              "suspect marks: IsPhotoModeActive.m_bValue is not a readable bool ({}); no marks "
              "this scene",
              s_Value.status == PropertyLocation::Status::Missing ? std::string("missing")
              : s_Value.status == PropertyLocation::Status::Fault ? FaultText(s_Value.faultCode)
                                                                  : fmt::format("{} bytes", s_Value.typeSize));
        return;
    }

    m_Scene.photo = s_Entity;
    LogTo(fr::topics::Loadout, "suspect marks: IsPhotoModeActive found ({})",
          m_Scene.photoGetter ? "read through its getter" : "read raw");
}

std::optional<bool> SuspectLookMarks::ReadPhoto() {
    if (!m_Scene.photo)
        return std::nullopt;

    if (m_Scene.photoGetter)
        return ReadProperty<bool>(ZEntityRef(m_Scene.photo), "m_bValue");

    uint8_t s_Byte = 0;

    if (const uint32_t s_Code = ReadEngineBytes(m_Scene.photoValue, &s_Byte, 1)) {
        Fault("reading IsPhotoModeActive", s_Code);
        return std::nullopt;
    }

    return s_Byte != 0;
}

// The look keywords' ids, the target keyword's and the target numbers', from the registered names: once per scene, read
// again (a few times, a few seconds apart) while the looks' or the target keyword is not registered yet.
void SuspectLookMarks::ReadLookIds(double p_Now) {
    if (m_Scene.namesRead || m_Scene.nameReads >= kMaxNameReads || p_Now - m_Scene.namesReadAt < kNameReadGap)
        return;

    ++m_Scene.nameReads;
    m_Scene.namesReadAt = p_Now;
    auto s_Read = std::make_unique<KeywordNamesOut>();
    std::memset(s_Read.get(), 0, sizeof(KeywordNamesOut));

    if (const DWORD s_Code = SafeKeywordNames(s_Read.get())) {
        Fault("reading the keyword names", s_Code);
        return;
    }

    if (s_Read->noManager) {
        LogTo(fr::topics::Loadout, "suspect marks: no keyword manager (read {} of {})", m_Scene.nameReads,
              kMaxNameReads);
        return;
    }

    m_Scene.lookIds.clear();
    m_Scene.targetId.reset();
    m_Scene.targetNumbers.clear();

    for (uint32_t i = 0; i < std::min<uint32_t>(s_Read->count, static_cast<uint32_t>(kMaxKeywordNames)); ++i) {
        const KeywordNamesOut::Entry& s_Entry = s_Read->entries[i];

        if (const std::optional<Look> s_Look = fr::looks::ParseLook(s_Entry.text))
            m_Scene.lookIds[s_Entry.id] = *s_Look;
        else if (fr::looks::IsTargetKeyword(s_Entry.text))
            m_Scene.targetId = s_Entry.id;
        else if (const std::optional<int> s_Number = fr::tells::TargetNumber(s_Entry.text))
            m_Scene.targetNumbers[s_Entry.id] = *s_Number;
    }

    m_Scene.namesRead = !m_Scene.lookIds.empty() && m_Scene.targetId;
    LogTo(fr::topics::Loadout,
          "suspect marks: keyword names (read {} of {}): {} registered{}, {} look keywords, the target keyword {}, "
          "{} target numbers",
          m_Scene.nameReads, kMaxNameReads, s_Read->count, s_Read->capped ? " (cut short)" : "", m_Scene.lookIds.size(),
          m_Scene.targetId ? "found" : "not found", m_Scene.targetNumbers.size());
}

// The suspects of the last outfit scan while every one of them is still an activated actor (their bits read again);
// a new scan as fr::looks::ScanDue says (when one left, or every few seconds while one may be missing). A suspect
// found again keeps its looks and target number.
void SuspectLookMarks::RefreshSuspects(double p_Now) {
    std::vector<Suspect>& s_Suspects = m_Scene.suspects;
    std::vector<ActorRef> s_Live;
    size_t s_Total = 0;

    const auto s_Drop = [&] {
        if (!s_Suspects.empty())
            ++m_Generation;

        s_Suspects.clear();
    };

    if (!Globals::ActorManager) {
        s_Drop();
        return;
    }

    if (const uint32_t s_Code = ReadActivatedActors(Globals::ActorManager, s_Live, &s_Total)) {
        Fault("reading the activated actors", s_Code);
        s_Drop();
        return;
    }

    size_t s_Gone = 0;

    if (!s_Suspects.empty()) {
        std::vector<const ZActor*> s_KnownActors;
        std::vector<const ZActor*> s_LiveActors;

        for (const Suspect& s_Suspect : s_Suspects)
            s_KnownActors.push_back(s_Suspect.actor);

        for (const ActorRef& s_Ref : s_Live)
            s_LiveActors.push_back(s_Ref.second);

        const std::vector<bool> s_Listed = fr::looks::StillListed<const ZActor*>(s_KnownActors, s_LiveActors);

        for (size_t i = 0; i < s_Suspects.size(); ++i) {
            ActorCore s_Core {};

            // Read only through an actor the engine lists now.
            if (!s_Listed[i] || SafeActorCore(s_Suspects[i].actor, &s_Core) ||
                !fr::looks::IsSuspectOutfit(s_Core.outfit)) {
                ++s_Gone;
                continue;
            }

            s_Suspects[i].contractTarget = s_Core.contractTarget;
            s_Suspects[i].alive = s_Core.alive;
        }
    }

    const fr::looks::SuspectSetState s_State {
        s_Gone > 0, s_Suspects.empty(),
        std::any_of(s_Suspects.begin(), s_Suspects.end(), [](const Suspect& p_One) { return p_One.LooksToRead(); }),
        m_Scene.leaderFound};

    if (!fr::looks::ScanDue(p_Now, m_Scene.lastScanAt, s_State))
        return;

    m_Scene.lastScanAt = p_Now;
    std::vector<Suspect> s_Next;

    bool s_OverCap = false;

    for (const auto& [s_Entity, s_Actor] : s_Live) {
        if (!s_Entity || !s_Actor)
            continue;

        ActorCore s_Core {};

        if (const DWORD s_Code = SafeActorCore(s_Actor, &s_Core)) {
            Fault("reading an actor", s_Code);
            continue;
        }

        if (!fr::looks::IsSuspectOutfit(s_Core.outfit))
            continue;

        if (s_Next.size() >= fr::looks::kMaxSuspects) {
            s_OverCap = true;
            continue;
        }

        Suspect s_Suspect;
        s_Suspect.entity = s_Entity;
        s_Suspect.actor = s_Actor;
        s_Suspect.contractTarget = s_Core.contractTarget;
        s_Suspect.alive = s_Core.alive;

        // Pointers compared only, never read through.
        for (const Suspect& s_Old : s_Suspects) {
            if (s_Old.entity == s_Entity && s_Old.actor == s_Actor) {
                s_Suspect.holdsTarget = s_Old.holdsTarget;
                s_Suspect.looks = s_Old.looks;
                s_Suspect.agreement = s_Old.agreement;
                s_Suspect.looksReads = s_Old.looksReads;
                s_Suspect.targetNumber = s_Old.targetNumber;
                s_Suspect.gate = s_Old.gate;
            }
        }

        s_Next.push_back(std::move(s_Suspect));
    }

    // A new list (members or order): the render thread's reticle reading is for the old one.
    const auto s_Same = [](const Suspect& p_A, const Suspect& p_B) {
        return p_A.entity == p_B.entity && p_A.actor == p_B.actor;
    };

    if (!std::equal(s_Suspects.begin(), s_Suspects.end(), s_Next.begin(), s_Next.end(), s_Same))
        ++m_Generation;

    s_Suspects = std::move(s_Next);
    m_Scene.overCap = s_OverCap;

    if (s_OverCap && m_Scene.faults.insert("suspect cap").second)
        LogTo(fr::topics::Loadout, "suspect marks: more than {} suspects; no marks this scene",
              fr::looks::kMaxSuspects);

    if (m_Scene.loggedSuspects != s_Suspects.size()) {
        m_Scene.loggedSuspects = s_Suspects.size();
        LogTo(fr::topics::Loadout, "suspect marks: {} suspects", s_Suspects.size());
    }
}

// The looks of the suspects not read yet, and while no leader is found every suspect's hold on the target keyword: one
// walk of the keyword -> holders map, for the look, target and target number ids only. Retried every poll at first,
// then every few seconds while it is cut short, a suspect keeps reading empty or no leader is found; a suspect whose
// looks read incomplete kMaxLooksReads times is not tried again this scene.
void SuspectLookMarks::ReadLooks(double p_Now) {
    using Outcome = fr::looks::HolderRetry::Outcome;

    // The target keyword is read again for every suspect until the leader is found: it may not be held yet, or its id
    // not known yet, at an earlier read.
    const bool s_TargetToRead = m_Scene.targetId && !PickLeader().index;

    if (!s_TargetToRead && std::none_of(m_Scene.suspects.begin(), m_Scene.suspects.end(),
                                        [](const Suspect& p_Suspect) { return p_Suspect.LooksToRead(); }))
        return;

    if (!m_Scene.holders.Due(p_Now))
        return;

    auto s_Out = std::make_unique<KeywordHoldersOut>();
    fr::keywords::HolderTally& s_Tally = s_Out->tally;

    for (const auto& [s_Id, s_Look] : m_Scene.lookIds)
        s_Tally.AddKeyword(s_Id);

    if (m_Scene.targetId)
        s_Tally.AddKeyword(*m_Scene.targetId);

    for (const auto& [s_Id, s_Number] : m_Scene.targetNumbers)
        s_Tally.AddKeyword(s_Id);

    // The suspects read this time, in the tally's entity order (a suspect past its capacity waits for a later read).
    std::vector<Suspect*> s_Reading;

    for (Suspect& s_Suspect : m_Scene.suspects) {
        if ((s_TargetToRead || s_Suspect.LooksToRead()) && s_Tally.AddEntity(s_Suspect.entity))
            s_Reading.push_back(&s_Suspect);
    }

    const auto s_Start = Clock::now();
    const DWORD s_Code = SafeKeywordHolders(s_Out.get());
    const double s_Ms = std::chrono::duration<double, std::milli>(Clock::now() - s_Start).count();

    // Slowed the first time: the log says so once per scene.
    const auto s_Record = [&](Outcome p_Outcome, std::string_view p_Why) {
        if (m_Scene.holders.Record(p_Now, p_Outcome) && m_Scene.faults.insert("holders slowed").second)
            LogTo(fr::topics::Loadout, "suspect marks: {}; the keyword -> holders read now retries every {:.0f} s",
                  p_Why, fr::looks::HolderRetry::kSlowSeconds);
    };

    if (s_Code) {
        Fault("reading the keyword holders", s_Code);
        s_Record(Outcome::CutShort, "the keyword -> holders read faulted");
        return;
    }

    if (s_Out->noManager) {
        if (m_Scene.faults.insert("no keyword manager").second)
            LogTo(fr::topics::Loadout, "suspect marks: no keyword manager; looks not read");
        s_Record(Outcome::Missing, "no keyword manager");
        return;
    }

    if (!m_Scene.holdersTimed) {
        m_Scene.holdersTimed = true;
        std::string s_Counts;

        for (size_t k = 0; k < s_Tally.KeywordCount(); ++k) {
            if (m_Scene.targetNumbers.contains(s_Tally.KeywordAt(k)))
                continue;

            const auto s_Look = m_Scene.lookIds.find(s_Tally.KeywordAt(k));
            const std::string_view s_Name =
                s_Look != m_Scene.lookIds.end() ? fr::looks::LookName(s_Look->second) : std::string_view("TARGET");
            s_Counts += fmt::format("{}{} {} ({})", s_Counts.empty() ? "" : ", ", s_Name, s_Tally.Holders(k),
                                    s_Tally.Matches(k));
        }

        LogTo(fr::topics::Loadout,
              "suspect marks: the keyword -> holders read took {:.3f} ms ({} keywords, {} suspects, {} nodes{}); "
              "holders (suspects among them): {}",
              s_Ms, s_Tally.KeywordCount(), s_Tally.EntityCount(), s_Tally.Walked(),
              s_Tally.Capped() ? ", cut short" : "", s_Counts);
    }

    // A read cut short (the node cap, an implausible map) could miss a look, and so mark it wrong: none of it is kept.
    if (s_Tally.Capped()) {
        if (m_Scene.faults.insert("holders cut short").second)
            LogTo(fr::topics::Loadout, "suspect marks: the keyword -> holders read was cut short; looks not kept");
        s_Record(Outcome::CutShort, "the keyword -> holders read hit its cap");
        return;
    }

    for (size_t e = 0; e < s_Reading.size(); ++e) {
        Suspect& s_Suspect = *s_Reading[e];
        fr::looks::LookSet s_Looks;
        bool s_Target = false;
        std::vector<int> s_Numbers;

        for (size_t k = 0; k < s_Tally.KeywordCount(); ++k) {
            if (!s_Tally.Holds(k, e))
                continue;

            if (m_Scene.targetId && s_Tally.KeywordAt(k) == *m_Scene.targetId)
                s_Target = true;
            else if (const auto s_Look = m_Scene.lookIds.find(s_Tally.KeywordAt(k)); s_Look != m_Scene.lookIds.end())
                s_Looks.Add(s_Look->second);
            else if (const auto s_Number = m_Scene.targetNumbers.find(s_Tally.KeywordAt(k));
                     s_Number != m_Scene.targetNumbers.end())
                s_Numbers.push_back(s_Number->second);
        }

        if (s_TargetToRead)
            s_Suspect.holdsTarget = s_Target;

        if (!s_Suspect.LooksToRead())
            continue;

        ++s_Suspect.looksReads;

        // Kept once two reads in a row count and agree: a read with no hair look, or several, is partial or wrong,
        // and one taken while looks are still being added may count but differ from the next. Tried again at the
        // next poll, up to kMaxLooksReads times.
        if (const std::optional<fr::looks::LookSet> s_Kept = s_Suspect.agreement.Offer(s_Looks)) {
            s_Suspect.looks = *s_Kept;

            // Its identity for the tells, so only when there is no doubt.
            if (s_Numbers.size() == 1)
                s_Suspect.targetNumber = s_Numbers.front();
            else if (m_Scene.faults.insert("target number").second)
                LogTo(fr::topics::Loadout,
                      "suspect marks: a suspect holds {} target numbers, not one; no tell checks for it this scene "
                      "(logged once per scene)",
                      s_Numbers.size());

            continue;
        }

        if (!s_Suspect.LooksToRead() && m_Scene.faults.insert("looks reads capped").second)
            LogTo(fr::topics::Loadout,
                  "suspect marks: a suspect's looks read without two agreeing reads {} times; not read again this "
                  "scene (logged once per scene)",
                  kMaxLooksReads);
    }

    const size_t s_Unread = static_cast<size_t>(std::count_if(m_Scene.suspects.begin(), m_Scene.suspects.end(),
                                                              [](const Suspect& p_One) { return !p_One.looks; }));
    const fr::looks::LeaderPick s_Leader = PickLeader();
    s_Record(s_Unread || !s_Leader.index ? Outcome::Missing : Outcome::Complete,
             s_Unread
                 ? fmt::format("{} of {} suspects' looks keep reading incomplete", s_Unread, m_Scene.suspects.size())
                 : fmt::format("still no leader ({})", s_Leader.why));
}

fr::looks::LeaderPick SuspectLookMarks::PickLeader() const {
    std::vector<fr::looks::SuspectFlags> s_Flags;

    for (const Suspect& s_Suspect : m_Scene.suspects)
        s_Flags.push_back({s_Suspect.holdsTarget, s_Suspect.contractTarget});

    return fr::looks::LeaderOf(s_Flags);
}

// The clue list, or why there is none. Logs the leader and the clue list on change.
std::optional<std::string> SuspectLookMarks::LeaderClues(std::vector<Look>* p_Clues) {
    const fr::looks::LeaderPick s_Pick = PickLeader();
    m_Scene.leaderFound = s_Pick.index.has_value();
    const size_t s_Unread = static_cast<size_t>(std::count_if(m_Scene.suspects.begin(), m_Scene.suspects.end(),
                                                              [](const Suspect& p_One) { return !p_One.looks; }));
    const std::string s_Leader = s_Pick.index
                                     ? fmt::format("suspect {} of {}", *s_Pick.index + 1, m_Scene.suspects.size())
                                     : fmt::format("none: {} ({} of {} suspects' looks not read)", s_Pick.why, s_Unread,
                                                   m_Scene.suspects.size());

    if (s_Leader != m_Scene.loggedLeader) {
        m_Scene.loggedLeader = s_Leader;
        LogTo(fr::topics::Loadout, "suspect marks: leader: {}", s_Leader);
    }

    if (!s_Pick.index)
        return "no leader";

    const Suspect& s_One = m_Scene.suspects[*s_Pick.index];

    if (!s_One.looks)
        return "the leader's looks are not read";

    fr::looks::CluePick s_Clues = fr::looks::ClueList(*s_One.looks);
    const std::string s_Text =
        s_Clues.clues.empty() ? fmt::format("none: {}", s_Clues.why)
                              : fmt::format("{} clues: {}{}", s_Clues.clues.size(), LookNames(s_Clues.clues),
                                            s_One.looks->Has(Look::Watch) ? " (the leader's watch is left out)" : "");

    if (s_Text != m_Scene.loggedClues) {
        m_Scene.loggedClues = s_Text;
        LogTo(fr::topics::Loadout, "suspect marks: clue list: {}", s_Text);
    }

    if (s_Clues.clues.empty())
        return "no clue list";

    *p_Clues = std::move(s_Clues.clues);
    return std::nullopt;
}

// One closest-hit ray from the camera to a point above a suspect's origin (fr::looks::kRayHeights): clear when it hits
// nothing or the suspect. The options are the ones tested in game: ray filter 0, static and dynamic colliders, no
// details. A fault turns rays off for the session; the output it half wrote is
// leaked, not destroyed (its destructor would release whatever is in it).
bool SuspectLookMarks::RayClear(const fr::looks::Vec3& p_From, const fr::looks::Vec3& p_To, ZEntityType** p_Target) {
    if (m_RaysOff)
        return false;

    ZRayQueryInput s_Input {};
    s_Input.m_vFrom = float4(p_From.x, p_From.y, p_From.z, 1.0f);
    s_Input.m_vTo = float4(p_To.x, p_To.y, p_To.z, 1.0f);
    s_Input.m_nRayFilter = 0;
    s_Input.m_eType = ECollidablesType::ECST_STATIC_AND_DYNAMIC;
    s_Input.m_eRayDetailLevel = ERayDetailLevel::RAYDETAILS_NONE;
    s_Input.m_bIgnoreTransparentMaterials = false;
    s_Input.m_bIgnoreDecalMaterials = false;
    auto s_Output = std::make_unique<ZRayQueryOutput>();
    RayCall s_Call {&s_Input, s_Output.get(), false, false};

    if (const DWORD s_Code = SafeCastRay(&s_Call)) {
        m_RaysOff = true;
        (void)s_Output.release();
        LogTo(fr::topics::Loadout, "suspect marks: RayCastClosestHit {}; no more rays, and so no marks, this session",
              FaultText(s_Code));
        return false;
    }

    if (s_Call.noManager) {
        if (m_Scene.faults.insert("no collision manager").second)
            LogTo(fr::topics::Loadout, "suspect marks: no collision manager; no rays");
        return false;
    }

    if (!s_Call.returned && !s_Output->m_bHasHit)
        return true;

    return IsPartOf(s_Output->m_BlockingEntity.m_pObj, p_Target) ||
           IsPartOf(s_Output->m_pBlockingSpatialEntity.m_entityRef.m_pObj, p_Target);
}

// --- To the render thread ---

void SuspectLookMarks::LogMarks(const std::string& p_Text) {
    switch (m_Scene.marksLog.Offer(SteadySeconds(), p_Text)) {
        case fr::looks::MarksLog::Write::Nothing: break;
        case fr::looks::MarksLog::Write::Line: LogTo(fr::topics::Loadout, "suspect marks: {}", p_Text); break;
        case fr::looks::MarksLog::Write::CapNote:
            LogTo(fr::topics::Loadout, "suspect marks: {} marks lines logged this scene; further changes not logged",
                  fr::looks::MarksLog::kMaxLines);
            break;
    }
}

// No marks, and why: nothing pickable until a poll finds everything again. Draw may still draw one frame from a copy
// taken before this. The reticle reading is kept: its generation and age say when it is too old to use, so one failed
// read does not start every suspect's wait over.
void SuspectLookMarks::Clear(const std::string& p_Why) {
    m_Scene.pickable = false;
    m_Scene.pickKey.reset();
    // Read anew before anyone earns by it, or is drawn for it: it may be from before the camera went down.
    DropView();
    {
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache.pickable = false;
    }

    LogMarks("none: " + p_Why);
}

void SuspectLookMarks::Draw() {
    if (!m_On.load(std::memory_order_relaxed) || !m_CameraUp.load(std::memory_order_relaxed))
        return;

    const double s_Now = SteadySeconds();

    // Real time: photo mode stops the game's clock, not the ticks.
    const double s_SinceTick =
        std::chrono::duration<double>(Clock::duration(SteadyNow() - m_LastTick.load(std::memory_order_relaxed)))
            .count();

    if (s_SinceTick > kStaleSeconds)
        return;

    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
    const float s_Width = s_Viewport->Size.x;
    const float s_Height = s_Viewport->Size.y;

    if (!fr::looks::UsableViewport(s_Width, s_Height))
        return;

    // A plain copy: Cache holds no heap memory.
    Cache s_Cache;
    {
        std::lock_guard s_Lock(m_CacheMutex);
        s_Cache = m_Cache;
    }

    if (!s_Cache.pickable)
        return;

    // Each suspect's shape samples through WorldToScreen, from the viewport's corner as are the marks: one call per
    // sample, fr::looks::kShapeSampleCount (203) per suspect with a readable origin, each frame. Fixed-size arrays on
    // the stack, no heap.
    const fr::looks::ScreenPoint s_Origin {s_Viewport->Pos.x, s_Viewport->Pos.y};
    const size_t s_Count = std::min(s_Cache.count, fr::looks::kMaxSuspects);
    std::array<fr::looks::SuspectInView, fr::looks::kMaxSuspects> s_Views {};
    std::array<std::array<bool, 3>, fr::looks::kMaxSuspects> s_TellChecks {};

    for (size_t i = 0; i < s_Count; ++i) {
        const CachedSuspect& s_Suspect = s_Cache.suspects[i];
        fr::looks::SuspectInView& s_View = s_Views[i];
        s_View.sight = s_Suspect.sight;
        s_View.visible = s_Suspect.visible;
        s_View.clearNow = s_Suspect.clearNow;
        s_View.hasMarks = !s_Suspect.marks.empty();
        s_TellChecks[i] = s_Suspect.tellChecks;

        if (!s_Suspect.origin)
            continue;

        const std::array<fr::looks::Vec3, fr::looks::kShapeSampleCount> s_World =
            fr::looks::ShapeSamples(*s_Suspect.origin);
        std::array<std::optional<fr::looks::ScreenPoint>, fr::looks::kShapeSampleCount> s_Screen {};

        for (size_t k = 0; k < s_World.size(); ++k) {
            SVector2 s_Sdk;

            if (SDK()->WorldToScreen(SVector3(s_World[k].x, s_World[k].y, s_World[k].z), s_Sdk))
                s_Screen[k] = fr::looks::ScreenPoint {s_Sdk.x - s_Origin.x, s_Sdk.y - s_Origin.y};
        }

        s_View.inCircle = fr::looks::ShapeInReticle(s_Screen, s_Width, s_Height);
    }

    const fr::looks::PickResult s_Pick =
        fr::looks::PickOf(std::span<const fr::looks::SuspectInView>(s_Views.data(), s_Count));
    Seen s_Seen;
    s_Seen.generation = s_Cache.generation;
    s_Seen.at = s_Now;
    s_Seen.count = s_Count;
    s_Seen.picked = s_Pick;

    s_Seen.drawn =
        fr::view::WhatToDraw(s_Pick, s_Cache.box, std::span<const std::array<bool, 3>>(s_TellChecks.data(), s_Count));

    // The tell checks have a place of their own, whatever the looks' is; no centers on an unmeasured screen shape.
    const fr::looks::MarkRows s_TellRows = fr::looks::TellLayout(s_Width, s_Height);

    if (s_TellRows.centers.empty())
        s_Seen.drawn.tellChecks = {};

    for (size_t i = 0; i < s_Count; ++i)
        s_Seen.inCircle[i] = s_Views[i].inCircle;

    // In the circle on any frame until a poll takes it, so one frame's miss just before a poll does not reset a gate.
    {
        std::lock_guard s_Lock(m_CacheMutex);

        if (m_Seen.generation == s_Seen.generation && m_Seen.count == s_Seen.count) {
            for (size_t i = 0; i < s_Count; ++i)
                s_Seen.inCircle[i] = s_Seen.inCircle[i] || m_Seen.inCircle[i];
        }

        m_Seen = s_Seen;
    }

    ImDrawList* const s_Draw = ImGui::GetForegroundDrawList();
    const auto s_Shift = [&](float p_X, float p_Y) {
        return fr::looks::ScreenPoint {s_Origin.x + p_X, s_Origin.y + p_Y};
    };

    for (size_t i = 0; i < s_Seen.drawn.tellChecks.size() && i < s_TellRows.centers.size(); ++i) {
        if (s_Seen.drawn.tellChecks[i])
            DrawMark(s_Draw, true, s_Shift(s_TellRows.centers[i].x, s_TellRows.centers[i].y), s_TellRows.diameter,
                     s_Height);
    }

    // Look marks only for one suspect.
    if (!s_Seen.drawn.suspect || *s_Seen.drawn.suspect >= s_Count)
        return;

    const MarkList& s_Marks = s_Cache.suspects[*s_Seen.drawn.suspect].marks;
    const fr::looks::MarkRows s_Rows = fr::looks::MarkLayout(s_Width, s_Height, s_Marks.size());

    if (s_Rows.place == fr::looks::MarkPlace::Nothing)
        return;

    if (s_Rows.place == fr::looks::MarkPlace::Rows) {
        for (size_t i = 0; i < s_Marks.size() && i < s_Rows.centers.size(); ++i)
            DrawMark(s_Draw, s_Marks[i].has, s_Shift(s_Rows.centers[i].x, s_Rows.centers[i].y), s_Rows.diameter,
                     s_Height);
    }
    else {
        const std::optional<fr::looks::FallbackRow> s_Row =
            fr::looks::FallbackLayout(s_Width, s_Height, s_Marks.size());

        if (!s_Row)
            return;

        ImFont* const s_Font = ImGui::GetFont();
        const float s_Size = ImGui::GetFontSize() * fr::HudNoticeFontScale(s_Width, s_Height);
        const float s_Pad = s_Size * 0.3f;
        const float s_Line = std::max(s_Row->markDiameter, s_Size);
        const float s_Bottom = s_Row->top + s_Line + 2.0f * s_Pad;

        // Nothing rather than a box crossing into the subtitles.
        if (s_Bottom > s_Row->bottom)
            return;

        for (size_t i = 0; i < s_Marks.size() && i < s_Row->slotCenters.size(); ++i) {
            const std::string_view s_Name = fr::looks::LookName(s_Marks[i].clue);
            const float s_TextWidth =
                s_Font->CalcTextSizeA(s_Size, FLT_MAX, 0.0f, s_Name.data(), s_Name.data() + s_Name.size()).x;
            const float s_ItemWidth = s_Row->markDiameter + s_Pad + s_TextWidth;
            const float s_Left = s_Row->slotCenters[i] - s_ItemWidth / 2.0f;
            const float s_Middle = s_Row->top + s_Pad + s_Line / 2.0f;
            const fr::looks::ScreenPoint s_Min = s_Shift(s_Left - s_Pad, s_Row->top);
            const fr::looks::ScreenPoint s_Max = s_Shift(s_Left + s_ItemWidth + s_Pad, s_Bottom);
            s_Draw->AddRectFilled(ToImVec2(s_Min), ToImVec2(s_Max), kTextBack);
            DrawMark(s_Draw, s_Marks[i].has, s_Shift(s_Left + s_Row->markDiameter / 2.0f, s_Middle),
                     s_Row->markDiameter, s_Height);
            s_Draw->AddText(s_Font, s_Size,
                            ToImVec2(s_Shift(s_Left + s_Row->markDiameter + s_Pad, s_Middle - s_Size / 2.0f)),
                            IM_COL32_WHITE, s_Name.data(), s_Name.data() + s_Name.size());
        }
    }
}
