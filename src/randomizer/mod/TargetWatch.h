#pragma once

// The target watch (always on, log only, Freelancer missions): the mission's picked targets and their going down,
// written with Log (always, whatever the Logs settings), as they are few and only useful when already in the log.
// - Picks: from eLoading_ScenePlaying, every activated and spawned actor's contract-target bit (m_bContractTarget,
//   which the game sets on the targets the ZVsTargetPicker picked, and on any later pick) is read about once a
//   second for the whole mission: one "target picks (game):" line per actor marked (and per one unmarked again),
//   with where it stands in the target pool as the mod left it (TargetPoolSwap::Book: a vanilla entry, or swapped in
//   for whom and why), then a summary of the actors marked now.
// - When no actor is marked by fr::kPoolFallbackAfter s of play, the picks are taken as unreadable: one
//   "target pool (mod):" line per actor of the pool as the mod left it (candidates, not confirmed targets), and
//   those are watched for going down instead.
// - Down: each watched actor's alive bit, and the game's Kill and Pacify events (any thread; matched by repository
//   id at the next poll): one "target down (game pick):" or "target down (mod pool):" line per going down, however
//   far 47 is (randomizer/core/TargetPicks.h).

#include "../core/TargetPicks.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class TargetPoolSwap;
class ZActor;
class EventText;

class TargetWatch {
public:
    // pro.repo's name of an item (empty when unknown), for a kill's item.
    using ItemName = std::function<std::string(const fr::Guid& p_Id)>;

    TargetWatch(const TargetPoolSwap& p_Pool, ItemName p_ItemName);

    // Whether the OnEventSent detour should hand events over (a Freelancer mission is being played).
    bool EventsWanted() const { return m_SceneOn.load(std::memory_order_relaxed); }

    // Game thread, from the SetLoadingStage detour (after the target pool). The entry points catch and log whatever
    // their body throws.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept;
    // Game thread, at a scene clear: the summary, then the scene is forgotten.
    void OnSceneClear() noexcept;
    // Game thread, every play-mode frame: p_GameSeconds of play passed.
    void Tick(double p_GameSeconds) noexcept;
    // Any thread, from the OnEventSent detour: Kill and Pacify events only.
    void OnEventSent(const EventText& p_Event) noexcept;

private:
    struct Watched {
        ZEntityType** entity = nullptr;
        const ZActor* actor = nullptr;
        std::optional<uint64_t> id;
        std::optional<fr::Guid> repo;
        fr::TargetSource source = fr::TargetSource::GamePick;
    };

    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context);
    void FrameTick(double p_GameSeconds);
    void EventSent(const EventText& p_Event);
    void Poll();
    void StartFallback();
    Watched& Watch(ZEntityType** p_Entity, const ZActor* p_Actor, fr::TargetSource p_Source);
    // p_Seen: the actor is in this poll's actor lists (only then is a stale position refreshed).
    fr::TargetFacts Facts(const Watched& p_Watched, bool p_Seen) const;
    void LogDown(const Watched& p_Watched, bool p_Seen, const fr::TargetDownCall& p_Call, const std::string& p_Cause);
    void LogSummary();
    bool TakeLine();
    void Forget();

    const TargetPoolSwap& m_Pool;
    ItemName m_ItemName;

    // Game thread, per load.
    bool m_Mission = false;
    bool m_Playing = false;
    double m_Elapsed = 0.0;
    double m_NextPollAt = 0.0;
    bool m_Fallback = false;                    // watching the mod's pool (no actor marked in time)
    bool m_FallbackChecked = false;             // the fallback's time came (whatever it found)
    std::unordered_set<uint64_t> m_PoolHandles; // the fallback: the pool's actor entities
    fr::PickWatch m_Picks;
    fr::TargetDownWatch m_Downs;
    std::unordered_map<const void*, Watched> m_Watched; // by ZActor: picked actors, or the fallback's pool actors
    size_t m_Lines = 0;
    size_t m_PoolLines = 0;
    size_t m_DownLines = 0;
    size_t m_ReadFaults = 0;

    // Any thread.
    std::atomic<bool> m_SceneOn {false};
    std::mutex m_EventMutex;
    std::vector<fr::DownEvent> m_PendingEvents; // Kill and Pacify events since the last poll
    size_t m_EventsDropped = 0;                 // past kTargetMaxPendingEvents
};
