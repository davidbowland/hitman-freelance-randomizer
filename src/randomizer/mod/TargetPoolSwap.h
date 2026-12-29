#pragma once

// Target pool shuffle (target_pool, on by default). In a
// Freelancer mild mission, at eLoading_SceneAllocated (the first stage whose
// bricks have entities; measured in game, the pool is there and
// unchanged at eLoading_SceneStarted, long before the first target event),
// replaces one seeded share of the target pool (drawn per mission load from
// the scene seed, between target_pool_swap_min and _max) with other
// always-present scene actors, drawn at random from these: the walkers (the
// actors the scene's mover table, randomizer/core/MoverTable.h, lists as good walkers or
// other walkers: fr::TargetPoolWalkers; a MoverTier::Stopper row counts as
// standing still), guards or civilians, and (target_pool_any_guard) guards who
// are not walkers; any slot may take any of them. About 1 swap in 10
// (fr::kStanderSwapPercent) takes a guard who is not a walker (a stationary
// guard) and the rest take walkers, the good walkers before the others, while
// both last. A scene without a table gets guards only. Walkers come from any
// loaded brick but the mission brick. Other guards join only with
// target_pool_any_guard: the bricks of the pool's start-enabled actors give
// any guard, other bricks (never the mission brick) the stopper guards the
// table lists (who stand).
// The write target is the ZVsTargetPicker in the mission brick (the
// C++ entity that picks, m_aActors at 0x2A8), cross-checked against the
// Helper_Evergreen_Spawn_Targets template's m_aActors (written too when it is
// a separate copy). Elements are overwritten in place: no allocation. The
// pool's excluded entries (never targets here), then its stationary ones
// (with a mover table: the start-enabled civilians it does not list as
// walkers), are the first slots swapped, beyond the share, by eligible actors
// while they last (never by such a civilian: one stands in place all mission).
// A stationary entry nothing replaces stays as it is; the excluded ones nothing
// replaces are dropped, however short the pool gets (an error is logged below
// fr::kMinTargetPoolLength, five entries), by moving each TArray's end down
// (kept entries from the tail fill their slots), only when m_aVolumes is
// empty and every header holds the list as read (otherwise they stay, logged
// as an error). Anything unreadable, unexpected or faulting leaves the pool
// untouched. The selection is fr::PlanTargetSwaps (randomizer/core/TargetPool.h).
// The full Landslide, the full Author and the full Icon count as mild
// Sapienza (SceneOf.h), with the package's mission brick; the full Landslide
// and the full Icon with their own scene's mover table (keyed by the scene
// as loaded), the full Author with mild Sapienza's (its day crowd)
// until its own is recorded. The full Marrakesh night counts as
// mild Marrakesh, with its own scene's mover table (the night level's
// crowds), and Kong Tuo-Kwang and Matthieu Mendola are never targets. The
// main story mission's targets at each location (fr::StoryTargets: the
// Washington twins at Sgail, ...) are never targets, whatever is loaded.

#include "Feature.h"
#include "TargetPicks.h" // fr::PoolBook
#include "TargetPool.h"
#include "Seed.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class TargetPoolSwap final : public Feature {
public:
    // At config load. Off (or with no known seed), nothing is swapped in, but
    // the people who can never be targets in a mild mission (the main story
    // mission's targets there, a loaded map variant's own targets, the NPCs
    // it strands or shuts in: fr::TargetPoolExclusions) are still taken out
    // of its pool.
    // Each mission load draws one share of its pool between p_ShareMin and
    // p_ShareMax (target_pool_swap_min, _max). p_AnyGuard makes every guard of
    // the pool's bricks a candidate, not only the listed ones (target_pool_any_guard).
    void Configure(bool p_On, double p_ShareMin, double p_ShareMax, bool p_AnyGuard);

    // Game thread, from the SetLoadingStage detour (before the original). p_Seed
    // is the mission's seed resolved before the scene loaded. Catches and logs
    // whatever its body throws.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                        const std::optional<fr::SeedResolution>& p_Seed) noexcept;

    // Game thread, at a scene clear: forgets the load (not what was written:
    // a rebuilt pool holding it again would be left alone).
    void OnSceneClear(const SceneClear&) noexcept override;

    // On (or taking people out of the pool), and not yet done with this load
    // (it tries again at a later loading stage). Read after OnLoadingStage in
    // the same stage.
    bool WaitingForLaterStage() const noexcept { return (m_On || m_ExclusionsOnly) && !m_Done; }

    // Game thread: the pool of this load as the mod left it (each actor's slot, brick and whether the mod swapped
    // it in), for the target watch (TargetWatch.h). Not read: a load whose pool the mod did not read (not a mild
    // mission, or it stopped before reading it).
    const fr::PoolBook& Book() const noexcept { return m_Book; }

private:
    // One TArray<TEntityRef<ZActor>> m_aActors, read raw.
    struct RawElement {
        ZEntityType** entity = nullptr;
        void* actor = nullptr; // the TEntityRef's interface pointer (ZActor*)

        bool operator==(const RawElement&) const = default;
    };

    struct RawPool {
        ZEntityType** owner = nullptr;
        uint64_t ownerId = 0;
        std::string ownerClass;
        uintptr_t property = 0; // the TArray's own address
        uintptr_t elements = 0; // its first element
        std::vector<RawElement> items;
        std::string why; // empty when read
    };

    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                      const std::optional<fr::SeedResolution>& p_Seed);
    // False when the bricks have no entities yet (tried again at the next stage).
    // p_Swaps false: no swaps, only the people who can never be targets here are taken out.
    bool Run(ZEntitySceneContext* p_Context, const fr::SeedResolution& p_Seed, const char* p_Stage, bool p_Swaps);
    RawPool ReadPool(ZEntityType** p_Owner) const;
    // Hot missions and showdowns: logs every picker's pool (no swap). False when the bricks have no entities yet.
    bool LogOtherPools(ZEntitySceneContext* p_Context, const char* p_Stage);

    bool m_On = false;
    fr::ShareRange m_Shares {fr::kDefaultTargetPoolSwapMin, fr::kDefaultTargetPoolSwapMax};
    bool m_AnyGuard = fr::kDefaultTargetPoolAnyGuard;

    // Per load.
    bool m_Done = false;           // ran (wrote or decided not to) this load
    bool m_ExclusionsOnly = false; // this load runs without swaps (taking people out only)
    fr::PoolBook m_Book;           // the pool as read, then as written

    // The last list this mod wrote (entity pointers in pool order), across
    // loads: a pool found holding exactly it was not rebuilt and is left alone.
    std::vector<ZEntityType**> m_LastWritten;
    // The book of that list (each actor's slot, brick and origin), restored with it.
    fr::PoolBook m_LastWrittenBook;
};
