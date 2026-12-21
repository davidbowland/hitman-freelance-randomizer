#pragma once

// The NPC movement recorder (probe_roles, "Record NPC movement (for mapping new variants)", off by default;
// log only, Freelancer missions). Its lines are what
// scripts/gen-mover-table.py turns into src/randomizer/core/MoverTable.inc, the target
// pool's mover table; every line is written under the setting (LogIf):
// - The walk (once per load, at the first loading stage whose bricks have
//   entities): every actor and the loaded brick it is in, and the mission
//   brick ("roles pool: mission brick ...": its actors are the mission's own
//   targets, never rows).
// - The census: every activated actor's position and behavior type every
//   5 s of play for the whole mission, and a per-actor mover/stationary
//   summary at 180 s ("complete"), every 180 s after it and when the mission
//   ends ("whole mission"); an actor stops counting once it goes down (its
//   body may be carried). randomizer/core/RolesProbe.h has the numbers.
// - NPC down: every activated or spawned actor's alive bit about once a
//   second for the whole mission, and the Pacify events' repository ids: one
//   "npc down:" line per actor going down (randomizer/core/NpcDown.h). The generator
//   makes an actor taken down in a recording a good walker.
// A full variant's swapped-in scene counts as a mild mission (SceneOf.h; the
// walk finds the package's mission brick); its census is named by the scene
// as loaded (_scene_mamba, scene_grog, ...), so its mover table rows are its
// own, not the contract scene's.

#include "../core/NpcDown.h"
#include "../core/RolesProbe.h" // the pure logic (this header shares its name)

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

class ZActor;
class EventText;
struct STypeID;

class RolesProbe {
public:
    // At config load. Nothing runs when off.
    void Configure(bool p_On);

    bool On() const { return m_On; }

    // Whether the OnEventSent detour should hand events over.
    bool EventsWanted() const { return m_On && m_SceneOn.load(std::memory_order_relaxed); }

    // Game thread, from the SetLoadingStage detour. The entry points catch
    // and log whatever their body throws.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept;

    // Game thread, at a scene clear: a census not yet complete is summarized
    // as partial, else the whole mission's census is logged; then the scene
    // is forgotten.
    void OnSceneClear() noexcept;

    // Game thread, every play-mode frame: p_GameSeconds of play passed.
    void Tick(double p_GameSeconds) noexcept;

    // Any thread, from the OnEventSent detour: Pacify events only.
    void OnEventSent(uint32_t p_EventIndex, const EventText& p_Event) noexcept;

private:
    // A ZActor reached by the walk.
    struct WalkedActor {
        const ZActor* actor;
        uint64_t brickRid;
    };

    // One activated actor's census.
    struct Track {
        uint64_t id = 0;
        bool hasId = false;
        std::string name;      // quoted, or a fault note
        std::string actorType; // outfit kit actor type, or a note
        double firstAt = 0.0;
        fr::MotionTally motion;       // every sample until it went down
        std::optional<double> downAt; // s of play: dead or pacified (npc down); later positions not counted
        bool alive = false;
        bool enabled = false;
        bool bitsKnown = false;
        std::optional<fr::Guid> repo;
        std::optional<fr::Guid> outfit;   // m_OutfitRepositoryID at the first sample
        std::optional<uint64_t> brickRid; // the brick the walk found the actor in
        size_t dirtySkipped = 0;          // samples skipped: stale cached transform
    };

    // An actor the NPC-down watch polls.
    struct Watched {
        ZEntityType** entity;
        const ZActor* actor;
        std::optional<uint64_t> id;
        std::optional<fr::Guid> repo;
    };

    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context);
    void SceneClear();
    void FrameTick(double p_GameSeconds);
    void EventSent(const EventText& p_Event);

    void Begin(ZEntitySceneContext* p_Context, const char* p_Stage);
    void EnsureBegun(ZEntitySceneContext* p_Context, const char* p_Stage);
    void Forget();
    void ResolveTypes();
    bool Walk(ZEntitySceneContext* p_Context, const char* p_Stage);
    void LogMissionBrick(const TArray<SBrickAllocationInfo>& p_Bricks);
    std::vector<std::pair<ZEntityType**, const ZActor*>> ActivatedActors(size_t* p_Total);
    void Sample();
    void LogCensus(fr::CensusKind p_Kind);
    void EndCensus();
    void PollDowns();
    void MarkDown(const void* p_Actor);
    void LogDown(const Watched& p_Watched, fr::DownKind p_Kind);
    void LogDownSummary();
    const ZActor* ActorOf(ZEntityType** p_Entity) const;

    bool m_On = false;

    // Game thread, per load.
    bool m_Begun = false;
    std::string m_Scene;      // as loaded: names the census (a full variant's own scene)
    std::string m_SceneLabel; // for the log: m_Scene and, when swapped, what it counts as (SceneOf.h)
    bool m_Mission = false;
    bool m_Mild = false;
    bool m_Walked = false;
    const STypeID* m_ActorType = nullptr;
    std::optional<uint64_t> m_MissionBrickRid;
    std::string m_MissionBrickPath;
    std::vector<WalkedActor> m_Actors;
    bool m_Playing = false;
    double m_Elapsed = 0.0;
    double m_NextSampleAt = 0.0;
    size_t m_SampleCount = 0;
    bool m_CensusDone = false;  // the complete (or partial) census was logged
    double m_NextWholeAt = 0.0; // s of play: the next whole-mission census
    size_t m_CensusSamples = 0; // m_SampleCount at the last census logged
    uint32_t m_CensusLines = 0;
    std::unordered_map<const void*, Track> m_Tracks; // by ZActor
    std::vector<const void*> m_TrackOrder;           // first-seen order
    size_t m_BehaviorReads = 0;
    size_t m_BehaviorUnreadable = 0;
    size_t m_DirtySkipped = 0;            // samples skipped for a stale cached transform
    std::set<std::string> m_FaultsLogged; // one fault line per kind per load
    fr::DownWatch m_Down;
    std::unordered_map<const void*, Watched> m_Watched; // by ZActor
    double m_NextDownPollAt = 0.0;
    size_t m_DownLines = 0;
    size_t m_PacifyUnmatched = 0;

    // Any thread.
    std::atomic<bool> m_SceneOn {false}; // a Freelancer mission is loaded: Pacify events are read
    std::mutex m_PacifyMutex;
    std::vector<fr::Guid> m_PendingPacify; // Pacify events' repository ids, for the next poll
    size_t m_PacifyDropped = 0;            // past kNpcDownMaxPending
};
