#pragma once

// Suspect look marks (suspect_look_marks; the pure part is core/SuspectLooks.h, namespace fr::looks). In a showdown,
// while 47 looks through the camera, the game lists the leader's looks as clue rows; this puts a check or an X at the
// end of each row for the suspect in the camera's reticle, or on screen shapes the rows were not measured on, a row of
// marks and clue names under the game's STATUS line.
//
// Game thread (Tick, every frame of play; polls 4 times a real second, as photo mode stops the game's clock):
// - Once per scene: IsPhotoModeActive (evergreen_setup) and where its m_bValue is; the keyword names, for the look
//   ids and EVERGREEN_SUSPECT_TARGET's.
// - Every frame between polls while the camera was up at the last one: IsPhotoModeActive.m_bValue, so the marks go
//   the frame after the camera comes down; while marks are shown, Kill events taken in and the living suspects'
//   heads and body spans projected again (no ray; each one's body frame from the last poll), so they go the frame
//   the shown suspect is killed or leaves the reticle or the screen, or another suspect's head or body span enters
//   the reticle, until the next poll decides.
// - Each poll: IsPhotoModeActive.m_bValue. Only while it is true: the suspects (by outfit, cached, the cache checked
//   against the activated actor list before each read, scanned again by fr::looks::ScanDue: at once when one left,
//   every few real seconds while one may be missing; each one's repository id read at the scan); their looks (one
//   keyword -> holders read, the look and target ids only, until every suspect's looks are known, retried as
//   fr::looks::HolderRetry says; a suspect's looks are kept once a read counts, fr::looks::CountsAsRead, and given up
//   on after kMaxLooksReads reads that do not); the leader (fr::looks::LeaderOf) and the clue list; then for each
//   living suspect (fr::looks::NotKilled: alive and not named by this scene's Kill events, or its repository id
//   unread; a knocked-out one counts) within 80 m, its body frame (fr::looks::FrameOf: from its
//   ZSpatialEntity::CalculateBounds box when plausible, else the fixed 1.7 m head and 0.9-1.9 m span), whose head
//   touches the camera's reticle (fr::looks::HeadOf, fr::looks::ProjectHead with the camera's matrix, its GetFovYDeg
//   and the viewport size Draw last published, fr::looks::HeadInReticle) or whose body span does
//   (fr::looks::BodyInReticle, as the head point may be off), a ray from the camera to the head (or to the span's
//   points in the reticle), debounced by fr::looks::SightGate. The suspect in view is the one visible suspect with a
//   read repository id whose head touches the reticle (fr::looks::SoleInReticle; none, so no marks, when another one
//   whose head or span is there is visible or its ray is clear at this poll, its gate not settled yet, or when the
//   scan found more than kMaxSuspects suspects); its marks go to the render thread under m_CacheMutex. So does an
//   on-screen living suspect's head, marks or not, for the projection check (fr::looks::PickAxisSample: one far
//   enough off center when there is one).
// - No ImGui or WorldToScreen here: both are render-thread only.
//
// Any thread (OnEventSent, while a showdown is played): Kill events' repository ids (fr::looks::KilledBy), taken in
// at the next poll.
//
// Render thread (Draw): publishes the viewport size; with the setting on, the camera up for kAxisWarmupSeconds and a
// Tick within kStaleSeconds (real time), until the session's projection check is decided (fr::looks::AxisGate),
// projects the published head with the camera's matrix and field of view read in that frame (guarded, read only, the
// cached transform never refreshed) and compares it with the SDK's WorldToScreen of the same point in the same frame,
// so a moving camera cannot make them differ. Marks are drawn, on ImGui's foreground draw list with no heap
// allocation of its own, only once the check has passed. A failed check turns the marks off for the session: a wrong
// forward axis could mark a suspect behind the camera. A fault reading the camera here is no sample.
//
// Every entity pointer is dropped at the scene clear and when a load begins (a restart can skip the clear). Engine
// reads are guarded (Guard.h); a ray that faults turns rays, and so marks, off for the session. The log
// ("suspect marks:", log_loadout): the suspect count, the leader or why none, the clue list, marks shown or why not
// (fr::looks::MarksLog: on change, at most once a second and 40 times a scene), faults once per step, the keyword ->
// holders read time and holder counts once per scene, each suspect's raw bounds and head point once per scene
// ("suspect marks: bounds"), its posture class when it changes (at most kMaxPostureLines a scene), the projection
// check's verdict once per session. No GUIDs,
// event JSON or actor names.

#include "../core/SuspectLooks.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

class EventText;
class ZActor;

class SuspectLookMarks {
public:
    // At config load.
    void Configure(bool p_On) { m_On.store(p_On, std::memory_order_relaxed); }

    // Game thread, from the SetLoadingStage detour.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept;

    // Game thread: every entity is forgotten, the marks cleared.
    void OnSceneClear() noexcept;

    // Game thread, every frame of play.
    void Tick() noexcept;

    // Whether the OnEventSent detour should hand events over (a showdown is being played).
    bool EventsWanted() const { return m_EventsOn.load(std::memory_order_relaxed); }

    // Any thread, from the OnEventSent detour: Kill and Pacify events (only a Kill's victim loses its marks).
    void OnEventSent(const EventText& p_Event) noexcept;

    // Render thread.
    void Draw();

private:
    // Real seconds without a Tick before Draw hides the marks (menus, loading).
    static constexpr double kStaleSeconds = 0.5;
    // Real seconds the camera must have been up before Draw samples the projection check.
    static constexpr double kAxisWarmupSeconds = 0.5;
    // Keyword -> holders reads per suspect per scene that may leave its looks incomplete before it is given up on.
    static constexpr size_t kMaxLooksReads = 20;
    // CalculateBounds' include and exclude flags: everything, nothing left out (their bits are undocumented).
    static constexpr uint32_t kBoundsInclude = 0xFFFFFFFFu;
    static constexpr uint32_t kBoundsExclude = 0;
    // Posture change lines per scene, all suspects together, before a note that further changes are not logged.
    static constexpr size_t kMaxPostureLines = 40;

    struct Suspect {
        ZEntityType** entity = nullptr;
        const ZActor* actor = nullptr;
        bool alive = false;
        std::optional<fr::Guid> repo; // read at the scan; empty: unread
        bool contractTarget = false;
        bool holdsTarget = false;
        std::optional<fr::looks::LookSet> looks; // kept once a read counts (fr::looks::CountsAsRead)
        size_t looksReads = 0;                   // keyword -> holders reads that tried this suspect's looks
        fr::looks::SightGate sight;
        // At the last poll: its head or body span in the reticle within range, its ray blocked and its gate settled
        // hidden, so ShownStillInReticle need not count it.
        bool hiddenInReticle = false;
        // Where its head and body span are, as offsets from its origin: from its bounds at the last poll, or the fixed
        // guess (fr::looks::FrameOf). Kept between polls, where the origin is read again but not the bounds.
        fr::looks::BodyFrame frame;
        bool boundsLogged = false;                         // its raw bounds were logged this scene
        std::optional<fr::looks::Posture> loggedPosture; // the posture class last logged for it

        // Looks not read yet, and reads left to try (kMaxLooksReads per scene).
        bool LooksToRead() const { return !looks && looksReads < kMaxLooksReads; }
    };

    // What the render thread draws and checks; trivially copyable, so Draw's copy allocates nothing.
    struct Cache {
        fr::looks::FixedList<fr::looks::Mark, fr::looks::kMaxMarks> marks;
        std::optional<fr::looks::Vec3> axisHead; // a head on screen at the last poll, for the projection check
    };

    // What one scene gathers; dropped whole at its end.
    struct Scene {
        fr::looks::PollTimer poll {0.25};
        bool photoSearched = false;
        ZEntityType** photo = nullptr; // IsPhotoModeActive
        uintptr_t photoValue = 0;      // its m_bValue's storage, when it has no getter
        bool photoGetter = false;      // m_bValue is read through the engine

        bool namesRead = false;
        double namesReadAt = -1'000.0;
        size_t nameReads = 0;
        std::map<int32_t, fr::looks::Look> lookIds;
        std::optional<int32_t> targetId;

        std::vector<Suspect> suspects;
        bool overCap = false; // the last scan found more than kMaxSuspects suspects: no marks, as some go uncounted
        std::optional<size_t> shown; // the suspect whose marks are published, until they are cleared
        double lastScanAt = -1'000.0;
        bool leaderFound = false; // at the last poll
        bool holdersTimed = false;
        fr::looks::HolderRetry holders;

        std::set<fr::Guid> killed; // the repository ids this scene's Kill events named (fr::looks::KilledBy)
        size_t postureLines = 0;   // posture change lines logged this scene

        std::set<std::string> faults;
        std::optional<size_t> loggedSuspects;
        std::string loggedLeader;
        std::string loggedClues;
        fr::looks::MarksLog marksLog;
    };

    void Poll(double p_Now);
    std::optional<bool> ReadPhoto();
    void FindPhoto();
    void ReadLookIds(double p_Now);
    void RefreshSuspects(double p_Now);
    void ReadLooks(double p_Now);
    std::optional<std::string> LeaderClues(std::vector<fr::looks::Look>* p_Clues);
    bool RayClear(const fr::looks::Vec3& p_From, const fr::looks::Vec3& p_To, ZEntityType** p_Target);
    void TakeKillEvents();
    fr::looks::BodyFrame ReadFrame(Suspect& p_Suspect, size_t p_Index, const fr::looks::Vec3& p_Origin);
    void LogMarks(const std::string& p_Text);
    void Publish(const std::vector<fr::looks::Mark>& p_Marks, const std::string& p_Why);
    void PublishAxis(const std::optional<fr::looks::Vec3>& p_Head);
    void Clear(const std::string& p_Why);
    void NoteCameraFaults(uint32_t p_CameraFault, uint32_t p_PositionFault);
    bool ShownStillInReticle();
    void CheckAxis(const fr::looks::Vec3& p_Head, const fr::looks::ScreenPoint& p_Origin, float p_Width,
                   float p_Height);
    void Forget();
    void Fault(const char* p_Step, uint32_t p_Code);

    std::atomic<bool> m_On {true};
    std::atomic<int64_t> m_LastTick {0}; // steady_clock ticks of the last Tick
    std::atomic<bool> m_CameraUp {false};
    std::atomic<float> m_ViewWidth {0.0f}; // published by Draw
    std::atomic<float> m_ViewHeight {0.0f};
    // The projection check failed: no marks for the rest of the session.
    std::atomic<bool> m_AxisOff {false};

    // Render thread: the session's projection check; Draw draws marks only once it passed.
    fr::looks::AxisGate m_AxisGate;
    std::optional<double> m_CameraUpSince; // real seconds; since when Draw has seen the camera up
    bool m_AxisFaultLogged = false;        // a fault reading the camera in CheckAxis was logged

    // Game thread.
    bool m_Playing = false;   // a showdown is being played
    bool m_WasOff = false;    // the setting was off at the last Tick: clear the marks before polling again
    bool m_RaysOff = false;   // a ray faulted: none, so no marks, for the rest of the session
    bool m_CameraOff = false; // reading the current camera faulted: not read again this session
    bool m_BoundsOff = false; // CalculateBounds faulted: not called again this session (heads guessed)
    Scene m_Scene;

    std::mutex m_CacheMutex;
    Cache m_Cache;

    // Any thread.
    std::atomic<bool> m_EventsOn {false};
    std::mutex m_EventMutex;
    std::set<fr::Guid> m_PendingKills; // Kill events' repository ids since the last poll
};
