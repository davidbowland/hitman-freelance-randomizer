// Suspect look marks and tell checks (see SuspectLooks.h). Every raw engine read follows the guard pattern in Guard.h;
// the decisions are fr::looks' (qol/core/SuspectLooks.h), fr::tells' (qol/core/SuspectTells.h) and fr::view's
// (qol/core/SuspectView.h).

#include "SuspectLooks.h"

#include "ActorReads.h"
#include "EngineText.h" // FaultText
#include "EntityWalk.h" // FindSetupBrickEntities, LocateProperty, ReadEngineBytes, ReadProperty
#include "Guard.h"
#include "KeywordReads.h"
#include "ModLog.h"
#include "QolLogTopics.h"
#include "SceneKinds.h" // fr::IsShowdownScene
#include "SceneOf.h"

#include "HudNotice.h" // fr::HudNoticeFontScale
#include "../core/KeywordHolders.h"

#include <Globals.h>

#include <Glacier/ZActor.h>

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <chrono>
#include <cstring>
#include <memory>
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
            LogTo(fr::topics::Loadout, "suspect marks: a showdown: on{}",
                  m_BoxPinOff.load(std::memory_order_relaxed)
                      ? "; no marks with two or more suspects in view (reading the actor the camera was handed faulted "
                        "earlier this session)"
                      : "");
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
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache = Cache();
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

        if (m_Scene.poll.Due(s_Now)) {
            Poll(s_Now);
        }
        else if (m_CameraUp.load(std::memory_order_relaxed) && ReadPhoto() != true) {
            // One byte (or its getter) a frame: the marks go the frame after the camera comes down.
            m_CameraUp.store(false, std::memory_order_relaxed);
            Clear("the camera is down");
        }

        // Before the search, so one frame has a slice of only one of them.
        PollView(s_Now);
        SearchTells();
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

void SuspectLookMarks::Poll(double p_Now) {
    if (!m_Scene.photoSearched)
        FindPhoto();

    const std::optional<bool> s_Photo = ReadPhoto();
    m_CameraUp.store(s_Photo.value_or(false), std::memory_order_relaxed);

    if (!s_Photo) {
        Clear("IsPhotoModeActive is not readable");
        return;
    }

    // No looks reads while the camera is down.
    if (!*s_Photo) {
        Clear("the camera is down");
        return;
    }

    ReadKeywordIds(p_Now);

    if (m_Scene.lookIds.empty()) {
        Clear("the look keywords are not registered");
        return;
    }

    RefreshSuspects(p_Now);

    if (m_Scene.suspects.empty()) {
        Clear("no suspects found");
        return;
    }

    // An uncounted suspect could be a second one that passes for the leader.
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

    PollTells(s_Clues);

    for (Suspect& s_Suspect : m_Scene.suspects) {
        s_Suspect.marks = {};

        for (const fr::looks::Mark& s_Mark : fr::looks::Marks(s_Clues, s_Suspect.looks))
            s_Suspect.marks.push_back(s_Mark);
    }

    m_Scene.ready = true;
    Publish();
}

// --- The tells ---

TellReads& SuspectLookMarks::Tells() {
    if (!m_Scene.tells)
        m_Scene.tells.emplace([this](const char* p_Step, const std::string& p_Why) { Fault(p_Step, p_Why); });

    return *m_Scene.tells;
}

// A slice of the search for the tells' bools and the suspects logic, every frame the camera is up until it is done.
// The marks need the logic (FindView): a search that ends without it means no marks for the scene.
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

// Notes what each suspect in the game's view is seen doing, then works out every suspect's tell checks for the rows the
// camera lists. Contained by itself, so nothing here clears the look marks.
void SuspectLookMarks::PollTells(const std::vector<Look>& p_Clues) {
    for (Suspect& s_Suspect : m_Scene.suspects)
        s_Suspect.tellChecks = {};

    Contained(kTag, "tells", [&] {
        for (size_t i = 0; m_Scene.helpers && i < m_Scene.suspects.size(); ++i) {
            if (fr::view::InView(m_Scene.suspects[i].entity, *m_Scene.helpers))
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
                      "suspect marks: reading the actor the camera was handed {}; not read again, so no marks with two "
                      "or more suspects in view for the rest of the session",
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
// is about. Contained by itself: when it fails, no marks for the rest of the scene.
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
            StopView(m_Scene.view->Why());
            return;
        }

        m_Scene.box.Update(p_Now,
                           fr::view::BoxSuspect(*m_Scene.helpers, m_CameraActor.load(std::memory_order_relaxed)));
        Publish();
    });

    if (!s_Ok)
        StopView("an exception");
}

// A slice of the lookup of the tagging helpers. Logs once per scene what it found.
void SuspectLookMarks::FindView() {
    const TellReads::SuspectsLogic& s_Logic = Tells().Logic();

    if (!s_Logic.entity) {
        StopView("the suspects logic is not found");
        return;
    }

    if (!m_Scene.view)
        m_Scene.view.emplace();

    if (!m_Scene.view->FindSlice(s_Logic))
        return;

    if (!m_Scene.view->Usable()) {
        StopView(m_Scene.view->Why());
        return;
    }

    m_Scene.viewSearched = true;
    LogTo(fr::topics::Loadout,
          "suspect marks: the suspects logic found; its {} tagging helpers are readable: the marks follow the camera's "
          "STATUS box",
          kViewHelpers);
}

// Nobody in the game's view, nobody in the box, and nothing drawn.
void SuspectLookMarks::DropView() {
    m_Scene.helpers.reset();
    m_Scene.box = {};
    std::lock_guard s_Lock(m_CacheMutex);
    m_Cache = {};
}

// The box cannot be read: not tried again this scene, so no marks and nobody earns. Once per scene. p_Why by value: it
// may be the view's own.
void SuspectLookMarks::StopView(std::string p_Why) {
    m_Scene.viewSearched = true;
    m_Scene.view.reset();
    DropView();
    LogTo(fr::topics::Loadout,
          "suspect marks: no marks for the rest of the scene: the camera's STATUS box cannot be read: {}", p_Why);
}

// The place in the suspect list of the one the STATUS box is about.
std::optional<size_t> SuspectLookMarks::BoxIndex() const {
    std::vector<fr::view::Actor> s_Actors;

    for (const Suspect& s_Suspect : m_Scene.suspects)
        s_Actors.push_back(s_Suspect.entity);

    return fr::view::IndexOf(s_Actors, m_Scene.box.Shown());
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
void SuspectLookMarks::ReadKeywordIds(double p_Now) {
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

    if (!Globals::ActorManager) {
        s_Suspects.clear();
        return;
    }

    if (const uint32_t s_Code = ReadActivatedActors(Globals::ActorManager, s_Live, &s_Total)) {
        Fault("reading the activated actors", s_Code);
        s_Suspects.clear();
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
            }
        }

        s_Next.push_back(std::move(s_Suspect));
    }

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

// To Draw: the marks and tell checks of the suspect the STATUS box is about, or nothing. Logged on change. Nothing to do
// until a poll has found everything: Clear has emptied Cache.
void SuspectLookMarks::Publish() {
    if (!m_Scene.ready)
        return;

    const std::optional<size_t> s_Box = BoxIndex();
    Cache s_Cache;

    if (s_Box)
        s_Cache = {m_Scene.suspects[*s_Box].marks, m_Scene.suspects[*s_Box].tellChecks};

    {
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache = s_Cache;
    }

    // The box is not read yet, or StopView has said why it is not.
    if (!m_Scene.helpers)
        return;

    if (!s_Box) {
        LogMarks("none: no suspect known to be in the camera's STATUS box");
        return;
    }

    if (s_Cache.marks.empty()) {
        LogMarks("none: the looks of the suspect in the camera's STATUS box are not read");
        return;
    }

    const auto s_Checks = std::count_if(s_Cache.marks.begin(), s_Cache.marks.end(),
                                        [](const fr::looks::Mark& p_Mark) { return p_Mark.has; });
    LogMarks(fmt::format("shown for suspect {} of {}: {} checks, {} X", *s_Box + 1, m_Scene.suspects.size(), s_Checks,
                         s_Cache.marks.size() - static_cast<size_t>(s_Checks)));
}

// No marks, and why, until a poll finds everything again. Draw may still draw one frame from a copy taken before this.
void SuspectLookMarks::Clear(const std::string& p_Why) {
    m_Scene.ready = false;
    // Read anew before anyone earns by it, or is drawn for it: it may be from before the camera went down.
    DropView();
    LogMarks("none: " + p_Why);
}

void SuspectLookMarks::Draw() {
    if (!m_On.load(std::memory_order_relaxed) || !m_CameraUp.load(std::memory_order_relaxed))
        return;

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

    const fr::looks::ScreenPoint s_Origin {s_Viewport->Pos.x, s_Viewport->Pos.y};
    ImDrawList* const s_Draw = ImGui::GetForegroundDrawList();
    const auto s_Shift = [&](float p_X, float p_Y) {
        return fr::looks::ScreenPoint {s_Origin.x + p_X, s_Origin.y + p_Y};
    };

    // The tell checks have a place of their own, whatever the looks' is; no centers on an unmeasured screen shape.
    const fr::looks::MarkRows s_TellRows = fr::looks::TellLayout(s_Width, s_Height);

    for (size_t i = 0; i < s_Cache.tellChecks.size() && i < s_TellRows.centers.size(); ++i) {
        if (s_Cache.tellChecks[i])
            DrawMark(s_Draw, true, s_Shift(s_TellRows.centers[i].x, s_TellRows.centers[i].y), s_TellRows.diameter,
                     s_Height);
    }

    const MarkList& s_Marks = s_Cache.marks;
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
