#pragma once

// Pure part of the target pool shuffle: which
// entries of a mild mission's target pool (the ZVsTargetPicker's m_aActors)
// are replaced by which other scene actors, and which are dropped.
// Deterministic in (seed, scene), independent of engine pointers and walk
// order. No actor is ever in the pool twice (a duplicate RepositoryId breaks
// the target count). Only an eligible actor (a walker or a guard) ever
// joins the pool. An excluded entry (never a target here) never stays: one
// nothing replaces is dropped, however short the pool gets. A stationary entry
// nothing replaces stays as it is: it is never dropped.

#include "Guid.h"
#include "ShareRange.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// Each mission load draws one share of its pool (DrawSwapShare) between these
// (target_pool_swap_min, target_pool_swap_max).
constexpr double kDefaultTargetPoolSwapMin = 0.35;
constexpr double kDefaultTargetPoolSwapMax = 1.0;
// By default any guard of the pool's bricks may join the pool (target_pool_any_guard), mover table or not.
constexpr bool kDefaultTargetPoolAnyGuard = true;
// Each swap's pick (ShuffleTargetOrder): this percent of swaps take the next
// stationary guard (eligible only through target_pool_any_guard: any guard of
// a pool brick, or a guard of another brick the mover table lists as a
// stopper), the rest the next walker (a good walker or other walker of the
// scene's mover table, guard or civilian: fr::TargetPoolWalkers; the good
// walkers first), while both last. Per swap, however many of each there are.
constexpr uint64_t kStanderSwapPercent = 10;
static_assert(kStanderSwapPercent > 0 && kStanderSwapPercent <= 100);

// The Rng feature tag of the shuffle's rolls (its own stream: other
// features' rolls never move when this one changes).
constexpr std::string_view kTargetPoolFeature = "target_pool";
// The per-load share's roll: a tag of its own, so the share never correlates
// with the slot and actor picks (kTargetPoolFeature).
constexpr std::string_view kTargetPoolShareFeature = "target_pool_share";

// An actor's kind: its outfit kit's actor type
// (eAT_Civilian 0, eAT_Guard 1, ...), or kUnknownActorKind when unreadable.
constexpr int32_t kUnknownActorKind = -1;
// EActorType::eAT_Civilian.
constexpr int32_t kCivilianActorKind = 0;
// EActorType::eAT_Guard.
constexpr int32_t kGuardActorKind = 1;

// The picker draws at most five targets. A trim that leaves the pool shorter
// is logged as an error, and the excluded entries are dropped all the same:
// an unreachable target makes the contract impossible to finish, a short
// pool only repeats targets more often.
constexpr size_t kMinTargetPoolLength = 5;

// One element of the pool, in pool order.
struct PoolEntry {
    uint64_t handle = 0;      // identity within this load (the mod passes the entity pointer); 0 = none
    bool replaceable = false; // a readable ZActor element (others stay where they are, unless excluded)
    int32_t kind = kUnknownActorKind;
    std::optional<Guid> repo;         // its repository id, when read
    uint64_t brickRid = 0;            // the brick the walk found it in; 0 when unknown
    std::optional<bool> startEnabled; // m_bStartEnabled, when read
};

// One scene actor that could join the pool. Every field the rules need is
// passed in; unreadable facts are empty and reject the actor.
struct TargetCandidate {
    uint64_t handle = 0;              // identity within this load (entity pointer)
    uint64_t brickRid = 0;            // the brick the walk found it in: sort key
    uint64_t entityId = 0;            // its sub-entity id: sort key
    std::optional<bool> startEnabled; // m_bStartEnabled
    std::optional<bool> crowd;        // m_bCrowdCharacter
    std::optional<Guid> repo;         // RepositoryId
    std::optional<std::string> role;  // a Freelancer role (supplier, mule, ...) when it has one
    int32_t kind = kUnknownActorKind;
};

enum class CandidateReject {
    None,
    NoHandle,         // no entity
    Duplicate,        // the same entity was passed twice (only the first counts)
    InPool,           // already one of the pool's elements
    StartDisabled,    // not always present: m_bStartEnabled false
    Unreadable,       // start enabled or crowd flag not read
    Crowd,            // a crowd character
    NoRepoId,         // no readable, non-empty repository id (target events carry it)
    Excluded,         // never a target here: the main story's targets, this load's map variant's (TargetPoolExclusions)
    SharedRepoId,     // its repository id is also another actor's (pool or candidate)
    RoleActor,        // a supplier, mule, lookout, assassin or suspect
    OtherBrick,       // not in a brick that supplies start-enabled pool actors (TargetSourceBricks), and neither a
                      // walker nor (with anyGuard) a listed guard of another brick (never the mission brick or
                      // brick 0)
    GuardNotWalker,   // a guard of a pool actors' brick that is not a walker, with anyGuard off (with a table: the
                      // table does not list it as a good walker or a walker; without one, no guard is known to walk)
    StandingCivilian, // a civilian of a pool actors' brick who is not a walker (only with a table: the table does
                      // not list it as a good walker or a walker): one who stands in place
    UnknownMovement,  // a civilian of a pool actors' brick in a scene with no mover table: not known to walk
    OtherKind,        // in a pool actors' brick, not a walker, and neither a guard nor a civilian: its kind is
                      // unknown (no outfit kit read, kUnknownActorKind) or another actor type
};

const char* CandidateRejectName(CandidateReject reject);

// How many of poolSize replaceable entries to replace: share x poolSize
// rounded to nearest (halves up), share clamped to [0, 1] (NaN counts as 0).
size_t TargetSwapCount(size_t poolSize, double share);

// The share actually used: clamped to [0, 1], NaN as 0.
double ClampSwapShare(double share);

// A mission load's roll, uniform over [0, 1] (both ends included),
// deterministic in (seed, scene): a restart draws the same share (ShareAt
// puts it in the settings' range). feature picks the roll (by default
// kTargetPoolShareFeature, the pool's one share).
double DrawSwapShare(int32_t seed, std::string_view scene, std::string_view feature = kTargetPoolShareFeature);

struct TargetSwap {
    size_t slot = 0;      // pool index replaced
    size_t candidate = 0; // index into the candidates passed in
    bool fill = false;    // beyond the share: an excluded or stationary slot past the rolled count

    bool operator==(const TargetSwap&) const = default;
};

// A kept entry moved from the tail into a dropped entry's slot (the trim).
struct PoolMove {
    size_t from = 0;
    size_t to = 0;

    bool operator==(const PoolMove&) const = default;
};

// The replaceable slots and the candidates, each list in the order it is
// tried. PlanTargetSwaps builds it canonical (slots ascending, candidates by
// brickRid, entityId and repository id, so neither pointer values nor walk
// order matter), then draws it (ShuffleTargetOrder).
struct TargetOrder {
    std::vector<size_t> excluded;   // slots whose actor is never a target here
    std::vector<size_t> stationary; // slots of stationary NPCs (IsStationaryEntry) that are not excluded
    std::vector<size_t> other;      // every other replaceable slot
    std::vector<size_t> primary;    // eligible candidates (CandidateReject::None): walkers and stationary guards
    // Of primary, the walkers (candidates in PlanTargetSwaps' walkers: the
    // good walkers and the other walkers), sorted ascending; the rest are stationary
    // guards (through anyGuard: of a pool brick, or listed as a stopper in
    // another brick). The draw reads it to split primary, never reorders it.
    // Empty without a mover table: no walker is known.
    std::vector<size_t> walkers;
    // Of walkers, the good walkers (in PlanTargetSwaps' goodWalkers), sorted
    // ascending: the draw takes them before the other walkers.
    std::vector<size_t> good;

    bool operator==(const TargetOrder&) const = default;
};

// A load's draw, deterministic in (seed, scene), one seeded stream through
// excluded, stationary, other, primary in turn. The three slot lists are
// shuffled uniformly (Fisher-Yates). primary is split into its good walkers,
// its other walkers and its stationary guards, each shuffled the same way;
// the walkers line up good ones first, then the others. They are merged pick
// by pick: a roll below kStanderSwapPercent (of 100) takes the next
// stationary guard, any other the next walker; once either runs out, the
// other's rest follow. With no walkers (no mover table) primary is a uniform
// shuffle, like the slot lists.
void ShuffleTargetOrder(int32_t seed, std::string_view scene, TargetOrder& order);

struct TargetAssignment {
    std::vector<TargetSwap> swaps; // in the order made
    std::vector<size_t> unfilled;  // the excluded slots nothing replaced, ascending
};

// Who takes which slot, given the order (no draw here). The slots are tried
// excluded first, stationary next, then the others; the first
// max(wanted, excluded + stationary) of them each take the next primary
// candidate while those last (any slot any actor, guard or civilian, none
// twice). The excluded slots left after that are unfilled; the stationary and
// other slots left keep their actors. fill marks a swap at or past position
// wanted.
TargetAssignment AssignTargetSlots(const TargetOrder& order, size_t wanted);

// The trim's moves: drops (ascending, distinct, each below poolSize) leave
// the pool, and each dropped slot before the new end (poolSize - drops) takes
// the next kept entry from the tail, in order.
std::vector<PoolMove> TrimMoves(size_t poolSize, std::span<const size_t> drops);

// The bricks any candidate may come from: those holding a start-enabled pool
// actor (the scene's own NPC bricks), never the mission brick (its dedicated
// targets, start disabled or dropped from the pool by a variant's recipe) and
// never brick 0 (unknown). Sorted ascending. Other bricks give walkers and,
// with anyGuard, listed guards only (PlanTargetSwaps).
std::vector<uint64_t> TargetSourceBricks(std::span<const PoolEntry> pool, uint64_t missionBrickRid);

struct TargetPoolPlan {
    std::vector<TargetSwap> swaps;      // by slot, ascending
    std::vector<uint64_t> sourceBricks; // TargetSourceBricks
    bool moverTable = false;            // the scene has a mover table
    size_t wanted = 0;                  // TargetSwapCount(replaceable, share)
    size_t replaceable = 0;             // pool entries that may be replaced
    size_t eligible = 0;                // candidates passing every rule (TargetOrder::primary)
    size_t eligibleGuards = 0;          // of those, guards (kGuardActorKind)
    size_t eligibleWalkers = 0;         // of those, walkers (TargetOrder::walkers); with a table, the rest stand still
    size_t eligibleGood = 0;            // of the walkers, good walkers (TargetOrder::good)
    bool capped = false;                // fewer eligible actors than wanted
    size_t filled = 0;                  // swaps beyond wanted (excluded or stationary slots past the share)
    // The other bricks an eligible candidate came from (not sourceBricks,
    // never the mission brick or brick 0: walkers and listed guards), sorted
    // ascending, how many eligible candidates they gave (of eligible) and how
    // many of those are walkers (the rest are listed guards who stand): what
    // the mover table adds to the reach. No candidate at all when both brick
    // lists are empty.
    std::vector<uint64_t> moverBricks;
    size_t addedByTable = 0;
    size_t addedWalkers = 0;
    // Excluded actors (the excluded set passed in) already in the pool:
    // inPool = replaced + dropped + kept.
    size_t excludedInPool = 0;   // pool entries whose repository id is excluded
    size_t excludedReplaced = 0; // of those, swapped
    size_t excludedDropped = 0;  // of those, dropped by the trim (nothing replaced them, or not replaceable)
    size_t excludedKept = 0;     // of those, left in: only without the trim
    // Stationary entries (TargetOrder::stationary): inPool = replaced + kept, never dropped.
    size_t stationaryInPool = 0;
    size_t stationaryReplaced = 0;              // swapped (by an eligible actor)
    size_t stationaryKept = 0;                  // left as they are (no eligible actor left for them)
    std::vector<size_t> drops;                  // slots the trim dropped (excluded entries only), ascending
    std::vector<PoolMove> moves;                // by the trim (TrimMoves), applied after the swaps
    size_t length = 0;                          // the pool's length after the plan (its size without drops)
    std::vector<CandidateReject> verdicts;      // per candidate passed in
    std::map<CandidateReject, size_t> rejected; // counts, rejected candidates only (not None)
};

// Sorts the candidates and slots into a TargetOrder and plans the swaps and
// the trim. In TargetSourceBricks, a guard (kGuardActorKind) is eligible when
// anyGuard is set, and any actor (guard or civilian) when its repository id
// is in walkers (the scene's good walkers and other walkers of its mover table,
// fr::TargetPoolWalkers in randomizer/core/MoverTable.h; a MoverTier::Stopper row is
// not one); walkers null (no table) leaves guards only (none without
// anyGuard). An actor there that passes every other rule but is not
// eligible is rejected by what it is: a guard (anyGuard off) as
// GuardNotWalker, a civilian as StandingCivilian with a table and
// UnknownMovement without one, any other kind as OtherKind.
// In any other brick (never the mission brick, never brick 0) an actor in
// walkers is eligible as a walker, guard or civilian, and, with anyGuard, a
// guard in listed (every actor the table lists, at any tier; null: walkers
// only) as a stander (moverBricks, addedByTable, addedWalkers); without
// anyGuard only walkers join, from any brick:
// the table vouches for those recorded moving in this scene or preferred
// there by hand (TargetDecisions.inc), not for the rest of their brick (a
// story or other mission's brick a variant loads), so
// an unlisted guard there stays out even with anyGuard, and so does a
// civilian listed as a stopper (one who stands once it has walked). Every
// other rule applies alike. Walkers are always listed, whatever listed holds.
//
// goodWalkers (null or empty: every walker alike): the walkers the draw takes
// first (the good walkers); the other walkers follow them.
//
// excluded (repository ids; null or empty: no effect): a candidate listed
// there is rejected (Excluded); a pool entry listed there is an excluded slot
// (swapped first, whatever the share). The stationary slots are the pool's
// IsStationaryEntry entries that are not excluded.
//
// The canonical order is then drawn (ShuffleTargetOrder, or draw when given;
// an empty draw keeps it canonical) and assigned (AssignTargetSlots, wanted =
// TargetSwapCount(replaceable, share)). With trim, every excluded entry left
// (unfilled, or not replaceable) is dropped (TrimMoves), however short the
// pool gets; without it they stay (excludedKept). Nothing else is dropped.
TargetPoolPlan PlanTargetSwaps(int32_t seed, std::string_view scene, std::span<const PoolEntry> pool,
                               std::span<const TargetCandidate> candidates, double share, uint64_t missionBrickRid,
                               const std::set<Guid>* walkers, bool anyGuard = false,
                               const std::set<Guid>* excluded = nullptr, bool trim = true,
                               const std::set<Guid>* listed = nullptr, const std::set<Guid>* goodWalkers = nullptr);

// The draw of a plan: reorders the canonical TargetOrder in place.
using TargetOrderDraw = std::function<void(TargetOrder&)>;

// PlanTargetSwaps with its draw given (PlanTargetSwaps passes
// ShuffleTargetOrder with its seed and scene).
TargetPoolPlan PlanTargetSwapsWithDraw(const TargetOrderDraw& draw, std::span<const PoolEntry> pool,
                                       std::span<const TargetCandidate> candidates, double share,
                                       uint64_t missionBrickRid, const std::set<Guid>* walkers, bool anyGuard = false,
                                       const std::set<Guid>* excluded = nullptr, bool trim = true,
                                       const std::set<Guid>* listed = nullptr,
                                       const std::set<Guid>* goodWalkers = nullptr);

// Whether a pool entry is stationary: a start-enabled scene NPC (not the
// mission brick's dedicated targets, not an unknown brick) that is neither a
// guard (with anyGuard) nor in walkers (the scene's walkers). Never without a
// mover table: without one a civilian is unknown, not stationary.
bool IsStationaryEntry(const PoolEntry& entry, uint64_t missionBrickRid, const std::set<Guid>* walkers, bool anyGuard);

// The pool after the plan: each swap puts candidateAt(swap.candidate) in its
// slot, then the trim's moves are applied and the pool cut to plan.length.
// pool must be the pool the plan was made for.
template <class T, class CandidateAt>
std::vector<T> ApplyTargetSwaps(std::vector<T> pool, const TargetPoolPlan& plan, CandidateAt candidateAt) {
    for (const TargetSwap& swap : plan.swaps)
        pool[swap.slot] = candidateAt(swap.candidate);

    for (const PoolMove& move : plan.moves)
        pool[move.to] = pool[move.from];

    pool.resize(plan.length);
    return pool;
}

// The Helper_Evergreen_Spawn_Targets sub-entity id in a mild mission brick
// (by the brick's runtime resource id), from the entity each
// Minnow.MoreFreelancerTargets v1.1.0 patch edits; empty for other bricks.
// It knows 25: the 19 mild missions, the full Landslide's, the full Author's
// and the full Icon's copies of bingo's, the full Marrakesh night's copy of
// mancala's, the full Patient Zero's copy of shogi's, and the full Mutiny's
// copy of poker's.
std::optional<uint64_t> KnownTargetPoolHelper(uint64_t brickRid);

} // namespace fr
