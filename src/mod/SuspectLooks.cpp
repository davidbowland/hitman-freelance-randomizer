// Suspect look marks (see SuspectLooks.h). Every raw engine read follows the guard pattern in Guard.h; the decisions
// are fr::looks' (core/SuspectLooks.h).

#include "SuspectLooks.h"

#include "ActorReads.h"
#include "EngineText.h"  // FaultText
#include "EntityReads.h" // ReadPosition
#include "EntityWalk.h"  // FindSetupBrickEntities, LocateProperty, ReadEngineBytes, ReadProperty
#include "EventText.h"
#include "Guard.h"
#include "KeywordReads.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "SceneKinds.h" // fr::IsShowdownScene
#include "SceneOf.h"

#include "../core/KeywordHolders.h"
#include "../core/PickupNotice.h" // fr::PickupNoticeFontScale
#include "../core/TargetPicks.h"  // fr::ParseDownEvent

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
constexpr size_t kMaxSuspects = 12;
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

// The current camera's matrix (its cached transform, never refreshed: no write) and field of view, or why not.
struct CameraRead {
    std::optional<fr::looks::CameraMatrix> matrix;
    float fov = 0.0f;
    std::string_view why;       // with no matrix
    uint32_t cameraFault = 0;   // GetCurrentCamera or GetFovYDeg faulted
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

    if (!std::isfinite(s_Camera.fov) || !(s_Camera.fov > 0.0f) || !(s_Camera.fov < 180.0f)) {
        s_Read.why = "the camera's field of view is not readable";
        return s_Read;
    }

    const PositionRead s_Eye = ReadPosition(s_Camera.entity, false);
    s_Read.positionFault = s_Eye.faultCode;

    if (!s_Eye.at || !s_Eye.axes) {
        s_Read.why = "the camera's position is not readable";
        return s_Read;
    }

    const std::array<float, 9>& s_Axes = *s_Eye.axes;
    s_Read.matrix = fr::looks::CameraMatrix {{s_Axes[0], s_Axes[1], s_Axes[2]},
                                             {s_Axes[3], s_Axes[4], s_Axes[5]},
                                             {s_Axes[6], s_Axes[7], s_Axes[8]},
                                             {s_Eye.at->x, s_Eye.at->y, s_Eye.at->z}};
    s_Read.fov = s_Camera.fov;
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

std::string PointText(const fr::looks::Vec3& p_Point) {
    return fmt::format("({:.2f}, {:.2f}, {:.2f})", p_Point.x, p_Point.y, p_Point.z);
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

    for (const fr::looks::MarkShape::Stroke& s_Stroke : s_Shape.strokes) {
        std::array<ImVec2, 3> s_Points {};

        for (size_t i = 0; i < s_Stroke.size(); ++i)
            s_Points[i] = At(s_Stroke[i]);

        p_Draw->AddPolyline(s_Points.data(), static_cast<int>(s_Stroke.size()), IM_COL32_WHITE, s_Shape.stroke);

        // Round ends and joints.
        for (size_t i = 0; i < s_Stroke.size(); ++i)
            p_Draw->AddCircleFilled(s_Points[i], s_Shape.stroke / 2.0f, IM_COL32_WHITE);
    }
}

} // namespace

// --- Entry points ---

void SuspectLookMarks::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    // A load begins: a restart may come without a scene clear.
    if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded)
        Forget();

    if (!p_Context || p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
        return;

    Contained(kTag, "loading stage", [&] {
        m_Playing = fr::IsShowdownScene(SceneOf(p_Context));

        if (m_Playing) {
            // An event thread past the m_EventsOn check when Forget ran may have queued one of the last play's
            // events since: dropped before this play.
            {
                std::lock_guard s_Lock(m_EventMutex);
                m_PendingKills.clear();
            }

            m_EventsOn.store(true, std::memory_order_relaxed);
        }

        if (m_Playing && m_On.load(std::memory_order_relaxed))
            LogTo(fr::LogTopic::Loadout, "suspect marks: a showdown: on{}{}{}",
                  m_RaysOff ? "; no marks (a ray faulted earlier this session)" : "",
                  m_CameraOff ? "; no marks (reading the camera faulted earlier this session)" : "",
                  m_AxisOff.load(std::memory_order_relaxed)
                      ? "; no marks (the projection check failed earlier this session)"
                      : "");
    });
}

void SuspectLookMarks::OnSceneClear() noexcept {
    Forget();
}

void SuspectLookMarks::Forget() {
    m_Playing = false;
    m_EventsOn.store(false, std::memory_order_relaxed);
    m_CameraUp.store(false, std::memory_order_relaxed);
    Contained(kTag, "forget", [&] {
        m_Scene = Scene();
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache = Cache();
    });
}

void SuspectLookMarks::OnEventSent(const EventText& p_Event) noexcept {
    if (!m_EventsOn.load(std::memory_order_relaxed))
        return;

    Contained(kTag, "event", [&] {
        const std::optional<std::string_view> s_Json = p_Event.Json();

        if (!s_Json)
            return;

        const std::optional<fr::DownEvent> s_Event = fr::ParseDownEvent(*s_Json);

        if (!s_Event)
            return;

        // A Pacify names no one here: a knocked-out suspect keeps its marks.
        const std::optional<fr::Guid> s_Killed = fr::looks::KilledBy(s_Event->kind, s_Event->repo);

        if (!s_Killed)
            return;

        std::lock_guard s_Lock(m_EventMutex);
        m_PendingKills.insert(*s_Killed);
    });
}

void SuspectLookMarks::TakeKillEvents() {
    std::set<fr::Guid> s_Kills;
    {
        std::lock_guard s_Lock(m_EventMutex);
        s_Kills.swap(m_PendingKills);
    }

    m_Scene.killed.merge(s_Kills);
}

void SuspectLookMarks::Tick() noexcept {
    m_LastTick.store(SteadyNow(), std::memory_order_relaxed);

    if (!m_Playing)
        return;

    // Off: no lock, no work. Draw shows nothing while the setting is off; the marks are cleared when it comes on.
    if (!m_On.load(std::memory_order_relaxed)) {
        m_WasOff = true;
        m_CameraUp.store(false, std::memory_order_relaxed);
        return;
    }

    if (m_WasOff) {
        m_WasOff = false;
        Contained(kTag, "on", [&] { Clear("the setting was off"); });
    }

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
        else if (m_Scene.shown && !ShownStillInReticle()) {
            Clear("the suspect in view left the reticle, or could not be projected");
        }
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
    // No head for the projection check until this poll finds one.
    PublishAxis(std::nullopt);
    TakeKillEvents();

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

    if (m_AxisOff.load(std::memory_order_relaxed)) {
        Clear("the projection check failed earlier this session");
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
        Clear(fmt::format("more than {} suspects, so some are not counted", kMaxSuspects));
        return;
    }

    ReadLooks(p_Now);
    std::vector<Look> s_Clues;
    const std::optional<std::string> s_NoClues = LeaderClues(&s_Clues);

    if (m_CameraOff) {
        Clear("reading the current camera faulted earlier this session");
        return;
    }

    const CameraRead s_Camera = ReadCamera();
    NoteCameraFaults(s_Camera.cameraFault, s_Camera.positionFault);

    if (!s_Camera.matrix) {
        Clear(std::string(s_Camera.why));
        return;
    }

    const fr::looks::CameraMatrix& s_Matrix = *s_Camera.matrix;
    const fr::looks::Vec3& s_From = s_Matrix.trans;
    const float s_Width = m_ViewWidth.load(std::memory_order_relaxed);
    const float s_Height = m_ViewHeight.load(std::memory_order_relaxed);

    if (!fr::looks::UsableViewport(s_Width, s_Height)) {
        Clear("no screen size yet");
        return;
    }

    // Each living suspect (knocked out included) within range whose head or body span is in the reticle: a ray,
    // debounced. With no clue list, only the projection check's head is looked for.
    std::vector<fr::looks::ScreenSuspect> s_InReticle;
    std::vector<fr::looks::Vec3> s_OnScreenHeads;
    std::vector<fr::looks::ScreenPoint> s_OnScreenPoints;

    for (size_t i = 0; i < m_Scene.suspects.size(); ++i) {
        Suspect& s_Suspect = m_Scene.suspects[i];
        s_Suspect.hiddenInReticle = false;

        if (!fr::looks::NotKilled(s_Suspect.alive, s_Suspect.repo, m_Scene.killed))
            continue;

        const PositionRead s_At = ReadPosition(s_Suspect.entity, false);

        if (s_At.faultCode)
            Fault("reading a suspect's position", s_At.faultCode);

        if (!s_At.at)
            continue;

        // The pick: the head point (from the live bounds, or the fixed guess) and its ball against the reticle, and a
        // ray to that point. A rival: that, or any point of the body span (the head point may be off), with a ray to
        // the span's points in the reticle until one is clear.
        const fr::looks::Vec3 s_Origin {s_At.at->x, s_At.at->y, s_At.at->z};
        s_Suspect.frame = ReadFrame(s_Suspect, i, s_Origin);
        const fr::looks::Vec3 s_Head = fr::looks::HeadOf(s_Origin, s_Suspect.frame);
        const std::optional<fr::looks::ScreenHead> s_Screen =
            fr::looks::ProjectHead(s_Matrix, s_Camera.fov, s_Width, s_Height, s_Head);

        if (!s_Screen)
            continue;

        if (fr::looks::OnScreen(s_Screen->point, s_Width, s_Height)) {
            s_OnScreenHeads.push_back(s_Head);
            s_OnScreenPoints.push_back(s_Screen->point);
        }

        const float s_Meters = Distance(s_From, s_Head);

        if (s_NoClues || s_Meters > fr::looks::kSightRangeMeters)
            continue;

        const bool s_HeadIn = fr::looks::HeadInReticle(*s_Screen, s_Width, s_Height);
        std::vector<fr::looks::Vec3> s_Aims; // where to ray

        if (s_HeadIn) {
            s_Aims.push_back(s_Head);
        }
        else {
            for (const fr::looks::Vec3& s_Point : fr::looks::BodyPointsOf(s_Origin, s_Suspect.frame)) {
                const std::optional<fr::looks::ScreenHead> s_Part =
                    fr::looks::ProjectHead(s_Matrix, s_Camera.fov, s_Width, s_Height, s_Point);

                if (s_Part && fr::looks::HeadInReticle(*s_Part, s_Width, s_Height))
                    s_Aims.push_back(s_Point);
            }
        }

        if (s_Aims.empty())
            continue;

        bool s_Clear = false;

        for (const fr::looks::Vec3& s_Aim : s_Aims) {
            s_Clear = RayClear(s_From, s_Aim, s_Suspect.entity);

            if (m_RaysOff) {
                Clear("a ray faulted, so no rays");
                return;
            }

            if (s_Clear)
                break;
        }

        const bool s_Shown = s_Suspect.sight.Update(p_Now, s_Clear, s_Meters);
        s_Suspect.hiddenInReticle = !s_Shown && !s_Clear;
        s_InReticle.push_back({i, s_Screen->point.x, s_Screen->point.y, s_Shown, s_Screen->reach, s_Clear, !s_HeadIn,
                               s_Suspect.repo.has_value()});
    }

    if (const std::optional<size_t> s_Axis = fr::looks::PickAxisSample(s_OnScreenPoints, s_Width, s_Height))
        PublishAxis(s_OnScreenHeads[*s_Axis]);

    if (s_NoClues) {
        Clear(*s_NoClues);
        return;
    }

    const std::optional<size_t> s_InView = fr::looks::SoleInReticle(s_InReticle, s_Width, s_Height);

    if (!s_InView) {
        const auto s_Pickable = [](const fr::looks::ScreenSuspect& p_One) {
            return p_One.visible && p_One.pickable && !p_One.bodyInReticle;
        };
        Clear(s_InReticle.empty() ? "no living suspect in the reticle within 80 m"
              : std::any_of(s_InReticle.begin(), s_InReticle.end(), s_Pickable)
                  ? "two or more suspects in the reticle in plain view, or coming into it"
                  : "no suspect with a known id and its head in the reticle in plain view yet");
        return;
    }

    const Suspect& s_Seen = m_Scene.suspects[*s_InView];
    const std::vector<fr::looks::Mark> s_Marks = fr::looks::Marks(s_Clues, s_Seen.looks);

    if (s_Marks.empty()) {
        Clear("the looks of the suspect in view are not read");
        return;
    }

    const size_t s_Has = static_cast<size_t>(
        std::count_if(s_Marks.begin(), s_Marks.end(), [](const fr::looks::Mark& p_Mark) { return p_Mark.has; }));
    const std::string s_Why = fmt::format("shown for suspect {} of {}: {} checks, {} X", *s_InView + 1,
                                          m_Scene.suspects.size(), s_Has, s_Marks.size() - s_Has);
    Publish(s_Marks, s_Why);
    m_Scene.shown = *s_InView;
}

// Game-thread camera faults: one reading the current camera stops camera reads for the session; one reading its
// position is logged once per scene.
void SuspectLookMarks::NoteCameraFaults(uint32_t p_CameraFault, uint32_t p_PositionFault) {
    if (p_CameraFault) {
        m_CameraOff = true;
        LogTo(fr::LogTopic::Loadout, "suspect marks: reading the current camera {}; not read again this session",
              FaultText(p_CameraFault));
    }

    if (p_PositionFault)
        Fault("reading the camera's position", p_PositionFault);
}

// A suspect's body frame from its bounds (ZSpatialEntity::CalculateBounds, guarded; fr::looks::FrameOf judges them).
// Logged once per suspect per scene with the raw box, so the log tells whether the box is world space and follows
// the body; then a line when its posture class changes (at most kMaxPostureLines a scene). A fault reading bounds
// turns bounds reads off for the session: the fixed guess from then on.
fr::looks::BodyFrame SuspectLookMarks::ReadFrame(Suspect& p_Suspect, size_t p_Index, const fr::looks::Vec3& p_Origin) {
    std::optional<fr::looks::Box> s_Box;
    std::string s_BoxText = "bounds reads off this session";

    if (!m_BoundsOff) {
        const SpatialBoundsRead s_Read = ReadSpatialBounds(p_Suspect.entity, kBoundsInclude, kBoundsExclude);

        if (s_Read.faultCode) {
            m_BoundsOff = true;
            LogTo(fr::LogTopic::Loadout,
                  "suspect marks: bounds: CalculateBounds {}; not called again this session (heads guessed)",
                  FaultText(s_Read.faultCode));
        }

        if (s_Read.bounds) {
            const std::array<float, 6>& s_B = *s_Read.bounds;
            s_Box = fr::looks::Box {{s_B[0], s_B[1], s_B[2]}, {s_B[3], s_B[4], s_B[5]}};
            s_BoxText = fmt::format("box min {} max {} ({:.2f} m tall)", PointText(s_Box->min), PointText(s_Box->max),
                                    s_Box->max.z - s_Box->min.z);
        }
        else {
            s_BoxText = s_Read.faultCode ? "no box (a fault)" : s_Read.spatial ? "no box" : "no box (not spatial)";
        }
    }

    const fr::looks::BodyFrame s_Frame = fr::looks::FrameOf(p_Origin, s_Box);
    const bool s_First = !p_Suspect.boundsLogged;
    const bool s_Changed = p_Suspect.loggedPosture && *p_Suspect.loggedPosture != s_Frame.posture;

    if (!s_First && !s_Changed)
        return s_Frame;

    const std::string s_Detail =
        fmt::format("origin {}, {}, head {} from {}", PointText(p_Origin), s_BoxText,
                    PointText(fr::looks::HeadOf(p_Origin, s_Frame)),
                    s_Frame.posture == fr::looks::Posture::Guessed ? "the fixed guess" : "the bounds");

    if (s_First) {
        p_Suspect.boundsLogged = true;
        p_Suspect.loggedPosture = s_Frame.posture;
        LogTo(fr::LogTopic::Loadout, "suspect marks: bounds: suspect {} of {}: {} (flags 0x{:08X}/0x{:08X}): {}",
              p_Index + 1, m_Scene.suspects.size(), fr::looks::PostureName(s_Frame.posture), kBoundsInclude,
              kBoundsExclude, s_Detail);
        return s_Frame;
    }

    const fr::looks::Posture s_Was = *p_Suspect.loggedPosture;
    p_Suspect.loggedPosture = s_Frame.posture;

    if (m_Scene.postureLines > kMaxPostureLines)
        return s_Frame;

    if (++m_Scene.postureLines > kMaxPostureLines) {
        LogTo(fr::LogTopic::Loadout,
              "suspect marks: bounds: {} posture changes logged this scene; further changes not logged",
              kMaxPostureLines);
        return s_Frame;
    }

    LogTo(fr::LogTopic::Loadout, "suspect marks: bounds: suspect {} of {}: {} -> {}: {}", p_Index + 1,
          m_Scene.suspects.size(), fr::looks::PostureName(s_Was), fr::looks::PostureName(s_Frame.posture), s_Detail);
    return s_Frame;
}

// Between polls, while marks are shown: whether the shown suspect is still alive and not killed (this frame's Kill
// events taken in) and its head still touches the reticle with no other suspect's head or body span that may be seen
// (the poll's test, fr::looks::SoleInReticle), so a fast pan cannot leave one suspect's marks over another until the
// next poll. Each suspect's body frame is the last poll's, moved with its origin. No ray: another living suspect
// within range whose head or body span touches the reticle counts as maybe seen unless the last poll found it there
// with its sight blocked. At most kMaxSuspects position reads a frame, and no bounds reads.
bool SuspectLookMarks::ShownStillInReticle() {
    if (!m_Scene.shown || *m_Scene.shown >= m_Scene.suspects.size() || m_CameraOff)
        return false;

    TakeKillEvents();
    const float s_Width = m_ViewWidth.load(std::memory_order_relaxed);
    const float s_Height = m_ViewHeight.load(std::memory_order_relaxed);

    if (!fr::looks::UsableViewport(s_Width, s_Height))
        return false;

    const CameraRead s_Camera = ReadCamera();
    NoteCameraFaults(s_Camera.cameraFault, s_Camera.positionFault);

    if (!s_Camera.matrix)
        return false;

    fr::looks::FixedList<fr::looks::ScreenSuspect, kMaxSuspects> s_InReticle;

    for (size_t i = 0; i < m_Scene.suspects.size(); ++i) {
        const Suspect& s_Suspect = m_Scene.suspects[i];
        const bool s_IsShown = i == *m_Scene.shown;

        if (!fr::looks::NotKilled(s_Suspect.alive, s_Suspect.repo, m_Scene.killed)) {
            if (s_IsShown)
                return false;

            continue;
        }

        if (!s_IsShown && s_Suspect.hiddenInReticle)
            continue;

        const PositionRead s_At = ReadPosition(s_Suspect.entity, false);

        if (s_At.faultCode)
            Fault("reading a suspect's position", s_At.faultCode);

        if (!s_At.at) {
            if (s_IsShown)
                return false;

            continue;
        }

        const fr::looks::Vec3 s_Origin {s_At.at->x, s_At.at->y, s_At.at->z};
        const fr::looks::Vec3 s_Head = fr::looks::HeadOf(s_Origin, s_Suspect.frame);
        const std::optional<fr::looks::ScreenHead> s_Screen =
            fr::looks::ProjectHead(*s_Camera.matrix, s_Camera.fov, s_Width, s_Height, s_Head);

        if (!s_Screen) {
            if (s_IsShown)
                return false;

            continue;
        }

        // As at the poll: one past the sight range is never rayed, so never counts.
        if (!s_IsShown && Distance(s_Camera.matrix->trans, s_Head) > fr::looks::kSightRangeMeters)
            continue;

        const bool s_BodyIn = !s_IsShown && fr::looks::BodyInReticle(*s_Camera.matrix, s_Camera.fov, s_Width,
                                                                     s_Height, s_Origin, s_Suspect.frame);
        s_InReticle.push_back({i, s_Screen->point.x, s_Screen->point.y, s_IsShown, s_Screen->reach, !s_IsShown,
                               s_BodyIn, s_IsShown || s_Suspect.repo.has_value()});
    }

    const std::span<const fr::looks::ScreenSuspect> s_All(s_InReticle.begin(), s_InReticle.size());
    return fr::looks::SoleInReticle(s_All, s_Width, s_Height) == m_Scene.shown;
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
// a new scan as fr::looks::ScanDue says (when one left, or every few seconds while one may be missing). A suspect
// found again keeps its looks.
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

    size_t s_Gone = 0;

    if (!s_Cache.empty()) {
        std::vector<const ZActor*> s_CachedActors;
        std::vector<const ZActor*> s_LiveActors;

        for (const Suspect& s_Suspect : s_Cache)
            s_CachedActors.push_back(s_Suspect.actor);

        for (const ActorRef& s_Ref : s_Live)
            s_LiveActors.push_back(s_Ref.second);

        const std::vector<bool> s_Listed = fr::looks::StillListed<const ZActor*>(s_CachedActors, s_LiveActors);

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
    }

    const fr::looks::SuspectSetState s_State {
        s_Gone > 0, s_Cache.empty(),
        std::any_of(s_Cache.begin(), s_Cache.end(), [](const Suspect& p_One) { return p_One.LooksToRead(); }),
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

        if (s_Next.size() >= kMaxSuspects) {
            s_OverCap = true;
            continue;
        }

        Suspect s_Suspect;
        s_Suspect.entity = s_Entity;
        s_Suspect.actor = s_Actor;
        s_Suspect.alive = s_Core.alive;
        s_Suspect.contractTarget = s_Core.contractTarget;

        // Pointers compared only, never read through.
        for (const Suspect& s_Old : s_Cache) {
            if (s_Old.entity == s_Entity && s_Old.actor == s_Actor) {
                s_Suspect.repo = s_Old.repo;
                s_Suspect.holdsTarget = s_Old.holdsTarget;
                s_Suspect.looks = s_Old.looks;
                s_Suspect.looksReads = s_Old.looksReads;
                s_Suspect.sight = s_Old.sight;
                s_Suspect.frame = s_Old.frame;
                s_Suspect.boundsLogged = s_Old.boundsLogged;
                s_Suspect.loggedPosture = s_Old.loggedPosture;
            }
        }

        if (!s_Suspect.repo)
            s_Suspect.repo = ReadActorRepo(s_Entity);

        s_Next.push_back(std::move(s_Suspect));
    }

    s_Cache = std::move(s_Next);
    m_Scene.overCap = s_OverCap;

    if (s_OverCap && m_Scene.faults.insert("suspect cap").second)
        LogTo(fr::LogTopic::Loadout, "suspect marks: more than {} suspects; no marks this scene", kMaxSuspects);

    if (m_Scene.loggedSuspects != s_Cache.size()) {
        m_Scene.loggedSuspects = s_Cache.size();
        LogTo(fr::LogTopic::Loadout, "suspect marks: {} suspects", s_Cache.size());
    }
}

// The looks of the suspects not read yet: one walk of the keyword -> holders map, for the look and target ids only.
// Retried every poll at first, then every few seconds while it is cut short or a suspect keeps reading empty;
// a suspect whose looks read incomplete kMaxLooksReads times is not tried again this scene.
void SuspectLookMarks::ReadLooks(double p_Now) {
    using Outcome = fr::looks::HolderRetry::Outcome;

    if (std::none_of(m_Scene.suspects.begin(), m_Scene.suspects.end(),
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

    // The suspects whose looks are read this time, in the tally's entity order (a suspect past its capacity waits for
    // a later read).
    std::vector<Suspect*> s_Reading;

    for (Suspect& s_Suspect : m_Scene.suspects) {
        if (s_Suspect.LooksToRead() && s_Tally.AddEntity(s_Suspect.entity))
            s_Reading.push_back(&s_Suspect);
    }

    const auto s_Start = Clock::now();
    const DWORD s_Code = SafeKeywordHolders(s_Out.get());
    const double s_Ms = std::chrono::duration<double, std::milli>(Clock::now() - s_Start).count();

    // Slowed the first time: the log says so once per scene.
    const auto s_Record = [&](Outcome p_Outcome, std::string_view p_Why) {
        if (m_Scene.holders.Record(p_Now, p_Outcome) && m_Scene.faults.insert("holders slowed").second)
            LogTo(fr::LogTopic::Loadout, "suspect marks: {}; the keyword -> holders read now retries every {:.0f} s",
                  p_Why, fr::looks::HolderRetry::kSlowSeconds);
    };

    if (s_Code) {
        Fault("reading the keyword holders", s_Code);
        s_Record(Outcome::Capped, "the keyword -> holders read faulted");
        return;
    }

    if (s_Out->noManager) {
        if (m_Scene.faults.insert("no keyword manager").second)
            LogTo(fr::LogTopic::Loadout, "suspect marks: no keyword manager; looks not read");
        s_Record(Outcome::Missing, "no keyword manager");
        return;
    }

    if (!m_Scene.holdersTimed) {
        m_Scene.holdersTimed = true;
        std::string s_Counts;

        for (size_t k = 0; k < s_Tally.KeywordCount(); ++k) {
            const auto s_Look = m_Scene.lookIds.find(s_Tally.KeywordAt(k));
            const std::string_view s_Name =
                s_Look != m_Scene.lookIds.end() ? fr::looks::LookName(s_Look->second) : std::string_view("TARGET");
            s_Counts += fmt::format("{}{} {} ({})", s_Counts.empty() ? "" : ", ", s_Name, s_Tally.Holders(k),
                                    s_Tally.Matches(k));
        }

        LogTo(fr::LogTopic::Loadout,
              "suspect marks: the keyword -> holders read took {:.3f} ms ({} keywords, {} suspects, {} nodes{}); "
              "holders (suspects among them): {}",
              s_Ms, s_Tally.KeywordCount(), s_Tally.EntityCount(), s_Tally.Walked(),
              s_Tally.Capped() ? ", cut short" : "", s_Counts);
    }

    // A read cut short (the node cap, an implausible map) could miss a look, and so mark it wrong: none of it is kept.
    if (s_Tally.Capped()) {
        if (m_Scene.faults.insert("holders cut short").second)
            LogTo(fr::LogTopic::Loadout, "suspect marks: the keyword -> holders read was cut short; looks not kept");
        s_Record(Outcome::Capped, "the keyword -> holders read hit its cap");
        return;
    }

    for (size_t e = 0; e < s_Reading.size(); ++e) {
        Suspect& s_Suspect = *s_Reading[e];
        ++s_Suspect.looksReads;
        fr::looks::LookSet s_Looks;
        bool s_Target = false;

        for (size_t k = 0; k < s_Tally.KeywordCount(); ++k) {
            if (!s_Tally.Holds(k, e))
                continue;

            if (m_Scene.targetId && s_Tally.KeywordAt(k) == *m_Scene.targetId)
                s_Target = true;
            else if (const auto s_Look = m_Scene.lookIds.find(s_Tally.KeywordAt(k)); s_Look != m_Scene.lookIds.end())
                s_Looks.Add(s_Look->second);
        }

        // A read with no hair look, or several, is partial or wrong (read too early): tried again at the next poll, up
        // to kMaxLooksReads times.
        if (!fr::looks::CountsAsRead(s_Looks)) {
            if (!s_Suspect.LooksToRead() && m_Scene.faults.insert("looks reads capped").second)
                LogTo(fr::LogTopic::Loadout,
                      "suspect marks: a suspect's looks read incomplete {} times; not read again this scene (logged "
                      "once per scene)",
                      kMaxLooksReads);
            continue;
        }

        s_Suspect.looks = s_Looks;
        s_Suspect.holdsTarget = s_Target;
    }

    const size_t s_Empty = static_cast<size_t>(std::count_if(m_Scene.suspects.begin(), m_Scene.suspects.end(),
                                                             [](const Suspect& p_One) { return !p_One.looks; }));
    s_Record(s_Empty ? Outcome::Missing : Outcome::Complete,
             fmt::format("{} of {} suspects' looks keep reading incomplete", s_Empty, m_Scene.suspects.size()));
}

// The clue list, or why there is none. Logs the leader and the clue list on change.
std::optional<std::string> SuspectLookMarks::LeaderClues(std::vector<Look>* p_Clues) {
    std::vector<fr::looks::SuspectFlags> s_Flags;

    for (const Suspect& s_Suspect : m_Scene.suspects)
        s_Flags.push_back({s_Suspect.holdsTarget, s_Suspect.contractTarget});

    const fr::looks::LeaderPick s_Pick = fr::looks::LeaderOf(s_Flags);
    m_Scene.leaderFound = s_Pick.index.has_value();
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
// keeps the values the earlier showdown probe runs measured with (ray filter 0, static and dynamic colliders, no
// details). A fault turns rays off for the session; the output it half wrote is leaked, not destroyed (its destructor
// would release whatever is in it).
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

void SuspectLookMarks::Publish(const std::vector<fr::looks::Mark>& p_Marks, const std::string& p_Why) {
    {
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache.marks = {};

        for (const fr::looks::Mark& s_Mark : p_Marks)
            m_Cache.marks.push_back(s_Mark);
    }

    LogMarks(p_Why);
}

void SuspectLookMarks::LogMarks(const std::string& p_Text) {
    switch (m_Scene.marksLog.Offer(SteadySeconds(), p_Text)) {
        case fr::looks::MarksLog::Write::Nothing: break;
        case fr::looks::MarksLog::Write::Line: LogTo(fr::LogTopic::Loadout, "suspect marks: {}", p_Text); break;
        case fr::looks::MarksLog::Write::CapNote:
            LogTo(fr::LogTopic::Loadout, "suspect marks: {} marks lines logged this scene; further changes not logged",
                  fr::looks::MarksLog::kMaxLines);
            break;
    }
}

void SuspectLookMarks::PublishAxis(const std::optional<fr::looks::Vec3>& p_Head) {
    std::lock_guard s_Lock(m_CacheMutex);
    m_Cache.axisHead = p_Head;
}

void SuspectLookMarks::Clear(const std::string& p_Why) {
    m_Scene.shown.reset();
    {
        std::lock_guard s_Lock(m_CacheMutex);
        m_Cache.marks = {};
    }

    LogMarks("none: " + p_Why);
}

// The projection check, until the session's verdict is in: the published head projected with the camera read in this
// frame, against WorldToScreen of the same point in the same frame. A failed check (fr::looks::AxisGate) turns the
// marks off for the session (the game thread sees m_AxisOff at its next poll; Draw stops at once). A fault reading the
// camera here is no sample: logged once, and the check tries again next frame.
void SuspectLookMarks::CheckAxis(const fr::looks::Vec3& p_Head, const fr::looks::ScreenPoint& p_Origin, float p_Width,
                                 float p_Height) {
    const CameraRead s_Camera = ReadCamera();

    if (s_Camera.cameraFault || s_Camera.positionFault) {
        if (!m_AxisFaultLogged) {
            m_AxisFaultLogged = true;
            LogTo(fr::LogTopic::Loadout,
                  "suspect marks: reading the camera for the projection check {}; no sample; logged once per session",
                  FaultText(s_Camera.cameraFault ? s_Camera.cameraFault : s_Camera.positionFault));
        }

        return;
    }

    if (!s_Camera.matrix)
        return;

    // From the viewport's corner, as are the marks.
    const std::optional<fr::looks::ScreenPoint> s_Ours =
        fr::looks::Project(*s_Camera.matrix, s_Camera.fov, p_Width, p_Height, p_Head);

    if (!s_Ours || !fr::looks::OnScreen(*s_Ours, p_Width, p_Height))
        return;

    SVector2 s_Sdk;
    std::optional<fr::looks::ScreenPoint> s_Theirs; // WorldToScreen's, moved to the viewport's corner too

    if (SDK()->WorldToScreen(SVector3(p_Head.x, p_Head.y, p_Head.z), s_Sdk))
        s_Theirs = fr::looks::ScreenPoint {s_Sdk.x - p_Origin.x, s_Sdk.y - p_Origin.y};

    const fr::looks::AxisGate::Verdict s_Verdict =
        m_AxisGate.Add(fr::looks::JudgeProjection(*s_Ours, s_Theirs, p_Width, p_Height));

    if (s_Verdict == fr::looks::AxisGate::Verdict::Undecided)
        return;

    const std::string s_Sample =
        s_Theirs
            ? fmt::format("ours ({:.0f}, {:.0f}), WorldToScreen ({:.0f}, {:.0f}), {:.1f} px apart", s_Ours->x,
                          s_Ours->y, s_Theirs->x, s_Theirs->y, fr::looks::CompareProjections(*s_Ours, *s_Theirs).pixels)
            : fmt::format("ours ({:.0f}, {:.0f}), WorldToScreen put the head behind the camera", s_Ours->x, s_Ours->y);

    if (s_Verdict == fr::looks::AxisGate::Verdict::Passed) {
        LogTo(fr::LogTopic::Loadout, "suspect marks: projection check passed: {}", s_Sample);
        return;
    }

    m_AxisOff.store(true, std::memory_order_relaxed);
    LogTo(fr::LogTopic::Loadout,
          "suspect marks: warning: projection check failed {} times with no pass (over {:.0f} px apart, or behind the "
          "camera): the camera's forward axis or field of view is read wrong; last: {}; no marks for the rest of the "
          "session",
          fr::looks::AxisGate::kFailsNeeded, fr::looks::kAxisCheckWarnPixels, s_Sample);
}

void SuspectLookMarks::Draw() {
    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
    const float s_Width = s_Viewport->Size.x;
    const float s_Height = s_Viewport->Size.y;
    m_ViewWidth.store(s_Width, std::memory_order_relaxed);
    m_ViewHeight.store(s_Height, std::memory_order_relaxed);

    if (!m_On.load(std::memory_order_relaxed) || !m_CameraUp.load(std::memory_order_relaxed) ||
        m_AxisOff.load(std::memory_order_relaxed)) {
        m_CameraUpSince.reset();
        return;
    }

    const double s_Now = SteadySeconds();

    if (!m_CameraUpSince)
        m_CameraUpSince = s_Now;

    // Real time: photo mode stops the game's clock, not the ticks.
    const double s_SinceTick =
        std::chrono::duration<double>(Clock::duration(SteadyNow() - m_LastTick.load(std::memory_order_relaxed)))
            .count();

    if (s_SinceTick > kStaleSeconds)
        return;

    // A plain copy: Cache holds no heap memory.
    Cache s_Cache;
    {
        std::lock_guard s_Lock(m_CacheMutex);
        s_Cache = m_Cache;
    }

    const fr::looks::ScreenPoint s_Origin {s_Viewport->Pos.x, s_Viewport->Pos.y};

    // Not in the camera's first moments, while it may still be moving into place.
    if (s_Cache.axisHead && m_AxisGate.Current() == fr::looks::AxisGate::Verdict::Undecided &&
        s_Now - *m_CameraUpSince >= kAxisWarmupSeconds)
        CheckAxis(*s_Cache.axisHead, s_Origin, s_Width, s_Height);

    // Marks only once the projection check has passed.
    if (s_Cache.marks.empty() || m_AxisGate.Current() != fr::looks::AxisGate::Verdict::Passed ||
        m_AxisOff.load(std::memory_order_relaxed))
        return;

    ImDrawList* const s_Draw = ImGui::GetForegroundDrawList();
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
        const float s_Bottom = s_Row->top + s_Line + 2.0f * s_Pad;

        // Nothing rather than a box crossing into the subtitles.
        if (s_Bottom > s_Row->bottom)
            return;

        for (size_t i = 0; i < s_Cache.marks.size() && i < s_Row->slotCenters.size(); ++i) {
            const std::string_view s_Name = fr::looks::LookName(s_Cache.marks[i].clue);
            const float s_TextWidth =
                s_Font->CalcTextSizeA(s_Size, FLT_MAX, 0.0f, s_Name.data(), s_Name.data() + s_Name.size()).x;
            const float s_ItemWidth = s_Row->markDiameter + s_Pad + s_TextWidth;
            const float s_Left = s_Row->slotCenters[i] - s_ItemWidth / 2.0f;
            const float s_Middle = s_Row->top + s_Pad + s_Line / 2.0f;
            const fr::looks::ScreenPoint s_Min = s_Shift(s_Left - s_Pad, s_Row->top);
            const fr::looks::ScreenPoint s_Max = s_Shift(s_Left + s_ItemWidth + s_Pad, s_Bottom);
            s_Draw->AddRectFilled(At(s_Min), At(s_Max), kTextBack);
            DrawMark(s_Draw, s_Cache.marks[i].has, s_Shift(s_Left + s_Row->markDiameter / 2.0f, s_Middle),
                     s_Row->markDiameter, s_Height);
            s_Draw->AddText(s_Font, s_Size, At(s_Shift(s_Left + s_Row->markDiameter + s_Pad, s_Middle - s_Size / 2.0f)),
                            IM_COL32_WHITE, s_Name.data(), s_Name.data() + s_Name.size());
        }
    }
}
