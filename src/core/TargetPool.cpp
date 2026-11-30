#include "TargetPool.h"

#include "Rng.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>
#include <tuple>
#include <utility>

namespace fr {

namespace {

// Seeded Fisher-Yates over the whole vector.
template <class T>
void Shuffle(std::vector<T>& items, uint64_t& state) {
    for (size_t i = items.size(); i > 1; --i) {
        const size_t j = static_cast<size_t>(SplitMix64(state) % i);
        std::swap(items[i - 1], items[j]);
    }
}

} // namespace

const char* CandidateRejectName(CandidateReject reject) {
    switch (reject) {
        case CandidateReject::None: return "eligible";
        case CandidateReject::NoHandle: return "no entity";
        case CandidateReject::Duplicate: return "duplicate";
        case CandidateReject::InPool: return "already in the pool";
        case CandidateReject::StartDisabled: return "start disabled";
        case CandidateReject::Unreadable: return "flags unreadable";
        case CandidateReject::Crowd: return "crowd character";
        case CandidateReject::NoRepoId: return "no repository id";
        case CandidateReject::Excluded: return "never a target here (main story target or map variant)";
        case CandidateReject::SharedRepoId: return "shared repository id";
        case CandidateReject::RoleActor: return "role actor";
        case CandidateReject::OtherBrick: return "not in a pool actors' brick nor a listed mover";
        case CandidateReject::NotAMover: return "not a guard or a known mover";
        case CandidateReject::Still: return "still NPC (only for excluded and stationary entries)";
    }
    return "unknown";
}

double ClampSwapShare(double share) {
    if (std::isnan(share) || share <= 0.0)
        return 0.0;
    return share >= 1.0 ? 1.0 : share;
}

double DrawSwapShare(int32_t seed, std::string_view scene, std::string_view feature) {
    // 53 bits over 2^53 - 1, so 0 and 1 are both reachable.
    uint64_t state = DialHash(seed, scene, feature, 0);
    return static_cast<double>(SplitMix64(state) >> 11) / static_cast<double>((uint64_t {1} << 53) - 1);
}

size_t TargetSwapCount(size_t poolSize, double share) {
    const double exact = ClampSwapShare(share) * static_cast<double>(poolSize);
    return std::min(poolSize, static_cast<size_t>(std::floor(exact + 0.5)));
}

bool IsStationaryEntry(const PoolEntry& entry, uint64_t missionBrickRid, const std::set<Guid>* movers, bool anyGuard) {
    // Without a table a civilian is unknown; the mission brick's dedicated
    // targets and actors of an unknown brick are never stationary here.
    if (!movers || !entry.replaceable || !entry.startEnabled.value_or(false) || entry.brickRid == 0 ||
        entry.brickRid == missionBrickRid)
        return false;

    if (anyGuard && entry.kind == kGuardActorKind)
        return false;

    return !(entry.repo && !entry.repo->IsEmpty() && movers->contains(*entry.repo));
}

std::vector<uint64_t> TargetSourceBricks(std::span<const PoolEntry> pool, uint64_t missionBrickRid) {
    std::set<uint64_t> bricks;

    for (const PoolEntry& entry : pool) {
        if (entry.startEnabled.value_or(false) && entry.brickRid != 0 && entry.brickRid != missionBrickRid)
            bricks.insert(entry.brickRid);
    }

    return {bricks.begin(), bricks.end()};
}

void ShuffleTargetOrder(int32_t seed, std::string_view scene, TargetOrder& order) {
    uint64_t state = DialHash(seed, scene, kTargetPoolFeature, 0);
    Shuffle(order.excluded, state);
    Shuffle(order.stationary, state);
    Shuffle(order.other, state);
    Shuffle(order.primary, state);
    Shuffle(order.still, state);
}

TargetAssignment AssignTargetSlots(const TargetOrder& order, size_t wanted) {
    std::vector<size_t> slots = order.excluded;
    slots.insert(slots.end(), order.stationary.begin(), order.stationary.end());
    slots.insert(slots.end(), order.other.begin(), order.other.end());
    const size_t urgent = order.excluded.size() + order.stationary.size();

    // The share, or every excluded and stationary slot when there are more of
    // them, while the primary candidates last.
    const size_t count = std::min({std::max(wanted, urgent), slots.size(), order.primary.size()});
    TargetAssignment out;

    for (size_t i = 0; i < count; ++i)
        out.swaps.push_back({slots[i], order.primary[i], i >= wanted, false});

    // The excluded and stationary slots left: still NPCs, while they last.
    size_t next = count;

    for (size_t i = 0; next < urgent && i < order.still.size(); ++i, ++next)
        out.swaps.push_back({slots[next], order.still[i], next >= wanted, true});

    for (; next < order.excluded.size(); ++next)
        out.unfilled.push_back(slots[next]);

    std::sort(out.unfilled.begin(), out.unfilled.end());
    return out;
}

std::vector<PoolMove> TrimMoves(size_t poolSize, std::span<const size_t> drops) {
    const size_t length = poolSize - drops.size();
    const std::set<size_t> dropped(drops.begin(), drops.end());
    std::vector<PoolMove> moves;
    size_t from = length;

    for (const size_t slot : drops) {
        if (slot >= length)
            continue;

        while (dropped.contains(from))
            ++from;

        moves.push_back({from++, slot});
    }

    return moves;
}

TargetPoolPlan PlanTargetSwaps(int32_t seed, std::string_view scene, std::span<const PoolEntry> pool,
                               std::span<const TargetCandidate> candidates, double share, uint64_t missionBrickRid,
                               const std::set<Guid>* movers, bool anyGuard, const std::set<Guid>* excluded, bool trim) {
    const TargetOrderDraw shuffle = [&](TargetOrder& order) { ShuffleTargetOrder(seed, scene, order); };
    return PlanTargetSwapsWithDraw(shuffle, pool, candidates, share, missionBrickRid, movers, anyGuard, excluded, trim);
}

TargetPoolPlan PlanTargetSwapsWithDraw(const TargetOrderDraw& draw, std::span<const PoolEntry> pool,
                                       std::span<const TargetCandidate> candidates, double share,
                                       uint64_t missionBrickRid, const std::set<Guid>* movers, bool anyGuard,
                                       const std::set<Guid>* excluded, bool trim) {
    const auto isExcluded = [&](const std::optional<Guid>& repo) {
        return excluded && repo && !repo->IsEmpty() && excluded->contains(*repo);
    };

    TargetPoolPlan plan;
    plan.moverTable = movers != nullptr;
    plan.sourceBricks = TargetSourceBricks(pool, missionBrickRid);
    plan.verdicts.assign(candidates.size(), CandidateReject::None);

    std::set<uint64_t> poolHandles;
    std::map<Guid, size_t> repoUses; // over the pool and every distinct candidate

    for (const PoolEntry& entry : pool) {
        if (entry.handle != 0)
            poolHandles.insert(entry.handle);
    }

    for (const PoolEntry& entry : pool) {
        if (entry.repo && !entry.repo->IsEmpty())
            ++repoUses[*entry.repo];
    }

    std::set<uint64_t> seen;
    std::set<uint64_t> moverBricks; // plan.moverBricks

    for (size_t i = 0; i < candidates.size(); ++i) {
        const TargetCandidate& c = candidates[i];

        if (c.handle == 0) {
            plan.verdicts[i] = CandidateReject::NoHandle;
            continue;
        }

        if (!seen.insert(c.handle).second) {
            plan.verdicts[i] = CandidateReject::Duplicate;
            continue;
        }

        // Pool members are counted with the pool already.
        if (!poolHandles.contains(c.handle) && c.repo && !c.repo->IsEmpty())
            ++repoUses[*c.repo];
    }

    for (size_t i = 0; i < candidates.size(); ++i) {
        if (plan.verdicts[i] != CandidateReject::None)
            continue;

        const TargetCandidate& c = candidates[i];
        CandidateReject verdict = CandidateReject::None;

        if (poolHandles.contains(c.handle))
            verdict = CandidateReject::InPool;
        else if (!c.startEnabled || !c.crowd)
            verdict = CandidateReject::Unreadable;
        else if (!*c.startEnabled)
            verdict = CandidateReject::StartDisabled;
        else if (*c.crowd)
            verdict = CandidateReject::Crowd;
        else if (!c.repo || c.repo->IsEmpty())
            verdict = CandidateReject::NoRepoId;
        else if (isExcluded(c.repo))
            verdict = CandidateReject::Excluded;
        else if (repoUses[*c.repo] > 1)
            verdict = CandidateReject::SharedRepoId;
        else if (c.role)
            verdict = CandidateReject::RoleActor;
        else if (std::binary_search(plan.sourceBricks.begin(), plan.sourceBricks.end(), c.brickRid)) {
            // A civilian the table does not list stands still: only a fallback.
            if (!(anyGuard && c.kind == kGuardActorKind) && !(movers && movers->contains(*c.repo))) {
                const bool still = movers && c.kind == kCivilianActorKind;
                verdict = still ? CandidateReject::Still : CandidateReject::NotAMover;
            }
        }
        // Another brick: a listed mover only (never the mission brick's dedicated targets or an unknown brick).
        else if (c.brickRid != 0 && c.brickRid != missionBrickRid && movers && movers->contains(*c.repo)) {
            moverBricks.insert(c.brickRid);
            ++plan.addedByTable;
        }
        else
            verdict = CandidateReject::OtherBrick;

        plan.verdicts[i] = verdict;
    }

    plan.moverBricks.assign(moverBricks.begin(), moverBricks.end());
    TargetOrder order;

    for (size_t i = 0; i < candidates.size(); ++i) {
        if (plan.verdicts[i] == CandidateReject::None)
            order.primary.push_back(i);
        else if (plan.verdicts[i] == CandidateReject::Still)
            order.still.push_back(i);
        else
            ++plan.rejected[plan.verdicts[i]];
    }

    // A canonical order first: the seeded draw then does not depend on walk order.
    // (Every primary and still candidate has a repository id.)
    const auto canonical = [&](size_t a, size_t b) {
        return std::tie(candidates[a].brickRid, candidates[a].entityId, *candidates[a].repo) <
               std::tie(candidates[b].brickRid, candidates[b].entityId, *candidates[b].repo);
    };
    std::stable_sort(order.primary.begin(), order.primary.end(), canonical);
    std::stable_sort(order.still.begin(), order.still.end(), canonical);

    for (const size_t c : order.primary)
        plan.eligibleGuards += candidates[c].kind == kGuardActorKind ? 1 : 0;

    // The slots: excluded entries, then stationary ones (not excluded), then the rest.
    std::vector<bool> stationary(pool.size(), false);
    std::vector<size_t> unreplaceableExcluded; // dropped as they are (nothing can be written in their place)

    for (size_t i = 0; i < pool.size(); ++i) {
        const bool never = isExcluded(pool[i].repo);
        plan.excludedInPool += never ? 1 : 0;

        if (!pool[i].replaceable) {
            if (never)
                unreplaceableExcluded.push_back(i);
        }
        else if (never)
            order.excluded.push_back(i);
        else if (IsStationaryEntry(pool[i], missionBrickRid, movers, anyGuard)) {
            stationary[i] = true;
            order.stationary.push_back(i);
        }
        else
            order.other.push_back(i);
    }

    plan.replaceable = order.excluded.size() + order.stationary.size() + order.other.size();
    plan.eligible = order.primary.size();
    plan.stillEligible = order.still.size();
    plan.stationaryInPool = order.stationary.size();
    plan.wanted = TargetSwapCount(plan.replaceable, share);
    plan.capped = plan.eligible < plan.wanted;

    if (draw)
        draw(order);

    TargetAssignment assigned = AssignTargetSlots(order, plan.wanted);
    plan.swaps = std::move(assigned.swaps);

    for (const TargetSwap& swap : plan.swaps) {
        plan.stillSwaps += swap.still ? 1 : 0;
        plan.filled += swap.fill ? 1 : 0;
        plan.excludedReplaced += isExcluded(pool[swap.slot].repo) ? 1 : 0;
        plan.stationaryReplaced += stationary[swap.slot] ? 1 : 0;
    }

    plan.stationaryKept = plan.stationaryInPool - plan.stationaryReplaced;

    // The excluded entries left never stay: the trim drops them, however
    // short the pool gets; kept entries from the tail move into their slots.
    std::vector<size_t> left = std::move(assigned.unfilled);
    left.insert(left.end(), unreplaceableExcluded.begin(), unreplaceableExcluded.end());
    std::sort(left.begin(), left.end());

    if (trim) {
        plan.drops = std::move(left);
        plan.excludedDropped = plan.drops.size();
        plan.moves = TrimMoves(pool.size(), plan.drops);
    }
    else
        plan.excludedKept = left.size();

    plan.length = pool.size() - plan.drops.size();
    std::sort(plan.swaps.begin(), plan.swaps.end(),
              [](const TargetSwap& a, const TargetSwap& b) { return a.slot < b.slot; });
    return plan;
}

} // namespace fr
