#include "TargetPool.h"

#include "Rng.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <set>
#include <tuple>
#include <utility>

namespace fr {

namespace {

// Brick runtime resource id (the MFT patch's tempHash) -> the
// Helper_Evergreen_Spawn_Targets entity its patch edits.
struct KnownHelper {
    uint64_t brickRid;
    uint64_t helperId;
};

constexpr std::array<KnownHelper, 25> kKnownHelpers {{
    {0x008CDE1D57EDF6C9, 0xb903fe02330c7e8a}, // Dubai, chess
    {0x00915F68E5D78A5B, 0x123d26152394a9df}, // Haven, hilo
    {0x00D166E0B6B33168, 0x72e74299a1dc66fe}, // New York, blackjack
    {0x00590B4B89C00E50, 0x8b3aa1ba18464731}, // Isle of Sgail, whist
    {0x00B4DA544A107E74, 0x7b246b50cd81d75c}, // Whittleton Creek, solitaire
    {0x0085023077F99752, 0x38db0abc6eea8297}, // Mumbai, ludo
    {0x009A7356A1593833, 0x2ca408a9694d11d3}, // Santa Fortuna, trompo
    {0x004D4229C4B64540, 0x6c2968716337aea1}, // Miami, pinochle
    {0x00D6C83B2487913C, 0x1cd639bf97c91b8f}, // Hokkaido, shogi
    {0x0055FB7FD3AA2DA1, 0x7bc8436345790d03}, // Colorado, spades
    {0x0085DAB0452AE7E7, 0x061efd4c27bb4894}, // Bangkok, sicbo
    {0x009613F820E477D4, 0x6dd94565adf91563}, // Marrakesh, mancala
    {0x00D15B6A8159D00D, 0x98ca7baed06a1211}, // Sapienza, bingo
    {0x00C257440C6A6F3A, 0x3be7fdda23725722}, // Paris, craps
    {0x00EC6F39AB4C993D, 0x2a4c5ae131266493}, // Ambrose Island, poker
    {0x0050299D79861FA5, 0xb4ead3d8d9214bd5}, // Dartmoor, bridge
    {0x003DD08876288CD8, 0xa58fe041f1863e60}, // Berlin, meyer
    {0x00B52F185158BD26, 0x00c594397ea7af0b}, // Mendoza, sapo
    {0x00EC3CEC3F43C631, 0x0e9653f81c8ea1dd}, // Chongqing, mahjong
    // The full Landslide's mission brick (fr_mission_mild_landslide.brick, the
    // mod's copy of mission_mild_bingo; FullVariant.h): the same helper.
    {0x00F48FAD6DC84140, 0x98ca7baed06a1211},
    // The full Author's (fr_mission_mild_author.brick), likewise.
    {0x009877248AF5209E, 0x98ca7baed06a1211},
    // The full Icon's (fr_mission_mild_icon.brick), likewise.
    {0x0038F3EA6201210D, 0x98ca7baed06a1211},
    // The full Marrakesh night's (fr_mission_mild_marrakesh_night.brick, the
    // mod's copy of mission_mild_mancala): mancala's helper.
    {0x00E30A5A924F6813, 0x6dd94565adf91563},
    // The full Patient Zero's (fr_mission_mild_patientzero.brick, the mod's
    // copy of mission_mild_shogi): shogi's helper.
    {0x00D2065FDB6203F1, 0x1cd639bf97c91b8f},
    // The full Mutiny's (fr_mission_mild_mutiny.brick, the mod's copy of
    // mission_mild_poker): poker's helper.
    {0x008144E4F9F6FCED, 0x2a4c5ae131266493},
}};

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
        case CandidateReject::OtherBrick: return "not in a pool actors' brick, nor a walker or a listed guard";
        case CandidateReject::GuardNotWalker: return "a guard not listed as a walker (any guard off)";
        case CandidateReject::StandingCivilian:
            return "civilian the mover table does not list as a walker (stands still)";
        case CandidateReject::UnknownMovement: return "civilian with no mover table for this map, so not known to walk";
        case CandidateReject::OtherKind: return "neither a guard nor a civilian (kind unknown or other), not a walker";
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

bool IsStationaryEntry(const PoolEntry& entry, uint64_t missionBrickRid, const std::set<Guid>* walkers, bool anyGuard) {
    // Without a table a civilian is unknown; the mission brick's dedicated
    // targets and actors of an unknown brick are never stationary here.
    if (!walkers || !entry.replaceable || !entry.startEnabled.value_or(false) || entry.brickRid == 0 ||
        entry.brickRid == missionBrickRid)
        return false;

    if (anyGuard && entry.kind == kGuardActorKind)
        return false;

    return !(entry.repo && !entry.repo->IsEmpty() && walkers->contains(*entry.repo));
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

    // primary last: split into good walkers, other walkers and standers (stationary guards), each in its own seeded
    // order; the walkers line up good ones first, then merge with the standers by one roll per pick while both last.
    std::vector<size_t> walkers;
    std::vector<size_t> others;
    std::vector<size_t> standers;

    for (const size_t c : order.primary) {
        if (std::binary_search(order.good.begin(), order.good.end(), c))
            walkers.push_back(c);
        else if (std::binary_search(order.walkers.begin(), order.walkers.end(), c))
            others.push_back(c);
        else
            standers.push_back(c);
    }

    Shuffle(walkers, state);
    Shuffle(others, state);
    Shuffle(standers, state);
    walkers.insert(walkers.end(), others.begin(), others.end());
    order.primary.clear();
    size_t nextWalker = 0;
    size_t nextStander = 0;

    while (nextWalker < walkers.size() && nextStander < standers.size()) {
        if (SplitMix64(state) % 100 < kStanderSwapPercent)
            order.primary.push_back(standers[nextStander++]);
        else
            order.primary.push_back(walkers[nextWalker++]);
    }

    // One pool ran out: the other's rest, in its order.
    order.primary.insert(order.primary.end(), walkers.begin() + static_cast<std::ptrdiff_t>(nextWalker), walkers.end());
    order.primary.insert(order.primary.end(), standers.begin() + static_cast<std::ptrdiff_t>(nextStander),
                         standers.end());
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
        out.swaps.push_back({slots[i], order.primary[i], i >= wanted});

    // The excluded slots no eligible actor was left for (the stationary and other ones left keep their actors).
    for (size_t next = count; next < order.excluded.size(); ++next)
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
                               const std::set<Guid>* walkers, bool anyGuard, const std::set<Guid>* excluded, bool trim,
                               const std::set<Guid>* listed, const std::set<Guid>* goodWalkers) {
    const TargetOrderDraw shuffle = [&](TargetOrder& order) { ShuffleTargetOrder(seed, scene, order); };
    return PlanTargetSwapsWithDraw(shuffle, pool, candidates, share, missionBrickRid, walkers, anyGuard, excluded, trim,
                                   listed, goodWalkers);
}

TargetPoolPlan PlanTargetSwapsWithDraw(const TargetOrderDraw& draw, std::span<const PoolEntry> pool,
                                       std::span<const TargetCandidate> candidates, double share,
                                       uint64_t missionBrickRid, const std::set<Guid>* walkers, bool anyGuard,
                                       const std::set<Guid>* excluded, bool trim, const std::set<Guid>* listed,
                                       const std::set<Guid>* goodWalkers) {
    const auto isExcluded = [&](const std::optional<Guid>& repo) {
        return excluded && repo && !repo->IsEmpty() && excluded->contains(*repo);
    };
    const auto isWalker = [&](const Guid& repo) { return walkers && walkers->contains(repo); };
    // Every walker is listed, whatever listed holds.
    const auto isListed = [&](const Guid& repo) { return isWalker(repo) || (listed && listed->contains(repo)); };

    TargetPoolPlan plan;
    plan.moverTable = walkers != nullptr;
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
            // Eligible: a walker, or with anyGuard a guard. A civilian who is not a walker stands still (or, with
            // no table, is not known to walk): never a target.
            if (!(anyGuard && c.kind == kGuardActorKind) && !isWalker(*c.repo)) {
                if (c.kind == kGuardActorKind)
                    verdict = CandidateReject::GuardNotWalker;
                else if (c.kind == kCivilianActorKind)
                    verdict = walkers ? CandidateReject::StandingCivilian : CandidateReject::UnknownMovement;
                else
                    verdict = CandidateReject::OtherKind;
            }
        }
        // Another brick (never the mission brick's dedicated targets or an unknown brick): a walker, or, with
        // anyGuard, a guard the table lists at any tier (a stander).
        else if (c.brickRid != 0 && c.brickRid != missionBrickRid &&
                 (isWalker(*c.repo) || (anyGuard && c.kind == kGuardActorKind && isListed(*c.repo)))) {
            moverBricks.insert(c.brickRid);
            ++plan.addedByTable;
            plan.addedWalkers += isWalker(*c.repo) ? 1 : 0;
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
        else
            ++plan.rejected[plan.verdicts[i]];
    }

    // A canonical order first: the seeded draw then does not depend on walk order.
    // (Every primary candidate has a repository id.)
    const auto canonical = [&](size_t a, size_t b) {
        return std::tie(candidates[a].brickRid, candidates[a].entityId, *candidates[a].repo) <
               std::tie(candidates[b].brickRid, candidates[b].entityId, *candidates[b].repo);
    };
    std::stable_sort(order.primary.begin(), order.primary.end(), canonical);

    for (const size_t c : order.primary) {
        plan.eligibleGuards += candidates[c].kind == kGuardActorKind ? 1 : 0;

        // A walker: in walkers (any eligible one not in it is a stander, a guard through anyGuard: of a pool brick,
        // or listed as a stopper in another brick); a good one also in goodWalkers.
        if (isWalker(*candidates[c].repo)) {
            order.walkers.push_back(c);

            if (goodWalkers && goodWalkers->contains(*candidates[c].repo))
                order.good.push_back(c);
        }
    }

    std::sort(order.walkers.begin(), order.walkers.end());
    std::sort(order.good.begin(), order.good.end());
    plan.eligibleWalkers = order.walkers.size();
    plan.eligibleGood = order.good.size();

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
        else if (IsStationaryEntry(pool[i], missionBrickRid, walkers, anyGuard)) {
            stationary[i] = true;
            order.stationary.push_back(i);
        }
        else
            order.other.push_back(i);
    }

    plan.replaceable = order.excluded.size() + order.stationary.size() + order.other.size();
    plan.eligible = order.primary.size();
    plan.stationaryInPool = order.stationary.size();
    plan.wanted = TargetSwapCount(plan.replaceable, share);
    plan.capped = plan.eligible < plan.wanted;

    if (draw)
        draw(order);

    TargetAssignment assigned = AssignTargetSlots(order, plan.wanted);
    plan.swaps = std::move(assigned.swaps);

    for (const TargetSwap& swap : plan.swaps) {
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

std::optional<uint64_t> KnownTargetPoolHelper(uint64_t brickRid) {
    for (const KnownHelper& known : kKnownHelpers) {
        if (known.brickRid == brickRid)
            return known.helperId;
    }

    return std::nullopt;
}

} // namespace fr
