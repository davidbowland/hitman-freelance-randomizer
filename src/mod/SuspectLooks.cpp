// Suspect look marks (see SuspectLooks.h). Every raw engine read follows the guard pattern in Guard.h; the decisions
// are fr::looks' (core/SuspectLooks.h).

#include "SuspectLooks.h"

#include "ActorReads.h"
#include "EngineText.h"  // FaultText
#include "EntityReads.h" // ReadPosition
#include "EntityWalk.h"  // FindSetupBrickEntities, LocateProperty, ReadEngineBytes, ReadProperty
#include "Guard.h"
#include "KeywordReads.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "SceneKinds.h" // fr::IsShowdownScene
#include "SceneOf.h"

#include "../core/PickupNotice.h" // fr::PickupNoticeFontScale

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

namespace {

using fr::looks::Look;

constexpr std::string_view kTag = "suspect marks";
constexpr float kHeadHeight = 1.7f;                      // m above the actor's origin
constexpr uint64_t kPhotoModeId = 0x6c7e3b1d473caa51ull; // IsPhotoModeActive, in the evergreen_setup brick
constexpr size_t kMaxSuspects = 12;
constexpr double kEmptyScanGap = 1.0; // s between outfit scans while none is found
constexpr double kNameReadGap = 5.0;  // s between keyword name reads while the look keywords are missing
constexpr size_t kMaxNameReads = 6;   // such reads per scene

// design.md: green and red fills, white strokes, a dark outline; the fallback's text on black at 60%.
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
    float fov;
};

__declspec(noinline) void CameraOf(CameraOut* p_Out) {
    ZCameraEntity* const s_Camera = Functions::GetCurrentCamera->Call();

    if (!s_Camera)
        return;

    p_Out->entity = &static_cast<ZEntityImpl*>(s_Camera)->m_pEntityType;
    p_Out->fov = s_Camera->GetFovYDeg();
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

ImVec2 At(const fr::looks::ScreenPoint& p_Point) {
    return {p_Point.x, p_Point.y};
}

void DrawMark(ImDrawList* p_Draw, bool p_Has, const fr::looks::ScreenPoint& p_Center, float p_Diameter,
              float p_ViewHeight) {
    const fr::looks::MarkShape s_Shape = fr::looks::ShapeOfMark(p_Has, p_Center, p_Diameter, p_ViewHeight);

    if (!(s_Shape.radius > 0.0f))
        return;

    p_Draw->AddCircleFilled(At(s_Shape.center), s_Shape.radius, p_Has ? kHasFill : kLacksFill);
    p_Draw->AddCircle(At(s_Shape.center), s_Shape.radius, kOutline, 0, s_Shape.outline);

    for (const std::vector<fr::looks::ScreenPoint>& s_Stroke : s_Shape.strokes) {
        std::vector<ImVec2> s_Points;

        for (const fr::looks::ScreenPoint& s_Point : s_Stroke)
            s_Points.push_back(At(s_Point));

        p_Draw->AddPolyline(s_Points.data(), static_cast<int>(s_Points.size()), IM_COL32_WHITE, s_Shape.stroke);

        // Round ends and joints.
        for (const ImVec2& s_Point : s_Points)
            p_Draw->AddCircleFilled(s_Point, s_Shape.stroke / 2.0f, IM_COL32_WHITE);
    }
}

} // namespace

// --- Entry points ---

void SuspectLookMarks::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    // A load begins: a restart may come without a scene clear (R-2).
    if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded)
        Forget();

    if (!p_Context || p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
        return;

    Contained(kTag, "loading stage", [&] {
        m_Playing = fr::IsShowdownScene(SceneOf(p_Context));

        if (m_Playing && m_On.load(std::memory_order_relaxed))
            LogTo(fr::LogTopic::Loadout, "suspect marks: a showdown: on{}{}",
                  m_RaysOff ? "; no marks (a ray faulted earlier this session)" : "",
                  m_CameraOff ? "; no marks (reading the camera faulted earlier this session)" : "");
    });
}

void SuspectLookMarks::OnSceneClear() noexcept {
    Forget();
}

void SuspectLookMarks::Forget() {
    m_Playing = false;
    m_CameraUp.store(false, std::memory_order_relaxed);
    m_AxisChecked.store(false, std::memory_order_relaxed);
    Contained(kTag, "forget", [&] {
        m_Scene = Scene();
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache = Cache();
    });
}

void SuspectLookMarks::Tick() noexcept {
    m_LastTick.store(SteadyNow(), std::memory_order_relaxed);

    if (!m_Playing)
        return;

    if (!m_On.load(std::memory_order_relaxed)) {
        Contained(kTag, "off", [&] { Clear("the setting is off"); });
        return;
    }

    const bool s_Ok = Contained(kTag, "tick", [&] {
        const double s_Now = SteadySeconds();

        if (m_Scene.poll.Due(s_Now))
            Poll(s_Now);
    });

    if (!s_Ok)
        Contained(kTag, "clear", [&] { Clear("the poll failed"); });
}

void SuspectLookMarks::Fault(const char* p_Step, uint32_t p_Code) {
    if (m_Scene.faults.insert(p_Step).second)
        LogTo(fr::LogTopic::Loadout, "suspect marks: {} {}; logged once per scene", p_Step, FaultText(p_Code));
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

    ReadLooks();
    std::vector<Look> s_Clues;

    if (const std::optional<std::string> s_Why = LeaderClues(&s_Clues)) {
        Clear(*s_Why);
        return;
    }

    // The camera: its matrix (the cached transform, never refreshed: no write) and field of view.
    CameraOut s_Camera {};

    if (!m_CameraOff && Functions::GetCurrentCamera) {
        if (const DWORD s_Code = SafeCamera(&s_Camera)) {
            m_CameraOff = true;
            s_Camera = {};
            LogTo(fr::LogTopic::Loadout, "suspect marks: reading the current camera {}; not read again this session",
                  FaultText(s_Code));
        }
    }

    if (!s_Camera.entity) {
        Clear("no current camera");
        return;
    }

    if (!std::isfinite(s_Camera.fov) || !(s_Camera.fov > 0.0f) || !(s_Camera.fov < 180.0f)) {
        Clear("the camera's field of view is not readable");
        return;
    }

    const PositionRead s_Eye = ReadPosition(s_Camera.entity, false);

    if (s_Eye.faultCode)
        Fault("reading the camera's position", s_Eye.faultCode);

    if (!s_Eye.at || !s_Eye.axes) {
        Clear("the camera's position is not readable");
        return;
    }

    const std::array<float, 9>& s_Axes = *s_Eye.axes;
    const fr::looks::Vec3 s_From {s_Eye.at->x, s_Eye.at->y, s_Eye.at->z};
    const fr::looks::CameraMatrix s_Matrix {{s_Axes[0], s_Axes[1], s_Axes[2]},
                                            {s_Axes[3], s_Axes[4], s_Axes[5]},
                                            {s_Axes[6], s_Axes[7], s_Axes[8]},
                                            s_From};
    const float s_Width = m_ViewWidth.load(std::memory_order_relaxed);
    const float s_Height = m_ViewHeight.load(std::memory_order_relaxed);

    if (!fr::looks::UsableViewport(s_Width, s_Height)) {
        Clear("no screen size yet");
        return;
    }

    // Each living suspect within range whose head is in the reticle: a ray, debounced.
    std::vector<fr::looks::ScreenSuspect> s_InReticle;
    std::vector<fr::looks::Vec3> s_Heads(m_Scene.suspects.size());
    std::vector<fr::looks::ScreenPoint> s_Points(m_Scene.suspects.size());

    for (size_t i = 0; i < m_Scene.suspects.size(); ++i) {
        Suspect& s_Suspect = m_Scene.suspects[i];

        if (!s_Suspect.alive)
            continue;

        const PositionRead s_At = ReadPosition(s_Suspect.entity, false);

        if (s_At.faultCode)
            Fault("reading a suspect's position", s_At.faultCode);

        if (!s_At.at)
            continue;

        const fr::looks::Vec3 s_Head {s_At.at->x, s_At.at->y, s_At.at->z + kHeadHeight};
        const float s_Meters = Distance(s_From, s_Head);

        if (s_Meters > fr::looks::kSightRangeMeters)
            continue;

        const std::optional<fr::looks::ScreenPoint> s_Point =
            fr::looks::Project(s_Matrix, s_Camera.fov, s_Width, s_Height, s_Head);

        if (!s_Point || s_Point->x < 0.0f || s_Point->y < 0.0f || s_Point->x > s_Width || s_Point->y > s_Height ||
            !fr::looks::InReticle(*s_Point, s_Width, s_Height))
            continue;

        const bool s_Clear = RayClear(s_From, s_Head, s_Suspect.entity);

        if (m_RaysOff) {
            Clear("a ray faulted, so no rays");
            return;
        }

        const bool s_Shown = s_Suspect.sight.Update(p_Now, s_Clear, s_Meters);
        s_InReticle.push_back({i, s_Point->x, s_Point->y, s_Shown});
        s_Heads[i] = s_Head;
        s_Points[i] = *s_Point;
    }

    const std::optional<size_t> s_InView = fr::looks::NearestToCenter(s_InReticle, s_Width / 2.0f, s_Height / 2.0f);

    if (!s_InView) {
        Clear(s_InReticle.empty() ? "no living suspect in the reticle within 80 m"
                                  : "no suspect in the reticle in plain view");
        return;
    }

    const Suspect& s_Seen = m_Scene.suspects[*s_InView];
    std::vector<fr::looks::Mark> s_Marks = fr::looks::Marks(s_Clues, s_Seen.looks);

    if (s_Marks.empty()) {
        Clear("the looks of the suspect in view are not read");
        return;
    }

    const size_t s_Has = static_cast<size_t>(
        std::count_if(s_Marks.begin(), s_Marks.end(), [](const fr::looks::Mark& p_Mark) { return p_Mark.has; }));
    const std::string s_Why = fmt::format("shown for suspect {} of {}: {} checks, {} X", *s_InView + 1,
                                          m_Scene.suspects.size(), s_Has, s_Marks.size() - s_Has);
    Publish(std::move(s_Marks), s_Heads[*s_InView], s_Points[*s_InView], s_Why);
}

void SuspectLookMarks::FindPhoto() {
    m_Scene.photoSearched = true;
    ZEntitySceneContext* const s_Context = CurrentSceneContext();

    if (!s_Context) {
        LogTo(fr::LogTopic::Loadout, "suspect marks: no scene context; IsPhotoModeActive not looked up");
        return;
    }

    const std::array<uint64_t, 1> s_Ids {kPhotoModeId};
    std::vector<ZEntityType**> s_Found;

    if (const std::string s_Why = FindSetupBrickEntities(s_Context->m_aLoadedBricks, s_Ids, s_Found); !s_Why.empty())
        LogTo(fr::LogTopic::Loadout, "suspect marks: IsPhotoModeActive: {}", s_Why);

    ZEntityType** const s_Entity = s_Found.empty() ? nullptr : s_Found[0];

    if (!s_Entity) {
        LogTo(fr::LogTopic::Loadout, "suspect marks: IsPhotoModeActive not found; no marks this scene");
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
        LogTo(fr::LogTopic::Loadout,
              "suspect marks: IsPhotoModeActive.m_bValue is not a readable bool ({}); no marks "
              "this scene",
              s_Value.status == PropertyLocation::Status::Missing ? std::string("missing")
              : s_Value.status == PropertyLocation::Status::Fault ? FaultText(s_Value.faultCode)
                                                                  : fmt::format("{} bytes", s_Value.typeSize));
        return;
    }

    m_Scene.photo = s_Entity;
    LogTo(fr::LogTopic::Loadout, "suspect marks: IsPhotoModeActive found ({})",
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

// The look keywords' ids and the target keyword's, from the registered names: once per scene, read again (a few
// times, a few seconds apart) while they are not registered yet.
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
        LogTo(fr::LogTopic::Loadout, "suspect marks: no keyword manager (read {} of {})", m_Scene.nameReads,
              kMaxNameReads);
        return;
    }

    m_Scene.lookIds.clear();
    m_Scene.targetId.reset();

    for (uint32_t i = 0; i < std::min<uint32_t>(s_Read->count, static_cast<uint32_t>(kMaxKeywordNames)); ++i) {
        const KeywordNamesOut::Entry& s_Entry = s_Read->entries[i];

        if (const std::optional<Look> s_Look = fr::looks::ParseLook(s_Entry.text))
            m_Scene.lookIds[s_Entry.id] = *s_Look;
        else if (fr::looks::IsTargetKeyword(s_Entry.text))
            m_Scene.targetId = s_Entry.id;
    }

    m_Scene.namesRead = !m_Scene.lookIds.empty() && m_Scene.targetId;
    LogTo(fr::LogTopic::Loadout,
          "suspect marks: keyword names (read {} of {}): {} registered{}, {} look keywords, the target keyword {}",
          m_Scene.nameReads, kMaxNameReads, s_Read->count, s_Read->capped ? " (cut short)" : "", m_Scene.lookIds.size(),
          m_Scene.targetId ? "found" : "not found");
}

// The suspects of the last outfit scan while every one of them is still an activated actor (their bits read again);
// a new scan when one left, or (at most once a second) while none was found. A suspect found again keeps its looks.
void SuspectLookMarks::RefreshSuspects(double p_Now) {
    std::vector<Suspect>& s_Cache = m_Scene.suspects;
    std::vector<ActorRef> s_Live;
    size_t s_Total = 0;

    if (!Globals::ActorManager) {
        s_Cache.clear();
        return;
    }

    if (const uint32_t s_Code = ReadActivatedActors(Globals::ActorManager, s_Live, &s_Total)) {
        Fault("reading the activated actors", s_Code);
        s_Cache.clear();
        return;
    }

    if (!s_Cache.empty()) {
        std::vector<const ZActor*> s_CachedActors;
        std::vector<const ZActor*> s_LiveActors;

        for (const Suspect& s_Suspect : s_Cache)
            s_CachedActors.push_back(s_Suspect.actor);

        for (const ActorRef& s_Ref : s_Live)
            s_LiveActors.push_back(s_Ref.second);

        const std::vector<bool> s_Listed = fr::looks::StillListed<const ZActor*>(s_CachedActors, s_LiveActors);
        size_t s_Gone = 0;

        for (size_t i = 0; i < s_Cache.size(); ++i) {
            ActorCore s_Core {};

            // Read only through an actor the engine lists now.
            if (!s_Listed[i] || SafeActorCore(s_Cache[i].actor, &s_Core) ||
                !fr::looks::IsSuspectOutfit(s_Core.outfit)) {
                ++s_Gone;
                continue;
            }

            s_Cache[i].alive = s_Core.alive;
            s_Cache[i].contractTarget = s_Core.contractTarget;
        }

        if (!s_Gone)
            return;
    }
    else if (p_Now - m_Scene.lastScanAt < kEmptyScanGap) {
        return;
    }

    m_Scene.lastScanAt = p_Now;
    std::vector<Suspect> s_Next;

    for (const auto& [s_Entity, s_Actor] : s_Live) {
        if (!s_Entity || !s_Actor || s_Next.size() >= kMaxSuspects)
            continue;

        ActorCore s_Core {};

        if (const DWORD s_Code = SafeActorCore(s_Actor, &s_Core)) {
            Fault("reading an actor", s_Code);
            continue;
        }

        if (!fr::looks::IsSuspectOutfit(s_Core.outfit))
            continue;

        Suspect s_Suspect;
        s_Suspect.entity = s_Entity;
        s_Suspect.actor = s_Actor;
        s_Suspect.alive = s_Core.alive;
        s_Suspect.contractTarget = s_Core.contractTarget;

        // Pointers compared only, never read through.
        for (const Suspect& s_Old : s_Cache) {
            if (s_Old.entity == s_Entity && s_Old.actor == s_Actor) {
                s_Suspect.holdsTarget = s_Old.holdsTarget;
                s_Suspect.looks = s_Old.looks;
                s_Suspect.sight = s_Old.sight;
            }
        }

        s_Next.push_back(std::move(s_Suspect));
    }

    s_Cache = std::move(s_Next);

    if (m_Scene.loggedSuspects != s_Cache.size()) {
        m_Scene.loggedSuspects = s_Cache.size();
        LogTo(fr::LogTopic::Loadout, "suspect marks: {} suspects", s_Cache.size());
    }
}

// The looks of the suspects not read yet: one walk of the keyword -> holders map, for the look and target ids only.
void SuspectLookMarks::ReadLooks() {
    if (std::all_of(m_Scene.suspects.begin(), m_Scene.suspects.end(),
                    [](const Suspect& p_Suspect) { return p_Suspect.looks.has_value(); }))
        return;

    auto s_Out = std::make_unique<KeywordHoldersOut>();
    std::memset(s_Out.get(), 0, sizeof(KeywordHoldersOut));

    for (const auto& [s_Id, s_Look] : m_Scene.lookIds) {
        if (s_Out->idCount < kMaxHolderKeywords)
            s_Out->ids[s_Out->idCount++] = s_Id;
    }

    if (m_Scene.targetId && s_Out->idCount < kMaxHolderKeywords)
        s_Out->ids[s_Out->idCount++] = *m_Scene.targetId;

    const auto s_Start = Clock::now();
    const DWORD s_Code = SafeKeywordHolders(s_Out.get());
    const double s_Ms = std::chrono::duration<double, std::milli>(Clock::now() - s_Start).count();

    if (s_Code) {
        Fault("reading the keyword holders", s_Code);
        return;
    }

    if (s_Out->noManager) {
        if (m_Scene.faults.insert("no keyword manager").second)
            LogTo(fr::LogTopic::Loadout, "suspect marks: no keyword manager; looks not read");
        return;
    }

    if (!m_Scene.holdersTimed) {
        m_Scene.holdersTimed = true;
        LogTo(fr::LogTopic::Loadout, "suspect marks: the keyword -> holders read took {:.3f} ms ({} keywords)", s_Ms,
              s_Out->idCount);
    }

    // A read cut short could miss a look, and so mark it wrong: none of it is kept (AC-006).
    bool s_Cut = s_Out->capped;

    for (size_t k = 0; k < s_Out->idCount; ++k)
        s_Cut = s_Cut || s_Out->counts[k] > kMaxHoldersPerKeyword;

    if (s_Cut) {
        if (m_Scene.faults.insert("holders cut short").second)
            LogTo(fr::LogTopic::Loadout, "suspect marks: the keyword -> holders read was cut short; looks not kept");
        return;
    }

    for (Suspect& s_Suspect : m_Scene.suspects) {
        if (s_Suspect.looks)
            continue;

        fr::looks::LookSet s_Looks;
        bool s_Target = false;

        for (size_t k = 0; k < s_Out->idCount; ++k) {
            ZEntityType** const* const s_Begin = s_Out->holders[k];
            ZEntityType** const* const s_End = s_Begin + s_Out->counts[k];

            if (std::find(s_Begin, s_End, s_Suspect.entity) == s_End)
                continue;

            if (m_Scene.targetId && s_Out->ids[k] == *m_Scene.targetId)
                s_Target = true;
            else if (const auto s_Look = m_Scene.lookIds.find(s_Out->ids[k]); s_Look != m_Scene.lookIds.end())
                s_Looks.Add(s_Look->second);
        }

        // An empty read is a read too early: tried again at the next poll.
        if (s_Looks.Empty())
            continue;

        s_Suspect.looks = s_Looks;
        s_Suspect.holdsTarget = s_Target;
    }
}

// The clue list, or why there is none. Logs the leader and the clue list on change.
std::optional<std::string> SuspectLookMarks::LeaderClues(std::vector<Look>* p_Clues) {
    std::vector<fr::looks::SuspectFlags> s_Flags;

    for (const Suspect& s_Suspect : m_Scene.suspects)
        s_Flags.push_back({s_Suspect.holdsTarget, s_Suspect.contractTarget});

    const fr::looks::LeaderPick s_Pick = fr::looks::LeaderOf(s_Flags);
    const size_t s_Unread = static_cast<size_t>(std::count_if(m_Scene.suspects.begin(), m_Scene.suspects.end(),
                                                              [](const Suspect& p_One) { return !p_One.looks; }));
    const std::string s_Leader = s_Pick.index
                                     ? fmt::format("suspect {} of {}", *s_Pick.index + 1, m_Scene.suspects.size())
                                     : fmt::format("none: {} ({} of {} suspects' looks not read)", s_Pick.why, s_Unread,
                                                   m_Scene.suspects.size());

    if (s_Leader != m_Scene.loggedLeader) {
        m_Scene.loggedLeader = s_Leader;
        LogTo(fr::LogTopic::Loadout, "suspect marks: leader: {}", s_Leader);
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
        LogTo(fr::LogTopic::Loadout, "suspect marks: clue list: {}", s_Text);
    }

    if (s_Clues.clues.empty())
        return "no clue list";

    *p_Clues = std::move(s_Clues.clues);
    return std::nullopt;
}

// One closest-hit ray from the camera to a suspect's head: clear when it hits nothing or the suspect. Every option
// keeps the probe's values (ray filter 0, static and dynamic colliders, no details). A fault turns rays off for the
// session; the output it half wrote is leaked, not destroyed (its destructor would release whatever is in it).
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
        LogTo(fr::LogTopic::Loadout, "suspect marks: RayCastClosestHit {}; no more rays, and so no marks, this session",
              FaultText(s_Code));
        return false;
    }

    if (s_Call.noManager) {
        if (m_Scene.faults.insert("no collision manager").second)
            LogTo(fr::LogTopic::Loadout, "suspect marks: no collision manager; no rays");
        return false;
    }

    if (!s_Call.returned && !s_Output->m_bHasHit)
        return true;

    return IsPartOf(s_Output->m_BlockingEntity.m_pObj, p_Target) ||
           IsPartOf(s_Output->m_pBlockingSpatialEntity.m_entityRef.m_pObj, p_Target);
}

// --- To the render thread ---

void SuspectLookMarks::Publish(std::vector<fr::looks::Mark> p_Marks, const fr::looks::Vec3& p_Head,
                               const fr::looks::ScreenPoint& p_Ours, const std::string& p_Why) {
    {
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache.marks = std::move(p_Marks);
        m_Cache.head = p_Head;
        m_Cache.ours = p_Ours;
    }

    if (p_Why != m_Scene.loggedMarks) {
        m_Scene.loggedMarks = p_Why;
        LogTo(fr::LogTopic::Loadout, "suspect marks: {}", p_Why);
    }
}

void SuspectLookMarks::Clear(const std::string& p_Why) {
    {
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache.marks.clear();
    }

    if (p_Why != m_Scene.loggedMarks) {
        m_Scene.loggedMarks = p_Why;
        LogTo(fr::LogTopic::Loadout, "suspect marks: none: {}", p_Why);
    }
}

void SuspectLookMarks::Draw() {
    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
    const float s_Width = s_Viewport->Size.x;
    const float s_Height = s_Viewport->Size.y;
    m_ViewWidth.store(s_Width, std::memory_order_relaxed);
    m_ViewHeight.store(s_Height, std::memory_order_relaxed);

    if (!m_On.load(std::memory_order_relaxed) || !m_CameraUp.load(std::memory_order_relaxed))
        return;

    // Real time: photo mode stops the game's clock, not the ticks.
    const double s_SinceTick =
        std::chrono::duration<double>(Clock::duration(SteadyNow() - m_LastTick.load(std::memory_order_relaxed)))
            .count();

    if (s_SinceTick > kStaleSeconds)
        return;

    Cache s_Cache;
    {
        std::lock_guard s_Lock(m_CacheMutex);
        s_Cache = m_Cache;
    }

    if (s_Cache.marks.empty())
        return;

    ImDrawList* const s_Draw = ImGui::GetForegroundDrawList();
    const fr::looks::ScreenPoint s_Origin {s_Viewport->Pos.x, s_Viewport->Pos.y};
    const auto s_Shift = [&](float p_X, float p_Y) {
        return fr::looks::ScreenPoint {s_Origin.x + p_X, s_Origin.y + p_Y};
    };
    const fr::looks::MarkRows s_Rows = fr::looks::MarkLayout(s_Width, s_Height, s_Cache.marks.size());

    if (s_Rows.place == fr::looks::MarkPlace::Nothing)
        return;

    if (s_Rows.place == fr::looks::MarkPlace::Rows) {
        for (size_t i = 0; i < s_Cache.marks.size() && i < s_Rows.centers.size(); ++i)
            DrawMark(s_Draw, s_Cache.marks[i].has, s_Shift(s_Rows.centers[i].x, s_Rows.centers[i].y), s_Rows.diameter,
                     s_Height);
    }
    else {
        const std::optional<fr::looks::FallbackRow> s_Row =
            fr::looks::FallbackLayout(s_Width, s_Height, s_Cache.marks.size());

        if (!s_Row)
            return;

        ImFont* const s_Font = ImGui::GetFont();
        const float s_Size = ImGui::GetFontSize() * fr::PickupNoticeFontScale(s_Width, s_Height);
        const float s_Pad = s_Size * 0.3f;
        const float s_Line = std::max(s_Row->markDiameter, s_Size);

        for (size_t i = 0; i < s_Cache.marks.size() && i < s_Row->slotCenters.size(); ++i) {
            const std::string_view s_Name = fr::looks::LookName(s_Cache.marks[i].clue);
            const float s_TextWidth =
                s_Font->CalcTextSizeA(s_Size, FLT_MAX, 0.0f, s_Name.data(), s_Name.data() + s_Name.size()).x;
            const float s_ItemWidth = s_Row->markDiameter + s_Pad + s_TextWidth;
            const float s_Left = s_Row->slotCenters[i] - s_ItemWidth / 2.0f;
            const float s_Middle = s_Row->top + s_Pad + s_Line / 2.0f;
            const fr::looks::ScreenPoint s_Min = s_Shift(s_Left - s_Pad, s_Row->top);
            const fr::looks::ScreenPoint s_Max =
                s_Shift(s_Left + s_ItemWidth + s_Pad, s_Row->top + s_Line + 2.0f * s_Pad);
            s_Draw->AddRectFilled(At(s_Min), At(s_Max), kTextBack);
            DrawMark(s_Draw, s_Cache.marks[i].has, s_Shift(s_Left + s_Row->markDiameter / 2.0f, s_Middle),
                     s_Row->markDiameter, s_Height);
            s_Draw->AddText(s_Font, s_Size, At(s_Shift(s_Left + s_Row->markDiameter + s_Pad, s_Middle - s_Size / 2.0f)),
                            IM_COL32_WHITE, s_Name.data(), s_Name.data() + s_Name.size());
        }
    }

    // Once per scene: the game thread's projection against the SDK's, for the camera's forward axis.
    if (!m_AxisChecked.exchange(true, std::memory_order_relaxed)) {
        SVector2 s_Sdk;

        if (SDK()->WorldToScreen(SVector3(s_Cache.head.x, s_Cache.head.y, s_Cache.head.z), s_Sdk)) {
            const fr::looks::AxisCheck s_Check =
                fr::looks::CompareProjections(s_Shift(s_Cache.ours.x, s_Cache.ours.y), {s_Sdk.x, s_Sdk.y});
            LogTo(fr::LogTopic::Loadout,
                  "suspect marks: {}projection check: ours ({:.0f}, {:.0f}), WorldToScreen ({:.0f}, {:.0f}), {:.1f} px "
                  "apart{}",
                  s_Check.warn ? "warning: " : "", s_Cache.ours.x + s_Origin.x, s_Cache.ours.y + s_Origin.y, s_Sdk.x,
                  s_Sdk.y, s_Check.pixels,
                  s_Check.warn ? " (over 20 px: the camera's forward axis or field of view is read wrong)" : "");
        }
        else {
            LogTo(fr::LogTopic::Loadout, "suspect marks: projection check: WorldToScreen put the head off screen");
        }
    }
}
