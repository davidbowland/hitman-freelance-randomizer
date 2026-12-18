#pragma once

// Suspect look marks (suspect_look_marks; the pure part is core/SuspectLooks.h, namespace fr::looks). In a showdown,
// while 47 looks through the camera, the game lists the leader's looks as clue rows; this puts a check or an X at the
// end of each row for the suspect in the camera's reticle, or on screen shapes the rows were not measured on, a row of
// marks and clue names under the game's STATUS line.
//
// Game thread (Tick, every frame of play; polls 4 times a real second, as photo mode stops the game's clock):
// - Once per scene: IsPhotoModeActive (evergreen_setup) and where its m_bValue is; the keyword names, for the look
//   ids and EVERGREEN_SUSPECT_TARGET's.
// - Each poll: IsPhotoModeActive.m_bValue. Only while it is true: the suspects (by outfit, cached, the cache checked
//   against the activated actor list before each read, scanned again by fr::looks::ScanDue: at once when one left,
//   every few real seconds while one may be missing); their looks (one keyword -> holders read, the look ids only,
//   until every suspect's looks are known, retried as fr::looks::HolderRetry says; a suspect's looks are kept once
//   the read is non-empty); the leader (fr::looks::LeaderOf) and the clue list; then for each living suspect within
//   80 m whose head projects into the camera's reticle (fr::looks::Project with the camera's matrix, its GetFovYDeg
//   and the viewport size Draw last published), a ray from the camera to the head, debounced by fr::looks::SightGate.
//   The suspect in view is the visible one nearest the center; its marks go to the render thread under
//   m_CacheMutex. So does, while the camera holds still (fr::looks::CameraStill), the head of the on-screen suspect
//   nearest the center, marks or not, for the projection check.
// - No ImGui or WorldToScreen here: both are render-thread only.
//
// Render thread (Draw): publishes the viewport size; with the setting on, the camera up and a Tick within
// kStaleSeconds (real time), checks Project's head point against the SDK's WorldToScreen until the scene's check is
// decided (fr::looks::AxisGate), and draws any marks on ImGui's foreground draw list, with no heap allocation of its
// own. A failed check turns the marks off for the session: a wrong forward axis could mark a suspect behind the
// camera.
//
// Every entity pointer is dropped at the scene clear and when a load begins (a restart can skip the clear). Engine
// reads are guarded (Guard.h); a ray that faults turns rays, and so marks, off for the session. The log
// ("suspect marks:", log_loadout): the suspect count, the leader or why none, the clue list, marks shown or why not
// (each on change), faults once per step, the keyword -> holders read time and holder counts once per scene, the
// projection check's verdict. No GUIDs, event JSON or actor names.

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

    // Render thread.
    void Draw();

private:
    // Real seconds without a Tick before Draw hides the marks (menus, loading).
    static constexpr double kStaleSeconds = 0.5;

    struct Suspect {
        ZEntityType** entity = nullptr;
        const ZActor* actor = nullptr;
        bool alive = false;
        bool contractTarget = false;
        bool holdsTarget = false;
        std::optional<fr::looks::LookSet> looks; // kept once a read is non-empty
        fr::looks::SightGate sight;
    };

    // A head for the projection check: where it is and where Project put it.
    struct AxisHead {
        fr::looks::Vec3 head {};
        fr::looks::ScreenPoint ours {};
        uint64_t poll = 0; // which poll published it: one sample per poll
    };

    // What the render thread draws and checks; trivially copyable, so Draw's copy allocates nothing.
    struct Cache {
        fr::looks::FixedList<fr::looks::Mark, fr::looks::kMaxMarks> marks;
        std::optional<AxisHead> axis;
        uint64_t scene = 0; // counts scenes, so Draw starts its check over in a new one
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
        double lastScanAt = -1'000.0;
        bool leaderFound = false; // at the last poll
        bool holdersTimed = false;
        fr::looks::HolderRetry holders;

        // The camera at the last poll, for fr::looks::CameraStill.
        std::optional<fr::looks::CameraMatrix> lastCamera;
        float lastFov = 0.0f;
        uint64_t polls = 0;

        std::set<std::string> faults;
        std::optional<size_t> loggedSuspects;
        std::string loggedLeader;
        std::string loggedClues;
        std::string loggedMarks;
    };

    void Poll(double p_Now);
    std::optional<bool> ReadPhoto();
    void FindPhoto();
    void ReadLookIds(double p_Now);
    void RefreshSuspects(double p_Now);
    void ReadLooks(double p_Now);
    std::optional<std::string> LeaderClues(std::vector<fr::looks::Look>* p_Clues);
    bool RayClear(const fr::looks::Vec3& p_From, const fr::looks::Vec3& p_To, ZEntityType** p_Target);
    void Publish(const std::vector<fr::looks::Mark>& p_Marks, const std::string& p_Why);
    void PublishAxis(const std::optional<AxisHead>& p_Axis);
    void Clear(const std::string& p_Why);
    void CheckAxis(const Cache& p_Cache, const fr::looks::ScreenPoint& p_Origin, float p_Width, float p_Height);
    void Forget();
    void Fault(const char* p_Step, uint32_t p_Code);

    std::atomic<bool> m_On {true};
    std::atomic<int64_t> m_LastTick {0}; // steady_clock ticks of the last Tick
    std::atomic<bool> m_CameraUp {false};
    std::atomic<float> m_ViewWidth {0.0f}; // published by Draw
    std::atomic<float> m_ViewHeight {0.0f};
    std::atomic<bool> m_AxisOff {false}; // the projection check failed: no marks for the rest of the session

    // Render thread: this scene's projection check.
    fr::looks::AxisGate m_AxisGate;
    uint64_t m_AxisScene = 0;    // the Cache::scene m_AxisGate belongs to
    uint64_t m_AxisLastPoll = 0; // the last poll it took a sample from

    // Game thread.
    bool m_Playing = false;   // a showdown is being played
    bool m_WasOff = false;    // the setting was off at the last Tick: clear the marks before polling again
    uint64_t m_Scenes = 0;    // scenes forgotten so far (Cache::scene)
    bool m_RaysOff = false;   // a ray faulted: none, so no marks, for the rest of the session
    bool m_CameraOff = false; // reading the current camera faulted: not read again this session
    Scene m_Scene;

    std::mutex m_CacheMutex;
    Cache m_Cache;
};
