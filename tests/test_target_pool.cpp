#include "doctest.h"

#include "support/FullVariantTestUtil.h"

#include "FullVariant.h"
#include "MoverTable.h"
#include "Scene.h"
#include "SceneAlias.h"
#include "TargetPool.h"
#include "Variants.h"

#include <algorithm>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr const char* kScene = "assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity";
constexpr int32_t kCivilian = 0;
constexpr int32_t kGuard = 1;
constexpr uint64_t kSceneBrick = 0x77;
constexpr uint64_t kMissionBrick = 0x99;

// No draw: the canonical order (slots ascending; candidates by brick, entity
// id and repository id, which Candidate makes ascending handles).
const fr::TargetOrderDraw kNoDraw;

fr::Guid Repo(uint64_t low) {
    return fr::Guid::FromHalves(0xAAAA'BBBB'CCCC'DDDDull, low);
}

std::string Upper(std::string_view text) {
    std::string out(text);

    for (char& ch : out)
        ch = static_cast<char>(ch >= 'a' && ch <= 'z' ? ch - 'a' + 'A' : ch);

    return out;
}

// Pool handles 1..n; every fourth a guard, the rest civilians.
std::vector<fr::PoolEntry> Pool(size_t n) {
    std::vector<fr::PoolEntry> pool;

    for (size_t i = 0; i < n; ++i)
        pool.push_back({1 + i, true, i % 4 == 0 ? kGuard : kCivilian, Repo(1 + i), kSceneBrick, true});

    return pool;
}

fr::TargetCandidate Candidate(uint64_t handle, int32_t kind = kCivilian) {
    fr::TargetCandidate c;
    c.handle = handle;
    c.brickRid = kSceneBrick;
    c.entityId = handle * 3;
    c.startEnabled = true;
    c.crowd = false;
    c.repo = Repo(handle);
    c.kind = kind;
    return c;
}

// Every candidate's repository id, as a scene's mover table.
std::set<fr::Guid> WalkersOf(std::span<const fr::TargetCandidate> candidates) {
    std::set<fr::Guid> walkers;

    for (const auto& c : candidates) {
        if (c.repo)
            walkers.insert(*c.repo);
    }

    return walkers;
}

// Every pool entry's repository id, as walkers: no pool entry is stationary.
std::set<fr::Guid> PoolRepos(std::span<const fr::PoolEntry> pool) {
    std::set<fr::Guid> repos;

    for (const auto& entry : pool) {
        if (entry.repo)
            repos.insert(*entry.repo);
    }

    return repos;
}

// Every candidate and pool entry a walker (the walker and stationary
// rules have their own tests).
std::set<fr::Guid> AllListed(std::span<const fr::PoolEntry> pool, std::span<const fr::TargetCandidate> candidates) {
    auto walkers = WalkersOf(candidates);
    const auto repos = PoolRepos(pool);
    walkers.insert(repos.begin(), repos.end());
    return walkers;
}

// PlanTargetSwaps with every candidate and pool entry a walker.
fr::TargetPoolPlan Plan(int32_t seed, std::string_view scene, std::span<const fr::PoolEntry> pool,
                        std::span<const fr::TargetCandidate> candidates, double share, uint64_t missionBrick) {
    const auto walkers = AllListed(pool, candidates);
    return fr::PlanTargetSwaps(seed, scene, pool, candidates, share, missionBrick, &walkers);
}

// The same without a draw: the i-th slot in order takes the i-th candidate.
fr::TargetPoolPlan PlanCanonical(std::span<const fr::PoolEntry> pool, std::span<const fr::TargetCandidate> candidates,
                                 double share) {
    const auto walkers = AllListed(pool, candidates);
    return fr::PlanTargetSwapsWithDraw(kNoDraw, pool, candidates, share, kMissionBrick, &walkers);
}

// fr::ApplyTargetSwaps on the handles.
std::vector<uint64_t> Applied(std::span<const fr::PoolEntry> pool, std::span<const fr::TargetCandidate> candidates,
                              const fr::TargetPoolPlan& plan) {
    std::vector<uint64_t> handles;

    for (const fr::PoolEntry& entry : pool)
        handles.push_back(entry.handle);

    return fr::ApplyTargetSwaps(std::move(handles), plan, [&](size_t i) { return candidates[i].handle; });
}

// Handles 1001..1000+n; every third a guard.
std::vector<fr::TargetCandidate> Candidates(size_t n) {
    std::vector<fr::TargetCandidate> out;

    for (size_t i = 0; i < n; ++i)
        out.push_back(Candidate(1001 + i, i % 3 == 0 ? kGuard : kCivilian));

    return out;
}

fr::TargetOrder Order(std::vector<size_t> excluded, std::vector<size_t> stationary, std::vector<size_t> other,
                      std::vector<size_t> primary) {
    fr::TargetOrder order;
    order.excluded = std::move(excluded);
    order.stationary = std::move(stationary);
    order.other = std::move(other);
    order.primary = std::move(primary);
    return order;
}

} // namespace

TEST_CASE("TargetSwapCount rounds the share of the pool and clamps it") {
    CHECK(fr::TargetSwapCount(40, 0.25) == 10);
    CHECK(fr::TargetSwapCount(86, 0.25) == 22); // 21.5 rounds up
    CHECK(fr::TargetSwapCount(3, 0.25) == 1);   // 0.75
    CHECK(fr::TargetSwapCount(1, 0.25) == 0);
    CHECK(fr::TargetSwapCount(40, 0.0) == 0);
    CHECK(fr::TargetSwapCount(40, -1.0) == 0);
    CHECK(fr::TargetSwapCount(40, 2.0) == 40);
    CHECK(fr::TargetSwapCount(40, std::numeric_limits<double>::quiet_NaN()) == 0);
    CHECK(fr::TargetSwapCount(0, 0.5) == 0);
    CHECK(fr::ClampSwapShare(0.4) == doctest::Approx(0.4));
}

TEST_CASE("AssignTargetSlots: excluded slots first, stationary next, then the rest up to the share") {
    const auto order = Order({7, 2}, {5}, {0, 1, 3, 4}, {100, 101, 102, 103, 104, 105});

    // Three wanted: exactly the excluded and stationary slots.
    const auto three = fr::AssignTargetSlots(order, 3);
    const std::vector<fr::TargetSwap> first {{7, 100, false}, {2, 101, false}, {5, 102, false}};
    CHECK(three.swaps == first);
    CHECK(three.unfilled.empty());

    // Five wanted: then the first two other slots, in order.
    const auto five = fr::AssignTargetSlots(order, 5);
    auto more = first;
    more.push_back({0, 103, false});
    more.push_back({1, 104, false});
    CHECK(five.swaps == more);
    CHECK(five.unfilled.empty());
}

TEST_CASE("AssignTargetSlots: excluded and stationary slots are all swapped beyond the share") {
    const auto order = Order({7, 2}, {5}, {0, 1, 3, 4}, {100, 101, 102, 103});
    const auto none = fr::AssignTargetSlots(order, 0);
    const std::vector<fr::TargetSwap> beyond {{7, 100, true}, {2, 101, true}, {5, 102, true}};
    CHECK(none.swaps == beyond);

    // One wanted: the first is within the share, the other two beyond it.
    const auto one = fr::AssignTargetSlots(order, 1);
    const std::vector<fr::TargetSwap> mixed {{7, 100, false}, {2, 101, true}, {5, 102, true}};
    CHECK(one.swaps == mixed);
}

TEST_CASE("AssignTargetSlots: a stationary slot no eligible actor is left for keeps its actor") {
    // Two eligible actors for six wanted: they take the excluded slot and the first stationary one; the second
    // stationary slot and the other slots keep their actors.
    const auto order = Order({7}, {5, 6}, {0, 1, 3}, {100, 101});
    const auto plan = fr::AssignTargetSlots(order, 6);
    const std::vector<fr::TargetSwap> expected {{7, 100, false}, {5, 101, false}};
    CHECK(plan.swaps == expected);
    CHECK(plan.unfilled.empty());

    // No eligible actor at all: every stationary slot keeps its actor, none is unfilled.
    const auto none = fr::AssignTargetSlots(Order({}, {2, 3}, {0}, {}), 3);
    CHECK(none.swaps.empty());
    CHECK(none.unfilled.empty());
}

TEST_CASE("AssignTargetSlots: the excluded slots no eligible actor is left for are unfilled") {
    // One eligible actor: the first excluded slot takes it; the other two are unfilled (ascending), and the
    // stationary slot is left as it is.
    const auto order = Order({4, 1, 9}, {3}, {0}, {100});
    const auto plan = fr::AssignTargetSlots(order, 1);
    const std::vector<fr::TargetSwap> expected {{4, 100, false}};
    CHECK(plan.swaps == expected);
    CHECK(plan.unfilled == std::vector<size_t> {1, 9});

    // Nothing at all: every excluded slot is unfilled.
    const auto none = fr::AssignTargetSlots(Order({4, 1, 9}, {3}, {0}, {}), 1);
    CHECK(none.swaps.empty());
    CHECK(none.unfilled == std::vector<size_t> {1, 4, 9});

    // An empty order: nothing.
    const auto empty = fr::AssignTargetSlots(fr::TargetOrder {}, 5);
    CHECK(empty.swaps.empty());
    CHECK(empty.unfilled.empty());
}

TEST_CASE("TrimMoves: each dropped slot before the new end takes the next kept entry from the tail") {
    // 10 entries, 3 dropped: the new end is 7; slot 1 takes 7, slot 4 takes 9 (8 is dropped), slot 8 is past it.
    const std::vector<size_t> drops {1, 4, 8};
    const std::vector<fr::PoolMove> moves {{7, 1}, {9, 4}};
    CHECK(fr::TrimMoves(10, drops) == moves);

    // The first three of five: slots 0 and 1 take 3 and 4.
    const std::vector<size_t> front {0, 1, 2};
    const std::vector<fr::PoolMove> fromTail {{3, 0}, {4, 1}};
    CHECK(fr::TrimMoves(5, front) == fromTail);

    // Only the tail, or nothing: no move.
    const std::vector<size_t> tail {7, 8, 9};
    CHECK(fr::TrimMoves(10, tail).empty());
    CHECK(fr::TrimMoves(10, {}).empty());
}

TEST_CASE("ShuffleTargetOrder: one seeded stream through the four lists, the same for a seed and scene") {
    const auto canonical = Order({0, 1, 2}, {3, 4}, {5, 6, 7, 8}, {10, 11, 12, 13, 14});

    // No walkers (no mover table): primary is a plain shuffle, like the slot lists.
    auto a = canonical;
    fr::ShuffleTargetOrder(1234, kScene, a);
    CHECK(a == Order({1, 2, 0}, {3, 4}, {8, 7, 6, 5}, {11, 14, 12, 10, 13}));

    // The scene's case does not matter.
    auto upper = canonical;
    fr::ShuffleTargetOrder(1234, Upper(kScene), upper);
    CHECK(upper == a);

    auto b = canonical;
    fr::ShuffleTargetOrder(1235, kScene, b);
    CHECK(b == Order({2, 1, 0}, {4, 3}, {8, 6, 7, 5}, {13, 10, 14, 11, 12}));
}

TEST_CASE("ShuffleTargetOrder: walkers change only the primary draw, which is fixed for a seed and scene") {
    auto canonical = Order({0, 1, 2}, {3, 4}, {5, 6, 7, 8}, {10, 11, 12, 13, 14});
    canonical.walkers = {10, 12};

    auto a = canonical;
    fr::ShuffleTargetOrder(1234, kScene, a);
    auto expected = Order({1, 2, 0}, {3, 4}, {8, 7, 6, 5}, {10, 12, 11, 13, 14});
    expected.walkers = {10, 12};
    CHECK(a == expected);

    auto b = canonical;
    fr::ShuffleTargetOrder(1235, kScene, b);
    expected = Order({2, 1, 0}, {4, 3}, {8, 6, 7, 5}, {12, 10, 13, 14, 11});
    expected.walkers = {10, 12};
    CHECK(b == expected);
}

TEST_CASE("PlanTargetSwaps replaces the share, keeps the size and repeats no actor") {
    const auto pool = Pool(40);
    const auto candidates = Candidates(60);
    const auto plan = PlanCanonical(pool, candidates, 0.25);

    CHECK(plan.wanted == 10);
    CHECK(plan.replaceable == 40);
    CHECK(plan.eligible == 60);
    CHECK_FALSE(plan.capped);

    // The first ten slots take the first ten candidates.
    std::vector<fr::TargetSwap> expected;

    for (size_t i = 0; i < 10; ++i)
        expected.push_back({i, i, false});

    CHECK(plan.swaps == expected);

    const auto after = Applied(pool, candidates, plan);
    REQUIRE(after.size() == pool.size());
    CHECK(std::set<uint64_t>(after.begin(), after.end()).size() == after.size());

    for (size_t i = 0; i < after.size(); ++i)
        CHECK(after[i] == (i < 10 ? candidates[i].handle : pool[i].handle));
}

TEST_CASE("PlanTargetSwaps is deterministic and independent of candidate order") {
    const auto pool = Pool(40);
    auto candidates = Candidates(60);
    const auto a = Applied(pool, candidates, Plan(7, kScene, pool, candidates, 0.25, kMissionBrick));
    const auto b = Applied(pool, candidates, Plan(7, kScene, pool, candidates, 0.25, kMissionBrick));
    CHECK(a == b);

    // Another walk order (and other pointer values) gives the same actors in the same slots.
    std::vector<fr::TargetCandidate> reversed(candidates.rbegin(), candidates.rend());
    const auto c = Applied(pool, reversed, Plan(7, kScene, pool, reversed, 0.25, kMissionBrick));
    CHECK(a == c);

    // Scene case does not matter.
    const auto d = Applied(pool, candidates, Plan(7, Upper(kScene), pool, candidates, 0.25, kMissionBrick));
    CHECK(a == d);

    // Another seed or scene gives another pool.
    const auto e = Applied(pool, candidates, Plan(8, kScene, pool, candidates, 0.25, kMissionBrick));
    const auto f = Applied(pool, candidates,
                           Plan(7, "assembly:/_pro/scenes/missions/colombia/scene_hippo_mild_trompo.entity", pool,
                                candidates, 0.25, kMissionBrick));
    CHECK(a != e);
    CHECK(a != f);
}

TEST_CASE("PlanTargetSwaps filters candidates by the rules") {
    const auto pool = Pool(8);
    std::vector<fr::TargetCandidate> candidates;

    candidates.push_back(Candidate(2001)); // eligible

    auto noHandle = Candidate(0);
    candidates.push_back(noHandle);

    candidates.push_back(Candidate(2001)); // duplicate of the first

    auto inPool = Candidate(3);
    inPool.repo = Repo(3);
    candidates.push_back(inPool);

    auto disabled = Candidate(2002);
    disabled.startEnabled = false;
    candidates.push_back(disabled);

    auto unreadable = Candidate(2003);
    unreadable.startEnabled.reset();
    candidates.push_back(unreadable);

    auto crowd = Candidate(2004);
    crowd.crowd = true;
    candidates.push_back(crowd);

    auto noRepo = Candidate(2005);
    noRepo.repo.reset();
    candidates.push_back(noRepo);

    auto emptyRepo = Candidate(2006);
    emptyRepo.repo = fr::Guid {};
    candidates.push_back(emptyRepo);

    auto sharesWithPool = Candidate(2007);
    sharesWithPool.repo = Repo(5); // pool entry 5's id
    candidates.push_back(sharesWithPool);

    auto sharedA = Candidate(2008);
    sharedA.repo = Repo(9999);
    auto sharedB = Candidate(2009);
    sharedB.repo = Repo(9999);
    candidates.push_back(sharedA);
    candidates.push_back(sharedB);

    auto supplier = Candidate(2010);
    supplier.role = "supplier";
    candidates.push_back(supplier);

    candidates.push_back(Candidate(2011)); // eligible

    const auto plan = Plan(1, kScene, pool, candidates, 1.0, kMissionBrick);
    using R = fr::CandidateReject;
    const std::vector<R> expected {R::None,         R::NoHandle,     R::Duplicate, R::InPool,   R::StartDisabled,
                                   R::Unreadable,   R::Crowd,        R::NoRepoId,  R::NoRepoId, R::SharedRepoId,
                                   R::SharedRepoId, R::SharedRepoId, R::RoleActor, R::None};
    CHECK(plan.verdicts == expected);
    CHECK(plan.eligible == 2);
    CHECK(plan.rejected.at(R::SharedRepoId) == 3);
    CHECK(plan.rejected.at(R::NoRepoId) == 2);

    // Share 1.0 wants all 8 but only the two eligible actors are used.
    CHECK(plan.wanted == 8);
    REQUIRE(plan.swaps.size() == 2);
    std::set<size_t> used;

    for (const auto& swap : plan.swaps)
        used.insert(swap.candidate);

    CHECK(used == std::set<size_t> {0, 13});
}

TEST_CASE("PlanTargetSwaps leaves unreadable pool entries alone") {
    auto pool = Pool(8);

    for (size_t i = 0; i < pool.size(); ++i)
        pool[i].replaceable = i % 2 == 0;

    const auto candidates = Candidates(20);
    const auto plan = Plan(5, kScene, pool, candidates, 1.0, kMissionBrick);
    CHECK(plan.replaceable == 4);
    REQUIRE(plan.swaps.size() == 4);

    for (const auto& swap : plan.swaps)
        CHECK(swap.slot % 2 == 0);
}

TEST_CASE("PlanTargetSwaps: a guard can take a civilian slot and a civilian a guard slot") {
    // 4 guards (slots 0-3) and 4 civilians (slots 4-7) in the pool; guard and civilian candidates alternate.
    std::vector<fr::PoolEntry> pool;

    for (uint64_t i = 0; i < 8; ++i)
        pool.push_back({1 + i, true, i < 4 ? kGuard : kCivilian, Repo(1 + i), kSceneBrick, true});

    std::vector<fr::TargetCandidate> candidates;

    for (uint64_t i = 0; i < 8; ++i)
        candidates.push_back(Candidate(100 + i, i % 2 == 0 ? kGuard : kCivilian));

    // All wanted: slot i takes candidate i, whatever either kind.
    const auto plan = PlanCanonical(pool, candidates, 1.0);
    std::vector<fr::TargetSwap> expected;

    for (size_t i = 0; i < 8; ++i)
        expected.push_back({i, i, false});

    REQUIRE(plan.swaps == expected);
    // A civilian in a guard's place, and a guard in a civilian's place.
    CHECK(pool[plan.swaps[1].slot].kind == kGuard);
    CHECK(candidates[plan.swaps[1].candidate].kind == kCivilian);
    CHECK(pool[plan.swaps[4].slot].kind == kCivilian);
    CHECK(candidates[plan.swaps[4].candidate].kind == kGuard);

    // Only civilian candidates and half the pool wanted: the four guard slots, first in order, take them.
    std::vector<fr::TargetCandidate> civilians;

    for (uint64_t i = 0; i < 4; ++i)
        civilians.push_back(Candidate(200 + i, kCivilian));

    const auto half = PlanCanonical(pool, civilians, 0.5);
    std::vector<fr::TargetSwap> onGuards;

    for (size_t i = 0; i < 4; ++i)
        onGuards.push_back({i, i, false});

    CHECK(half.swaps == onGuards);
}

TEST_CASE("PlanTargetSwaps swaps nothing without candidates, share or pool, and no more than the eligible actors") {
    const auto pool = Pool(40);
    CHECK(Plan(1, kScene, pool, {}, 0.25, kMissionBrick).swaps.empty());
    CHECK(Plan(1, kScene, pool, Candidates(10), 0.0, kMissionBrick).swaps.empty());
    CHECK(Plan(1, kScene, {}, Candidates(10), 0.25, kMissionBrick).swaps.empty());

    // Fewer eligible actors than wanted: all of them, no more.
    const auto plan = Plan(1, kScene, pool, Candidates(3), 0.25, kMissionBrick);
    CHECK(plan.wanted == 10);
    CHECK(plan.capped);
    CHECK(plan.swaps.size() == 3);
}

TEST_CASE("DrawSwapShare: the roll's top 53 bits over 2^53 - 1, the same for a seed and scene") {
    CHECK(fr::DrawSwapShare(1234, kScene) == 7354479451562215.0 / 9007199254740991.0);
    CHECK(fr::DrawSwapShare(77, kScene) == 2752697853088337.0 / 9007199254740991.0);
    CHECK(fr::DrawSwapShare(1234, kScene) == fr::DrawSwapShare(1234, kScene, fr::kTargetPoolShareFeature));
    CHECK(fr::DrawSwapShare(1234, Upper(kScene)) == fr::DrawSwapShare(1234, kScene));

    // The scene is part of the roll.
    CHECK(fr::DrawSwapShare(1234, kScene) !=
          fr::DrawSwapShare(1234, "assembly:/_pro/scenes/missions/skunk/scene_other_mild.entity"));
}

TEST_CASE("PlanTargetSwaps: wanted is the share of the replaceable entries") {
    auto pool = Pool(40);

    for (size_t i = 0; i < pool.size(); ++i)
        pool[i].replaceable = i % 2 == 0;

    const auto plan = Plan(9, kScene, pool, Candidates(60), 0.5, kMissionBrick);
    CHECK(plan.replaceable == 20);
    CHECK(plan.wanted == 10);
    CHECK_FALSE(plan.capped);
    CHECK(plan.swaps.size() == 10);
}

TEST_CASE("PlanTargetSwaps: eligible walkers cap the swaps, no actor twice") {
    // Mendoza: 100 entries, 32 eligible walkers.
    const auto pool = Pool(100);
    const auto candidates = Candidates(32);

    SUBCASE("all wanted") {
        const auto plan = Plan(3, kScene, pool, candidates, 1.0, kMissionBrick);
        CHECK(plan.wanted == 100);
        CHECK(plan.eligible == 32);
        CHECK(plan.capped);
        REQUIRE(plan.swaps.size() == 32);

        const auto after = Applied(pool, candidates, plan);
        CHECK(after.size() == 100);
        CHECK(std::set<uint64_t>(after.begin(), after.end()).size() == 100);

        std::set<size_t> used;

        for (const auto& swap : plan.swaps)
            used.insert(swap.candidate);

        CHECK(used.size() == 32);
    }

    SUBCASE("fewer wanted than eligible") {
        const auto plan = Plan(3, kScene, pool, candidates, 0.2, kMissionBrick);
        CHECK(plan.wanted == 20);
        CHECK_FALSE(plan.capped);
        CHECK(plan.swaps.size() == 20);
    }

    SUBCASE("exactly as many wanted as eligible") {
        const auto plan = Plan(3, kScene, pool, candidates, 0.32, kMissionBrick);
        CHECK(plan.wanted == 32);
        CHECK_FALSE(plan.capped);
        CHECK(plan.swaps.size() == 32);
    }

    SUBCASE("share 0 swaps nothing") {
        const auto plan = Plan(3, kScene, pool, candidates, 0.0, kMissionBrick);
        CHECK(plan.wanted == 0);
        CHECK_FALSE(plan.capped);
        CHECK(plan.swaps.empty());

        const auto after = Applied(pool, candidates, plan);

        for (size_t i = 0; i < after.size(); ++i)
            CHECK(after[i] == pool[i].handle);
    }

    SUBCASE("a drawn share") {
        const double share = fr::DrawSwapShare(77, kScene);
        const auto plan = Plan(77, kScene, pool, candidates, share, kMissionBrick);
        CHECK(plan.wanted == fr::TargetSwapCount(100, share));
        CHECK(plan.swaps.size() == std::min<size_t>(plan.wanted, 32));
        CHECK(plan.capped == (plan.wanted > 32));
    }
}

TEST_CASE("TargetSourceBricks: bricks of start-enabled pool actors, never the mission brick") {
    std::vector<fr::PoolEntry> pool {
        {1, true, kCivilian, Repo(1), kSceneBrick, true},
        {2, true, kCivilian, Repo(2), kMissionBrick, false},
        {3, true, kCivilian, Repo(3), kMissionBrick, true}, // mission brick: never a source
        {4, true, kCivilian, Repo(4), 0x55, false},         // start disabled: not a source
        {5, true, kCivilian, Repo(5), 0x44, std::nullopt},  // unread: not a source
        {6, true, kCivilian, Repo(6), 0, true},             // unknown brick: not a source
        {7, true, kCivilian, Repo(7), 0x33, true},
    };
    CHECK(fr::TargetSourceBricks(pool, kMissionBrick) == std::vector<uint64_t> {0x33, kSceneBrick});
}

TEST_CASE("PlanTargetSwaps: walkers from any brick but the mission brick, others from the pool's bricks") {
    const auto pool = Pool(8);
    auto candidates = Candidates(6);        // every one a walker (Plan)
    candidates[1].brickRid = kMissionBrick; // a mission-brick actor (a dedicated target)
    candidates[2].brickRid = 0x1234;        // a brick no pool actor is in
    candidates[3].brickRid = 0;             // an unknown brick
    const auto plan = Plan(1, kScene, pool, candidates, 1.0, kMissionBrick);
    CHECK(plan.sourceBricks == std::vector<uint64_t> {kSceneBrick});
    CHECK(plan.verdicts[1] == fr::CandidateReject::OtherBrick);
    CHECK(plan.verdicts[2] == fr::CandidateReject::None);
    CHECK(plan.verdicts[3] == fr::CandidateReject::OtherBrick);
    CHECK(plan.moverBricks == std::vector<uint64_t> {0x1234});
    CHECK(plan.addedByTable == 1);
    CHECK(plan.eligible == 4);

    for (const auto& swap : plan.swaps) {
        CHECK(candidates[swap.candidate].brickRid != kMissionBrick);
        CHECK(candidates[swap.candidate].brickRid != 0);
    }

    // No start-enabled pool actor outside the mission brick: only walkers, from wherever they are.
    auto dedicated = pool;

    for (auto& entry : dedicated)
        entry.brickRid = kMissionBrick;

    const auto listed = Plan(1, kScene, dedicated, candidates, 1.0, kMissionBrick);
    CHECK(listed.sourceBricks.empty());
    CHECK(listed.moverBricks == std::vector<uint64_t> {kSceneBrick, 0x1234});
    CHECK(listed.addedByTable == 4);
    CHECK(listed.eligible == 4);
    CHECK(listed.swaps.size() == 4);

    // ... and without a mover table nothing at all, guards included.
    const auto none = fr::PlanTargetSwaps(1, kScene, dedicated, candidates, 1.0, kMissionBrick, nullptr, true);
    CHECK(none.sourceBricks.empty());
    CHECK(none.moverBricks.empty());
    CHECK(none.addedByTable == 0);
    CHECK(none.eligible == 0);
    CHECK(none.swaps.empty());
    CHECK(none.rejected.at(fr::CandidateReject::OtherBrick) == 6);
}

TEST_CASE("PlanTargetSwaps: in a brick no pool actor is in, only a walker the other rules let through") {
    // A layer's own brick (the full Bad Boy's mission_caipirinha, The Entertainer's): the pool names none of its NPCs.
    constexpr uint64_t kLayerBrick = 0x5246;
    const auto pool = Pool(8);
    std::vector<fr::TargetCandidate> c {
        Candidate(1001, kCivilian), // 0: listed civilian walker
        Candidate(1002, kCivilian), // 1: unlisted civilian
        Candidate(1003, kCivilian), // 2: listed, but never a target here
        Candidate(1004, kGuard),    // 3: listed guard
        Candidate(1005, kGuard),    // 4: unlisted guard
        Candidate(1006, kCivilian), // 5: listed, start disabled
        Candidate(1007, kCivilian), // 6: listed, a crowd character
        Candidate(1008, kCivilian), // 7: listed, a supplier
        Candidate(1009, kCivilian), // 8: listed, shares its repository id with a pool entry
        Candidate(1010, kCivilian), // 9: listed civilian walker of the pool's brick
    };

    for (size_t i = 0; i < 9; ++i)
        c[i].brickRid = kLayerBrick;

    c[5].startEnabled = false;
    c[6].crowd = true;
    c[7].role = "supplier";
    c[8].repo = Repo(5); // pool entry 5's id
    std::set<fr::Guid> walkers;

    for (const size_t i : {0, 2, 3, 5, 6, 7, 8, 9})
        walkers.insert(*c[i].repo);

    const std::set<fr::Guid> excluded {*c[2].repo};
    using R = fr::CandidateReject;

    const auto plan = fr::PlanTargetSwaps(3, kScene, pool, c, 1.0, kMissionBrick, &walkers, true, &excluded);
    const std::vector<R> expected {R::None,          R::OtherBrick, R::Excluded,  R::None,         R::OtherBrick,
                                   R::StartDisabled, R::Crowd,      R::RoleActor, R::SharedRepoId, R::None};
    CHECK(plan.verdicts == expected);
    CHECK(plan.sourceBricks == std::vector<uint64_t> {kSceneBrick});
    CHECK(plan.moverBricks == std::vector<uint64_t> {kLayerBrick});
    CHECK(plan.addedByTable == 2); // the listed civilian and the listed guard of the layer's brick
    CHECK(plan.eligible == 3);
    CHECK(plan.eligibleGuards == 1);

    std::set<size_t> used;

    for (const auto& swap : plan.swaps)
        used.insert(swap.candidate);

    CHECK(used.contains(0));
    CHECK(used.contains(3));

    // The same guard unlisted in the pool's brick is eligible (target_pool_any_guard); in the layer's it is not.
    auto inPoolBrick = c;
    inPoolBrick[4].brickRid = kSceneBrick;
    const auto there = fr::PlanTargetSwaps(3, kScene, pool, inPoolBrick, 1.0, kMissionBrick, &walkers, true, &excluded);
    CHECK(there.verdicts[4] == R::None);
    CHECK(there.eligibleGuards == 2);
    CHECK(there.addedByTable == 2);

    // Setting off: the listed guard still joins, from the layer's brick too.
    const auto off = fr::PlanTargetSwaps(3, kScene, pool, c, 1.0, kMissionBrick, &walkers, false, &excluded);
    CHECK(off.verdicts[3] == R::None);
    CHECK(off.verdicts[4] == R::OtherBrick);
    CHECK(off.addedByTable == 2);
}

TEST_CASE("PlanTargetSwaps breaks sort ties by repository id") {
    // Two candidates with the same brick and entity id (one template, two
    // instances): input order must not decide the outcome.
    const auto pool = Pool(4);
    auto a = Candidate(3001);
    auto b = Candidate(3002);
    a.entityId = b.entityId = 42;
    a.repo = Repo(500);
    b.repo = Repo(400);
    const std::vector<fr::TargetCandidate> ab {a, b};
    const std::vector<fr::TargetCandidate> ba {b, a};

    // One wanted: the smaller repository id comes first, in either input order.
    const auto x = PlanCanonical(pool, ab, 0.25);
    const auto y = PlanCanonical(pool, ba, 0.25);
    REQUIRE(x.swaps.size() == 1);
    REQUIRE(y.swaps.size() == 1);
    CHECK(ab[x.swaps[0].candidate].handle == 3002);
    CHECK(ba[y.swaps[0].candidate].handle == 3002);

    // Drawn: the same actors in the same slots.
    CHECK(Applied(pool, ab, Plan(1, kScene, pool, ab, 0.25, kMissionBrick)) ==
          Applied(pool, ba, Plan(1, kScene, pool, ba, 0.25, kMissionBrick)));
}

TEST_CASE("PlanTargetSwaps takes only the scene's known walkers") {
    const auto pool = Pool(40);
    const auto candidates = Candidates(60);

    // Every third candidate (the guards) is in the table, plus ids of actors not in this load (and the pool's own
    // walkers). The 40 unlisted civilians are rejected as standing civilians.
    std::set<fr::Guid> walkers = PoolRepos(pool);
    walkers.insert(Repo(77'777));
    walkers.insert(Repo(88'888));

    for (size_t i = 0; i < candidates.size(); i += 3)
        walkers.insert(*candidates[i].repo);

    const auto plan = fr::PlanTargetSwaps(3, kScene, pool, candidates, 0.25, kMissionBrick, &walkers);
    CHECK(plan.moverTable);
    CHECK(plan.eligible == 20);
    CHECK(plan.rejected.size() == 1);
    CHECK(plan.rejected.at(fr::CandidateReject::StandingCivilian) == 40);
    REQUIRE(plan.swaps.size() == 10);
    CHECK(plan.filled == 0);

    for (size_t i = 0; i < candidates.size(); ++i) {
        const bool listed = walkers.contains(*candidates[i].repo);
        CHECK(plan.verdicts[i] == (listed ? fr::CandidateReject::None : fr::CandidateReject::StandingCivilian));
    }

    for (const auto& swap : plan.swaps)
        CHECK(walkers.contains(*candidates[swap.candidate].repo));

    // Other rules still come first: a known walker that is a crowd character stays a crowd rejection.
    auto crowd = candidates;
    crowd[0].crowd = true;
    CHECK(fr::PlanTargetSwaps(3, kScene, pool, crowd, 0.25, kMissionBrick, &walkers).verdicts[0] ==
          fr::CandidateReject::Crowd);

    // An empty table: nothing is eligible, and every pool entry (the guards too, any guard off) is stationary;
    // with no eligible actor every one keeps its actor (none dropped).
    const std::set<fr::Guid> none;
    const auto empty = fr::PlanTargetSwaps(3, kScene, pool, candidates, 0.25, kMissionBrick, &none);
    CHECK(empty.moverTable);
    CHECK(empty.eligible == 0);
    CHECK(empty.rejected.at(fr::CandidateReject::StandingCivilian) == 40);
    CHECK(empty.rejected.at(fr::CandidateReject::GuardNotWalker) == 20); // the unlisted guards, any guard off
    CHECK(empty.stationaryInPool == 40);
    CHECK(empty.stationaryReplaced == 0);
    CHECK(empty.stationaryKept == 40);
    CHECK(empty.swaps.empty());
    CHECK(empty.drops.empty());
    CHECK(empty.length == 40);
}

TEST_CASE("PlanTargetSwaps swaps nothing in a scene without a mover table") {
    const auto pool = Pool(40);
    const auto candidates = Candidates(60);
    const auto plan = fr::PlanTargetSwaps(3, kScene, pool, candidates, 0.25, kMissionBrick, nullptr);
    CHECK_FALSE(plan.moverTable);
    CHECK(plan.wanted == 10);
    CHECK(plan.eligible == 0);
    CHECK(plan.swaps.empty());
    CHECK(plan.rejected.at(fr::CandidateReject::GuardNotWalker) == 20);  // any guard off
    CHECK(plan.rejected.at(fr::CandidateReject::UnknownMovement) == 40); // civilians: not known to walk
    fr::TargetPoolPlan unchanged;
    unchanged.length = pool.size();
    CHECK(Applied(pool, candidates, plan) == Applied(pool, candidates, unchanged));
}

TEST_CASE("PlanTargetSwaps with a mover table is deterministic and independent of candidate order") {
    const auto pool = Pool(40);
    const auto candidates = Candidates(60);
    std::set<fr::Guid> walkers = PoolRepos(pool);

    for (size_t i = 0; i < candidates.size(); i += 2)
        walkers.insert(*candidates[i].repo);

    const auto run = [&](const std::vector<fr::TargetCandidate>& c, int32_t seed) {
        return Applied(pool, c, fr::PlanTargetSwaps(seed, kScene, pool, c, 0.25, kMissionBrick, &walkers));
    };

    const auto a = run(candidates, 11);
    CHECK(a == run(candidates, 11));
    CHECK(a == run({candidates.rbegin(), candidates.rend()}, 11));
    CHECK(a != run(candidates, 12));

    // Ids in the table but absent from this load change nothing.
    walkers.insert(Repo(123'456));
    CHECK(a == run(candidates, 11));
}

TEST_CASE("KnownMovers reads the mover table") {
    // Whittleton Creek: Amelia Garros walked 413 m.
    const auto skunk = fr::KnownMovers(kScene);
    REQUIRE(skunk.has_value());
    CHECK(skunk->contains(*fr::ParseGuid("cafb2bda-485c-4c11-9df0-c1e6971dbbbb")));

    // Scene case does not matter.
    const auto upper = fr::KnownMovers("assembly:/_PRO/Scenes/Missions/Skunk/scene_skunk_mild_solitaire.entity");
    REQUIRE(upper.has_value());
    CHECK(*upper == *skunk);

    // Mendoza: Jorge De Luca stood still (0.2 m) and was picked as a target; he is not in the table.
    const auto sapo = fr::KnownMovers("assembly:/_pro/scenes/missions/elegant/scene_elegant_mild_sapo.entity");
    REQUIRE(sapo.has_value());
    CHECK_FALSE(sapo->empty());
    CHECK_FALSE(sapo->contains(*fr::ParseGuid("f2148e20-ae7f-4232-8110-124791063b3c")));

    // A map nobody has recorded yet, and a showdown.
    CHECK_FALSE(fr::KnownMovers("assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_bridge.entity"));
    CHECK_FALSE(fr::KnownMovers("assembly:/_pro/scenes/missions/ancestral/scene_ancestral_hot_bridge.entity"));
}

// --- target_pool_any_guard: guards without a table, walkers from it, one share ---

namespace {

// Candidates' repository ids of civilians only, as a scene's mover table.
std::set<fr::Guid> CivilianWalkersOf(std::span<const fr::TargetCandidate> candidates) {
    std::set<fr::Guid> walkers;

    for (const auto& c : candidates) {
        if (c.repo && c.kind == kCivilian)
            walkers.insert(*c.repo);
    }

    return walkers;
}

fr::TargetPoolPlan PlanAnyGuard(int32_t seed, std::span<const fr::PoolEntry> pool,
                                std::span<const fr::TargetCandidate> candidates, double share,
                                const std::set<fr::Guid>* walkers) {
    return fr::PlanTargetSwaps(seed, kScene, pool, candidates, share, kMissionBrick, walkers, true);
}

// The same without a draw.
fr::TargetPoolPlan PlanAnyGuardCanonical(std::span<const fr::PoolEntry> pool,
                                         std::span<const fr::TargetCandidate> candidates, double share,
                                         const std::set<fr::Guid>* walkers,
                                         const std::set<fr::Guid>* excluded = nullptr, bool trim = true) {
    return fr::PlanTargetSwapsWithDraw(kNoDraw, pool, candidates, share, kMissionBrick, walkers, true, excluded, trim);
}

} // namespace

TEST_CASE("any guard: eligibility by kind and mover table") {
    const auto pool = Pool(8);
    std::vector<fr::TargetCandidate> c {
        Candidate(1001, kGuard),    // 0: guard, not in the table
        Candidate(1002, kCivilian), // 1: stationary civilian (not in the table): unlisted
        Candidate(1003, kGuard),    // 2: crowd guard
        Candidate(1004, kCivilian), // 3: civilian walker
        Candidate(1005, kGuard),    // 4: start-disabled guard
        Candidate(1006, kGuard),    // 5: guard with a role
        Candidate(1007, kGuard),    // 6: guard of another brick
        Candidate(1008, kGuard),    // 7: guard in the table
    };
    c[2].crowd = true;
    c[4].startEnabled = false;
    c[5].role = "supplier";
    c[6].brickRid = 0x55;
    const std::set<fr::Guid> walkers {*c[3].repo, *c[7].repo};

    const auto plan = PlanAnyGuard(5, pool, c, 0.5, &walkers);
    CHECK(plan.verdicts[0] == fr::CandidateReject::None);
    CHECK(plan.verdicts[1] == fr::CandidateReject::StandingCivilian);
    CHECK(plan.verdicts[2] == fr::CandidateReject::Crowd);
    CHECK(plan.verdicts[3] == fr::CandidateReject::None);
    CHECK(plan.verdicts[4] == fr::CandidateReject::StartDisabled);
    CHECK(plan.verdicts[5] == fr::CandidateReject::RoleActor);
    CHECK(plan.verdicts[6] == fr::CandidateReject::OtherBrick);
    CHECK(plan.verdicts[7] == fr::CandidateReject::None);
    CHECK(plan.eligibleGuards == 2);
    CHECK(plan.eligible == 3);
    CHECK(plan.rejected.at(fr::CandidateReject::StandingCivilian) == 1);

    // Setting off: table only (the listed guard in, the unlisted one out).
    const auto off = fr::PlanTargetSwaps(5, kScene, pool, c, 0.5, kMissionBrick, &walkers, false);
    CHECK(off.verdicts[0] == fr::CandidateReject::GuardNotWalker);
    CHECK(off.verdicts[1] == fr::CandidateReject::StandingCivilian);
    CHECK(off.verdicts[3] == fr::CandidateReject::None);
    CHECK(off.verdicts[7] == fr::CandidateReject::None);
    CHECK(off.eligibleGuards == 1);
    CHECK(off.eligible == 2);
}

TEST_CASE("any guard only adds unlisted guards: with every actor listed, on and off plan alike") {
    const auto pool = Pool(40);
    const auto candidates = Candidates(60);
    const auto walkers = AllListed(pool, candidates);

    const auto on = PlanAnyGuard(1, pool, candidates, 0.25, &walkers);
    const auto off = fr::PlanTargetSwaps(1, kScene, pool, candidates, 0.25, kMissionBrick, &walkers, false);
    CHECK(on.swaps == off.swaps);
    CHECK(off.wanted == 10);
    CHECK(off.swaps.size() == 10);
    CHECK(off.eligibleGuards == 20);

    // No table and the setting off: nothing.
    const auto none = fr::PlanTargetSwaps(3, kScene, pool, candidates, 1.0, kMissionBrick, nullptr, false);
    CHECK(none.eligible == 0);
    CHECK(none.swaps.empty());
}

TEST_CASE("any guard: a scene without a mover table gets guards only, onto any slot") {
    const auto pool = Pool(40);             // 10 guard slots, 30 civilian
    const auto candidates = Candidates(60); // 20 guards (every third), 40 civilians

    const auto plan = PlanAnyGuardCanonical(pool, candidates, 1.0, nullptr);
    CHECK_FALSE(plan.moverTable);
    CHECK(plan.eligible == 20);
    CHECK(plan.eligibleGuards == 20);
    CHECK_FALSE(plan.rejected.contains(fr::CandidateReject::StandingCivilian)); // no table: no civilian is unlisted
    CHECK(plan.rejected.at(fr::CandidateReject::UnknownMovement) == 40);
    CHECK(plan.wanted == 40);
    CHECK(plan.capped);
    CHECK(plan.stationaryInPool == 0); // no table: no civilian is known to stand still

    // Slot i takes the i-th guard (candidate 3i): 15 of the 20 slots are civilians'.
    std::vector<fr::TargetSwap> expected;

    for (size_t i = 0; i < 20; ++i)
        expected.push_back({i, 3 * i, false});

    CHECK(plan.swaps == expected);
    size_t onCivilianSlots = 0;

    for (const auto& swap : plan.swaps)
        onCivilianSlots += pool[swap.slot].kind == kCivilian ? 1 : 0;

    CHECK(onCivilianSlots == 15);
}

TEST_CASE("one share drives the total swaps, guards and civilians from one set") {
    const auto pool = Pool(40);             // 10 guard slots, 30 civilian
    const auto candidates = Candidates(60); // 20 guards, 40 civilians
    // The civilian candidates and every pool entry listed: nothing stationary; the guards join as guards.
    auto walkers = CivilianWalkersOf(candidates);
    const auto repos = PoolRepos(pool);
    walkers.insert(repos.begin(), repos.end());

    // (share, wanted)
    constexpr std::pair<double, size_t> kShares[] = {{0.0, 0}, {0.3, 12}, {0.5, 20}, {1.0, 40}};

    for (const auto& row : kShares) {
        CAPTURE(row.first);
        const size_t wanted = row.second;
        const auto plan = PlanAnyGuard(1, pool, candidates, row.first, &walkers);
        CHECK(plan.eligible == 60);
        CHECK(plan.eligibleGuards == 20);
        CHECK(plan.stationaryInPool == 0);
        CHECK(plan.wanted == wanted);
        CHECK(plan.swaps.size() == wanted);
        CHECK(plan.filled == 0);
        CHECK_FALSE(plan.capped);

        std::set<size_t> slots;
        std::set<size_t> actors;

        for (const auto& swap : plan.swaps) {
            CHECK(slots.insert(swap.slot).second);
            CHECK(actors.insert(swap.candidate).second);
            CHECK_FALSE(swap.fill);
        }

        const auto after = Applied(pool, candidates, plan);
        CHECK(std::set<uint64_t>(after.begin(), after.end()).size() == after.size()); // no actor twice
    }

    // Without a draw, half the pool: slot i takes candidate i, guards (every third) and civilians alike.
    const auto half = PlanAnyGuardCanonical(pool, candidates, 0.5, &walkers);
    std::vector<fr::TargetSwap> expected;

    for (size_t i = 0; i < 20; ++i)
        expected.push_back({i, i, false});

    CHECK(half.swaps == expected);
    size_t guards = 0;

    for (const auto& swap : half.swaps)
        guards += candidates[swap.candidate].kind == kGuard ? 1 : 0;

    CHECK(guards == 7);
}

TEST_CASE("any guard: deterministic and independent of candidate order") {
    const auto pool = Pool(40);
    const auto candidates = Candidates(60);
    std::set<fr::Guid> walkers;

    for (size_t i = 0; i < candidates.size(); i += 2) {
        if (candidates[i].kind == kCivilian)
            walkers.insert(*candidates[i].repo);
    }

    const auto run = [&](const std::vector<fr::TargetCandidate>& c, int32_t seed) {
        return Applied(pool, c, PlanAnyGuard(seed, pool, c, 0.4, &walkers));
    };

    const auto a = run(candidates, 11);
    CHECK(a == run(candidates, 11));
    CHECK(a == run({candidates.rbegin(), candidates.rend()}, 11));
    CHECK(a != run(candidates, 12));
}

TEST_CASE("Mover table tiers: the Stopper tier holds every row, the GoodWalker tier only some of them") {
    constexpr const char* kSapo = "assembly:/_pro/scenes/missions/elegant/scene_elegant_mild_sapo.entity";
    const auto tiers = fr::SceneMovers(kSapo);
    REQUIRE(tiers.has_value());
    const auto good = fr::KnownMovers(kSapo);
    const auto any = fr::KnownMovers(kSapo, fr::MoverTier::Stopper);
    REQUIRE(good.has_value());
    REQUIRE(any.has_value());
    CHECK(any->size() == tiers->size());
    CHECK(any->size() > good->size());

    for (const auto& repo : *good)
        CHECK(any->contains(repo));

    // Brooklyn Bush paced 12.4 m across and kept at it: a Walker row, not a GoodWalker one.
    const auto brooklyn = *fr::ParseGuid("ba5181d6-27ce-406a-9fed-57cb9f1c3701");
    CHECK(tiers->at(brooklyn) == fr::MoverTier::Walker);
    CHECK(any->contains(brooklyn));
    CHECK_FALSE(good->contains(brooklyn));

    CHECK_FALSE(fr::SceneMovers("assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_bridge.entity"));
}

TEST_CASE("excluded actors: never a candidate, swapped first, and dropped when nothing is left") {
    const auto pool = Pool(40);             // 10 guard slots, 30 civilian
    const auto candidates = Candidates(60); // 20 guards, 40 civilians
    // Every pool entry listed too: nothing stationary.
    auto walkers = CivilianWalkersOf(candidates);
    const auto repos = PoolRepos(pool);
    walkers.insert(repos.begin(), repos.end());

    // Null or empty: exactly the plan without exclusions.
    const std::set<fr::Guid> none;
    const auto plain = PlanAnyGuard(1, pool, candidates, 0.3, &walkers);
    const auto empty = fr::PlanTargetSwaps(1, kScene, pool, candidates, 0.3, kMissionBrick, &walkers, true, &none);
    CHECK(plain.swaps == empty.swaps);
    CHECK(empty.excludedInPool == 0);
    CHECK(empty.excludedReplaced == 0);

    // Pool entries 0 (a guard) and 1 (a civilian), and two candidates (a guard and a civilian).
    const std::set<fr::Guid> excluded {*pool[0].repo, *pool[1].repo, *candidates[0].repo, *candidates[1].repo};

    SUBCASE("beyond the share: share 0 swaps the two excluded slots only") {
        const auto plan = PlanAnyGuardCanonical(pool, candidates, 0.0, &walkers, &excluded);
        CHECK(plan.verdicts[0] == fr::CandidateReject::Excluded);
        CHECK(plan.verdicts[1] == fr::CandidateReject::Excluded);
        CHECK(plan.rejected.at(fr::CandidateReject::Excluded) == 2);
        CHECK(plan.wanted == 0);
        // The first eligible candidates are 2 and 3.
        const std::vector<fr::TargetSwap> expected {{0, 2, true}, {1, 3, true}};
        CHECK(plan.swaps == expected);
        CHECK(plan.filled == 2);
        CHECK(plan.excludedInPool == 2);
        CHECK(plan.excludedReplaced == 2);
        CHECK(plan.excludedDropped == 0);
        CHECK(plan.excludedKept == 0);
        CHECK(plan.drops.empty());
        CHECK(plan.length == 40);
    }

    SUBCASE("within the share: they count toward it") {
        const auto plan = PlanAnyGuardCanonical(pool, candidates, 0.5, &walkers, &excluded);
        CHECK(plan.wanted == 20);
        std::vector<fr::TargetSwap> expected;

        for (size_t i = 0; i < 20; ++i)
            expected.push_back({i, i + 2, false});

        CHECK(plan.swaps == expected);
        CHECK(plan.filled == 0);
        CHECK(plan.excludedReplaced == 2);
    }

    SUBCASE("drawn: the excluded entries are replaced, the excluded candidates never come in") {
        const auto plan =
            fr::PlanTargetSwaps(1, kScene, pool, candidates, 0.5, kMissionBrick, &walkers, true, &excluded);
        CHECK(plan.swaps.size() == 20);
        CHECK(plan.excludedReplaced == 2);

        const auto after = Applied(pool, candidates, plan);
        REQUIRE(after.size() == pool.size());
        CHECK(after[0] != pool[0].handle);
        CHECK(after[1] != pool[1].handle);
        CHECK(std::find(after.begin(), after.end(), candidates[0].handle) == after.end());
        CHECK(std::find(after.begin(), after.end(), candidates[1].handle) == after.end());
        CHECK(std::set<uint64_t>(after.begin(), after.end()).size() == after.size()); // no actor twice
    }

    SUBCASE("no actor left: the excluded entry is dropped, below any length") {
        // Two excluded guard slots (0 and 4) and one eligible guard: slot 0 takes it, slot 4 is dropped and the
        // last entry moves into it.
        const std::vector<fr::TargetCandidate> one {Candidate(1001, kGuard)};
        const std::set<fr::Guid> both {*pool[0].repo, *pool[4].repo};
        const auto plan = PlanAnyGuardCanonical(pool, one, 0.0, nullptr, &both);
        const std::vector<fr::TargetSwap> swaps {{0, 0, true}};
        CHECK(plan.swaps == swaps);
        CHECK(plan.excludedInPool == 2);
        CHECK(plan.excludedReplaced == 1);
        CHECK(plan.excludedDropped == 1);
        CHECK(plan.excludedKept == 0);
        CHECK(plan.drops == std::vector<size_t> {4});
        const std::vector<fr::PoolMove> moves {{39, 4}};
        CHECK(plan.moves == moves);
        CHECK(plan.length == 39);

        const auto after = Applied(pool, one, plan);
        REQUIRE(after.size() == 39);
        CHECK(after[0] == 1001);
        CHECK(after[4] == pool[39].handle);
        CHECK(std::find(after.begin(), after.end(), pool[4].handle) == after.end());

        // Without the trim (the pool cannot be shortened) it stays, counted as kept.
        const auto kept = PlanAnyGuardCanonical(pool, one, 0.0, nullptr, &both, false);
        CHECK(kept.swaps == swaps);
        CHECK(kept.excludedDropped == 0);
        CHECK(kept.excludedKept == 1);
        CHECK(kept.drops.empty());
        CHECK(kept.moves.empty());
        CHECK(kept.length == 40);
    }

    SUBCASE("an unreadable (unreplaceable) excluded entry is dropped too") {
        auto fixed = Pool(8);
        fixed[0].replaceable = false;
        const std::set<fr::Guid> first {*fixed[0].repo};
        // (Its entries' ids are the bigger pool's, listed: nothing stationary.)
        const auto plan = fr::PlanTargetSwaps(3, kScene, fixed, candidates, 0.0, kMissionBrick, &walkers, true, &first);
        CHECK(plan.excludedInPool == 1);
        CHECK(plan.swaps.empty());
        CHECK(plan.drops == std::vector<size_t> {0});
        const std::vector<fr::PoolMove> moves {{7, 0}};
        CHECK(plan.moves == moves);
        CHECK(plan.length == 7);
        CHECK(plan.excludedDropped == 1);
        CHECK(plan.excludedKept == 0);
    }
}

TEST_CASE("Mover table: the full Landslide's rows, keyed by _scene_mamba as the swap loads it") {
    // The scene as the swap sets it (m_SceneResource, fr::kLandslideScene) and as the alias names it.
    const fr::SceneAlias alias {std::string(fr::kLandslideScene),
                                "assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity",
                                "assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_landslide.brick",
                                "the full Landslide",
                                "",
                                false};
    REQUIRE(fr::IsAliasedScene(&alias, fr::kLandslideScene));

    const auto tiers = fr::SceneMovers(alias.actual);
    REQUIRE(tiers.has_value());
    const auto good = fr::KnownMovers(alias.actual);
    const auto any = fr::KnownMovers(alias.actual, fr::MoverTier::Stopper);
    REQUIRE(good.has_value());
    REQUIRE(any.has_value());
    CHECK_FALSE(good->empty());
    CHECK(any->size() > good->size());

    // Case does not matter.
    const auto upper = fr::SceneMovers("ASSEMBLY:/_PRO/Scenes/Missions/CoastalTown/_Scene_Mamba.entity");
    REQUIRE(upper.has_value());
    CHECK(*upper == *tiers);

    // Mild Sapienza's own rows (mission01's day crowd) are another table: none of Landslide's crowd is there.
    const auto bingo = fr::SceneMovers(fr::ResolveScene(&alias, alias.actual));
    REQUIRE(bingo.has_value());

    for (const auto& [repo, tier] : *tiers)
        CHECK_FALSE(bingo->contains(repo));

    // Its never-targets (Marco Abiatti) are never rows.
    for (const fr::NeverTarget& target : fr::LandslideFull().neverTargets) {
        CAPTURE(target.name);
        CHECK_FALSE(tiers->contains(*fr::ParseGuid(target.repo)));
    }
}

TEST_CASE("Mover table: the full Author uses its own rows, or mild Sapienza's while it has none") {
    constexpr const char* kBingo = "assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity";
    fr::SceneAlias alias {std::string(fr::kAuthorScene),
                          kBingo,
                          "assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_author.brick",
                          "the full Author",
                          "",
                          false};
    alias.sharesCrowd = fr::test::Full("author").sharesCrowd;
    REQUIRE(alias.sharesCrowd);

    // The table scene is the full Author's own once it has rows, else mild Sapienza's; either has rows.
    const bool own = fr::SceneMovers(alias.actual).has_value();
    const std::string table = fr::MoverTableScene(&alias, alias.actual, own);
    CHECK(table == (own ? alias.actual : std::string(kBingo)));
    const auto rows = fr::SceneMovers(table);
    REQUIRE(rows.has_value());

    // Its never-target (Craig Black) is never a row of the table it uses.
    for (const fr::NeverTarget& target : fr::test::Full("author").neverTargets) {
        CAPTURE(target.name);
        CHECK_FALSE(rows->contains(*fr::ParseGuid(target.repo)));
    }
}

TEST_CASE("Mover table: the full Icon uses only its own scene's rows (the census key)") {
    constexpr const char* kBingo = "assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity";
    fr::SceneAlias alias {std::string(fr::kIconScene),
                          kBingo,
                          "assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_icon.brick",
                          "the full Icon",
                          "",
                          false};
    alias.sharesCrowd = fr::test::Full("icon").sharesCrowd;
    REQUIRE_FALSE(alias.sharesCrowd);

    // Its crowd is the movie set's, not mild Sapienza's: the table is looked up by its own scene, with or without
    // rows recorded for it.
    CHECK(fr::MoverTableScene(&alias, alias.actual, false) == alias.actual);
    CHECK(fr::MoverTableScene(&alias, alias.actual, true) == alias.actual);

    // Its never-targets (Dino Bosco, Sophia Wilde) are never rows of its scene.
    if (const auto rows = fr::SceneMovers(alias.actual)) {
        for (const fr::NeverTarget& target : fr::test::Full("icon").neverTargets) {
            CAPTURE(target.name);
            CHECK_FALSE(rows->contains(*fr::ParseGuid(target.repo)));
        }
    }
}

TEST_CASE("Mover table: the full Bad Boy's rows are its own, apart from the full Icon's") {
    // Both load _scene_copperhead (no shared crowd: its own scene is the table's): the Bad Boy's census rows are
    // tagged "badboy" and chosen only under it; under the full Icon no variant is loaded, so the scene's untagged
    // rows (the Icon's own) apply.
    const uint64_t icon[] = {fr::kTodSummerNightClearBrick.rid, fr::kLightingCopperheadBrick.rid};
    const auto badboyTags = fr::MoverTableVariants(icon, &fr::test::Full("badboy"));
    const fr::MoverTableChoice badboy = fr::ChooseMoverTable(fr::kIconScene, badboyTags);
    CHECK(badboy.variant == "badboy");
    const auto iconTags = fr::MoverTableVariants(icon, &fr::test::Full("icon"));
    const fr::MoverTableChoice iconChoice = fr::ChooseMoverTable(fr::kIconScene, iconTags);
    CHECK(iconChoice.variant.empty());
    CHECK_FALSE(iconChoice.fallback);

    const auto rows = fr::SceneMovers(fr::kIconScene, "badboy");
    REQUIRE(rows);
    CHECK_FALSE(rows->empty());
    // Never targets under the full Bad Boy (The Icon's two and Argus) are never its rows.
    for (const fr::NeverTarget& target : fr::test::Full("badboy").neverTargets) {
        CAPTURE(target.name);
        CHECK_FALSE(rows->contains(*fr::ParseGuid(target.repo)));
    }
    // The Icon's own rows are a table apart: the two share the Icon's crowd, so an
    // NPC may move in both, but neither census decides the other's rows.
    const auto icons = fr::SceneMovers(fr::kIconScene);
    REQUIRE(icons);
    CHECK_FALSE(icons->empty());
    CHECK(*icons != *rows);
}

TEST_CASE("Mover table: a map variant's own rows, only while it is loaded") {
    constexpr const char* kMeyer = "assembly:/_pro/scenes/missions/edgy/mission_fox/scene_edgy_mild_meyer.entity";
    constexpr const char* kDartmoor = "assembly:/_pro/scenes/missions/ancestral/scene_ancestral_mild_bridge.entity";
    const auto normal = fr::SceneMovers(kMeyer);
    const auto drop = fr::SceneMovers(kMeyer, "the_drop");
    REQUIRE(normal.has_value());
    REQUIRE(drop.has_value());
    // The normal map's rows stay its own.
    CHECK(*drop != *normal);
    CHECK(fr::KnownMovers(kMeyer, fr::MoverTier::Stopper, "the_drop")->size() == drop->size());
    CHECK(fr::KnownMovers(kMeyer, fr::MoverTier::GoodWalker, "the_drop")->size() < drop->size());

    // Scene case does not matter; a variant with no rows of its own has no table. The Liability has its own rows.
    // Every Dartmoor variant has rows, so an unrecorded one is made up.
    CHECK(*fr::SceneMovers("ASSEMBLY:/_PRO/Scenes/Missions/Edgy/Mission_Fox/Scene_Edgy_Mild_Meyer.entity",
                           "the_drop") == *drop);
    const auto liability = fr::SceneMovers(kMeyer, "liability");
    REQUIRE(liability.has_value());
    CHECK(*liability != *drop);
    CHECK(*liability != *normal);
    CHECK_FALSE(fr::SceneMovers(kDartmoor, "unrecorded"));
    CHECK_FALSE(fr::SceneMovers("assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity", "the_drop"));

    // The normal map: its own rows, no fallback.
    const auto none = fr::ChooseMoverTable(kMeyer, {});
    CHECK(none.variant.empty());
    CHECK(none.loaded.empty());
    CHECK_FALSE(none.fallback);
    CHECK_FALSE(none.lightingOnly);

    // The Drop loaded: its rows.
    const std::string_view theDrop[] = {"the_drop"};
    const auto chosen = fr::ChooseMoverTable(kMeyer, theDrop);
    CHECK(chosen.variant == "the_drop");
    CHECK(chosen.loaded == "the_drop");
    CHECK_FALSE(chosen.fallback);
    CHECK_FALSE(chosen.lightingOnly);

    // A variant nobody has recorded: the normal map's rows, as a fallback.
    const std::string_view unrecorded[] = {"unrecorded"};
    const auto fallback = fr::ChooseMoverTable(kDartmoor, unrecorded);
    CHECK(fallback.variant.empty());
    CHECK(fallback.loaded == "unrecorded");
    CHECK(fallback.fallback);
    CHECK_FALSE(fallback.lightingOnly);

    // Several loaded: the first one with rows of its own.
    const std::string_view both[] = {"sloth", "the_drop"};
    const auto second = fr::ChooseMoverTable(kMeyer, both);
    CHECK(second.variant == "the_drop");
    CHECK(second.loaded == "sloth");
    CHECK_FALSE(second.fallback);

    // The Drop's rows are Berlin's only: another scene with the name loaded falls back.
    const auto elsewhere = fr::ChooseMoverTable(kScene, theDrop);
    CHECK(elsewhere.variant.empty());
    CHECK(elsewhere.fallback);
}

TEST_CASE("Mover table: a lighting-only variant uses the normal map's rows") {
    constexpr const char* kBingo = "assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity";
    REQUIRE(fr::SceneMovers(kBingo).has_value());

    // Night and The Icon's lighting: the same crowd as the normal map, so its rows, and no fallback.
    for (const auto& [scene, name] :
         {std::pair {kBingo, "tod_ebola_night"}, std::pair {kBingo, "lighting_copperhead"}}) {
        CAPTURE(name);
        const std::string_view loaded[] = {name};
        const auto choice = fr::ChooseMoverTable(scene, loaded);
        CHECK(choice.variant.empty());
        CHECK(choice.loaded == name);
        CHECK_FALSE(choice.fallback);
        CHECK(choice.lightingOnly);
        // Never a table of its own.
        CHECK_FALSE(fr::SceneMovers(scene, name));
    }

    // A heavy variant without rows still falls back (and is not lighting only): the simple Landslide.
    const std::string_view landslide[] = {"landslide"};
    const auto heavy = fr::ChooseMoverTable(kBingo, landslide);
    CHECK(heavy.variant.empty());
    CHECK(heavy.fallback);
    CHECK_FALSE(heavy.lightingOnly);

    // A lighting-only variant next to a heavy one: the heavy one decides.
    const std::string_view mixed[] = {"tod_ebola_night", "landslide"};
    const auto both = fr::ChooseMoverTable(kBingo, mixed);
    CHECK(both.loaded == "landslide");
    CHECK(both.fallback);
    CHECK_FALSE(both.lightingOnly);
}

TEST_CASE("Mover table: a layer on another variant's bricks uses its own rows, not the base's") {
    constexpr const char* kPinochle = "assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity";
    constexpr const char* kBingo = "assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity";

    // The Undying Returns: its wrapper loads mission_sambuca, so the scene has both options' bricks.
    const uint64_t returns[] = {fr::kScenarioSambuca2Brick.rid, fr::kMissionSambucaBrick.rid};
    const auto returnsTags = fr::MoverTableVariants(returns, nullptr);
    REQUIRE(fr::SceneMovers(kPinochle, "the_undying_returns"));
    REQUIRE(fr::SceneMovers(kPinochle, "the_undying"));
    CHECK(*fr::SceneMovers(kPinochle, "the_undying_returns") != *fr::SceneMovers(kPinochle, "the_undying"));
    const auto returnsChoice = fr::ChooseMoverTable(kPinochle, returnsTags);
    CHECK(returnsChoice.variant == "the_undying_returns");
    CHECK(returnsChoice.loaded == "the_undying_returns");
    CHECK_FALSE(returnsChoice.fallback);
    // The Undying alone keeps its own rows.
    const uint64_t undying[] = {fr::kMissionSambucaBrick.rid};
    CHECK(fr::ChooseMoverTable(kPinochle, fr::MoverTableVariants(undying, nullptr)).variant == "the_undying");

    // The Deceivers: its wrapper loads The Congressman's and The Guru's bricks, both of which have rows.
    const uint64_t deceivers[] = {fr::kScenarioCorpsereviverBrick.rid, fr::kMissionMintjulepBrick.rid,
                                  fr::kMissionHarveywallbangerBrick.rid};
    const auto deceiversTags = fr::MoverTableVariants(deceivers, nullptr);
    REQUIRE(fr::SceneMovers(kBingo, "the_deceivers"));
    REQUIRE(fr::SceneMovers(kBingo, "the_congressman"));
    REQUIRE(fr::SceneMovers(kBingo, "the_guru"));
    CHECK(deceiversTags ==
          std::vector<std::string_view> {"the_deceivers", "the_congressman", "the_guru"}); // the layer first
    const auto deceiversChoice = fr::ChooseMoverTable(kBingo, deceiversTags);
    CHECK(deceiversChoice.variant == "the_deceivers");
    CHECK(deceiversChoice.loaded == "the_deceivers");
    CHECK_FALSE(deceiversChoice.fallback);
    // Each base alone keeps its own rows.
    const uint64_t congressman[] = {fr::kMissionMintjulepBrick.rid};
    CHECK(fr::ChooseMoverTable(kBingo, fr::MoverTableVariants(congressman, nullptr)).variant == "the_congressman");
    const uint64_t guru[] = {fr::kMissionHarveywallbangerBrick.rid};
    CHECK(fr::ChooseMoverTable(kBingo, fr::MoverTableVariants(guru, nullptr)).variant == "the_guru");

    // A layer with no rows of its own falls to the base it loads (its crowd is there), and the
    // choice says which variant is loaded: the layer, not the base whose rows are used.
    const std::string_view unrecordedLayer[] = {"unrecorded_layer", "the_undying"};
    const auto base = fr::ChooseMoverTable(kPinochle, unrecordedLayer);
    CHECK(base.variant == "the_undying");
    CHECK(base.loaded == "unrecorded_layer");
    CHECK_FALSE(base.fallback);
}

TEST_CASE("LoadedVariants: a wrapper's option sorts before every option whose bricks it loads") {
    // Made-up bricks: a wrapper that loads one other brick, which a one-brick option lists.
    static constexpr fr::VariantBrick kInner {"test_inner", "assembly:/test/inner.brick", 0x0011ull};
    static constexpr const fr::VariantBrick* kWrapperLoads[] = {&kInner};
    static constexpr fr::VariantBrick kWrapper {"test_wrapper", "assembly:/test/wrapper.brick", 0x0022ull,
                                                kWrapperLoads};
    const fr::VariantOption inner {"test_inner", {&kInner}, 0, true};
    const fr::VariantOption layer {"test_layer", {&kWrapper}, 0, true};
    // The base listed first, as on Miami and Sapienza: the layer still comes first.
    const fr::VariantOption* options[] = {&inner, &layer};
    const uint64_t loaded[] = {kWrapper.rid, kInner.rid};
    CHECK(fr::LoadedVariants(loaded, false, options) == std::vector<std::string_view> {"test_layer", "test_inner"});
    // The base alone: only it.
    const uint64_t innerOnly[] = {kInner.rid};
    CHECK(fr::LoadedVariants(innerOnly, false, options) == std::vector<std::string_view> {"test_inner"});

    // Every real wrapper's option sorts before each option whose bricks its wrapper loads, on every map.
    for (const fr::VariantOption* option : fr::AllVariantOptions()) {
        for (const fr::VariantBrick* brick : option->bricks) {
            for (const fr::VariantBrick* loads : brick->loads) {
                for (const fr::VariantOption* base : fr::AllVariantOptions()) {
                    if (base == option ||
                        std::find(base->bricks.begin(), base->bricks.end(), loads) == base->bricks.end())
                        continue;

                    CAPTURE(option->name);
                    CAPTURE(base->name);
                    std::vector<uint64_t> rids;
                    for (const fr::VariantBrick* b : option->bricks)
                        rids.push_back(b->rid);
                    for (const fr::VariantBrick* b : base->bricks)
                        rids.push_back(b->rid);
                    const auto names = fr::LoadedVariants(rids, false);
                    const auto at = [&](std::string_view name) {
                        return std::find(names.begin(), names.end(), name) - names.begin();
                    };
                    REQUIRE(at(option->name) < static_cast<std::ptrdiff_t>(names.size()));
                    CHECK(at(option->name) < at(base->name));
                }
            }
        }
    }
}

namespace {

// Pool handles 1..n (every fourth a guard); the civilians at odd indexes are
// listed walkers, the ones at even indexes are not (stationary).
std::set<fr::Guid> PoolWalkersOf(std::span<const fr::PoolEntry> pool) {
    std::set<fr::Guid> walkers;

    for (size_t i = 0; i < pool.size(); ++i) {
        if (pool[i].kind == kCivilian && i % 2 == 1)
            walkers.insert(*pool[i].repo);
    }

    return walkers;
}

std::set<fr::Guid> Union(std::set<fr::Guid> a, const std::set<fr::Guid>& b) {
    a.insert(b.begin(), b.end());
    return a;
}

// The pool handles that are stationary (any guard on).
std::set<uint64_t> StationaryHandles(std::span<const fr::PoolEntry> pool, const std::set<fr::Guid>* walkers) {
    std::set<uint64_t> out;

    for (const auto& entry : pool) {
        if (fr::IsStationaryEntry(entry, kMissionBrick, walkers, true))
            out.insert(entry.handle);
    }

    return out;
}

// Unlisted civilian candidates (ones who stand still): handles 2001..2000+n.
std::vector<fr::TargetCandidate> UnlistedCivilians(size_t n) {
    std::vector<fr::TargetCandidate> out;

    for (size_t i = 0; i < n; ++i)
        out.push_back(Candidate(2001 + i, kCivilian));

    return out;
}

} // namespace

TEST_CASE("IsStationaryEntry: unlisted start-enabled scene civilians, only with a mover table") {
    const std::set<fr::Guid> walkers {Repo(2)};
    const fr::PoolEntry civilian {1, true, kCivilian, Repo(1), kSceneBrick, true};
    CHECK(fr::IsStationaryEntry(civilian, kMissionBrick, &walkers, true));
    CHECK_FALSE(fr::IsStationaryEntry(civilian, kMissionBrick, nullptr, true)); // no table: unknown

    auto listed = civilian;
    listed.repo = Repo(2);
    CHECK_FALSE(fr::IsStationaryEntry(listed, kMissionBrick, &walkers, true));

    auto guard = civilian;
    guard.kind = kGuard;
    CHECK_FALSE(fr::IsStationaryEntry(guard, kMissionBrick, &walkers, true));
    CHECK(fr::IsStationaryEntry(guard, kMissionBrick, &walkers, false)); // any guard off: guards need the table too

    auto dedicated = civilian; // the mission brick's own target, start disabled
    dedicated.brickRid = kMissionBrick;
    dedicated.startEnabled = false;
    CHECK_FALSE(fr::IsStationaryEntry(dedicated, kMissionBrick, &walkers, true));
    dedicated.startEnabled = true;
    CHECK_FALSE(fr::IsStationaryEntry(dedicated, kMissionBrick, &walkers, true));

    auto unknownBrick = civilian;
    unknownBrick.brickRid = 0;
    CHECK_FALSE(fr::IsStationaryEntry(unknownBrick, kMissionBrick, &walkers, true));

    auto unread = civilian;
    unread.startEnabled = std::nullopt;
    CHECK_FALSE(fr::IsStationaryEntry(unread, kMissionBrick, &walkers, true));

    auto unreplaceable = civilian;
    unreplaceable.replaceable = false;
    CHECK_FALSE(fr::IsStationaryEntry(unreplaceable, kMissionBrick, &walkers, true));

    auto noRepo = civilian;
    noRepo.repo = std::nullopt;
    CHECK(fr::IsStationaryEntry(noRepo, kMissionBrick, &walkers, true));
}

TEST_CASE("stationary entries are the first slots swapped after excluded ones, every one whatever the share") {
    const auto pool = Pool(40); // 10 guards, 30 civilians: 20 listed walkers, 10 stationary (slots 2, 6, ..., 38)
    const auto candidates = Candidates(60);
    const auto walkers = Union(CivilianWalkersOf(candidates), PoolWalkersOf(pool));
    const auto stationary = StationaryHandles(pool, &walkers);
    REQUIRE(stationary.size() == 10);

    SUBCASE("share 0: the ten stationary slots only, beyond the share") {
        const auto plan = PlanAnyGuardCanonical(pool, candidates, 0.0, &walkers);
        std::vector<fr::TargetSwap> expected;

        for (size_t k = 0; k < 10; ++k)
            expected.push_back({2 + 4 * k, k, true});

        CHECK(plan.swaps == expected);
        CHECK(plan.filled == 10);
        CHECK(plan.stationaryInPool == 10);
        CHECK(plan.stationaryReplaced == 10);
        CHECK(plan.stationaryKept == 0);
    }

    SUBCASE("share 0.5: the stationary slots take the first ten actors, the first ten other slots the next") {
        const auto plan = PlanAnyGuardCanonical(pool, candidates, 0.5, &walkers);
        const std::vector<fr::TargetSwap> expected {
            {0, 10, false}, {1, 11, false},  {2, 0, false},   {3, 12, false}, {4, 13, false},
            {5, 14, false}, {6, 1, false},   {7, 15, false},  {8, 16, false}, {9, 17, false},
            {10, 2, false}, {11, 18, false}, {12, 19, false}, {14, 3, false}, {18, 4, false},
            {22, 5, false}, {26, 6, false},  {30, 7, false},  {34, 8, false}, {38, 9, false},
        };
        CHECK(plan.swaps == expected);
        CHECK(plan.filled == 0);
    }

    SUBCASE("drawn: the counts do not depend on the draw") {
        struct Row {
            double share;
            size_t wanted;
            size_t swaps;
            size_t filled; // beyond the share
        };
        constexpr Row kRows[] = {{0.0, 0, 10, 10}, {0.25, 10, 10, 0}, {0.5, 20, 20, 0}};

        for (const Row& row : kRows) {
            CAPTURE(row.share);
            const auto plan = PlanAnyGuard(1, pool, candidates, row.share, &walkers);
            CHECK(plan.wanted == row.wanted);
            CHECK(plan.swaps.size() == row.swaps);
            CHECK(plan.filled == row.filled);
            CHECK(plan.stationaryReplaced == 10);
            CHECK(plan.stationaryKept == 0);
            CHECK(plan.drops.empty());
            CHECK(plan.length == pool.size());

            const auto after = Applied(pool, candidates, plan);
            CHECK(std::set<uint64_t>(after.begin(), after.end()).size() == after.size()); // no actor twice

            for (const uint64_t handle : after)
                CHECK_FALSE(stationary.contains(handle));

            // Ten wanted at most: only stationary slots are swapped.
            for (const auto& swap : plan.swaps) {
                if (plan.wanted <= 10)
                    CHECK(stationary.contains(pool[swap.slot].handle));
            }
        }
    }
}

TEST_CASE("unlisted civilians never join: a stationary slot no eligible actor is left for keeps its actor") {
    // Pool(12): guards at 0, 4, 8; listed civilians at odd slots; stationary civilians at 2, 6, 10. One listed
    // walker and four unlisted civilians.
    const auto pool = Pool(12);
    const auto walkers = Union(PoolWalkersOf(pool), {Repo(1001)});
    std::vector<fr::TargetCandidate> c {Candidate(1001)};

    for (const auto& unlisted : UnlistedCivilians(4))
        c.push_back(unlisted);

    using R = fr::CandidateReject;
    const std::vector<R> verdicts {R::None, R::StandingCivilian, R::StandingCivilian, R::StandingCivilian,
                                   R::StandingCivilian};

    // All wanted: the walker takes the first stationary slot; the other two stationary slots and the nine others
    // keep their actors though the share wants them.
    const auto plan = PlanAnyGuardCanonical(pool, c, 1.0, &walkers);
    CHECK(plan.verdicts == verdicts);
    CHECK(plan.eligible == 1);
    CHECK(plan.rejected.at(R::StandingCivilian) == 4);
    CHECK(plan.wanted == 12);
    CHECK(plan.capped);
    const std::vector<fr::TargetSwap> expected {{2, 0, false}};
    CHECK(plan.swaps == expected);
    CHECK(plan.stationaryInPool == 3);
    CHECK(plan.stationaryReplaced == 1);
    CHECK(plan.stationaryKept == 2);
    CHECK(plan.drops.empty());
    CHECK(plan.length == 12);

    const auto after = Applied(pool, c, plan);
    const std::vector<uint64_t> written {1, 2, 1001, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    CHECK(after == written);

    // Share 0: the same swap, beyond the share.
    const auto none = PlanAnyGuardCanonical(pool, c, 0.0, &walkers);
    const std::vector<fr::TargetSwap> beyond {{2, 0, true}};
    CHECK(none.swaps == beyond);
    CHECK(none.filled == 1);
    CHECK(none.stationaryKept == 2);

    // Drawn, at every share: no unlisted civilian is ever swapped in.
    for (const double share : {0.0, 0.25, 0.5, 1.0}) {
        for (int32_t seed = 0; seed < 20; ++seed) {
            CAPTURE(share);
            CAPTURE(seed);
            const auto drawn = PlanAnyGuard(seed, pool, c, share, &walkers);

            for (const auto& swap : drawn.swaps)
                CHECK(swap.candidate == 0);
        }
    }
}

TEST_CASE("stationary entries are never dropped: with no eligible actor left they stay") {
    auto pool = Pool(16); // 4 guards, 12 civilians, none listed: 12 stationary
    const std::set<fr::Guid> walkers {Repo(9999)};
    REQUIRE(StationaryHandles(pool, &walkers).size() == 12);

    const std::vector<fr::TargetCandidate> none;
    const auto alone = PlanAnyGuardCanonical(pool, none, 1.0, &walkers);
    CHECK(alone.swaps.empty());
    CHECK(alone.drops.empty());
    CHECK(alone.moves.empty());
    CHECK(alone.length == 16);
    CHECK(alone.stationaryInPool == 12);
    CHECK(alone.stationaryKept == 12);

    // Two unlisted civilians: rejected, so every stationary slot stays as it is.
    const auto two = UnlistedCivilians(2);
    const auto plan = PlanAnyGuardCanonical(pool, two, 0.0, &walkers);
    CHECK(plan.swaps.empty());
    CHECK(plan.rejected.at(fr::CandidateReject::StandingCivilian) == 2);
    CHECK(plan.stationaryReplaced == 0);
    CHECK(plan.stationaryKept == 12);
    CHECK(plan.drops.empty());
    CHECK(plan.length == 16);
}

TEST_CASE("excluded slots take eligible actors before stationary ones; the rest are dropped below five") {
    // Pool(6): guards at 0 and 4, civilians 1, 2, 3, 5, none listed. Excluded: 0, 3, 5; stationary: 1, 2; other: 4.
    // One listed walker and one unlisted civilian.
    const auto pool = Pool(6);
    const std::set<fr::Guid> walkers {Repo(1001)};
    const std::set<fr::Guid> excluded {*pool[0].repo, *pool[3].repo, *pool[5].repo};
    std::vector<fr::TargetCandidate> c {Candidate(1001)};

    for (const auto& unlisted : UnlistedCivilians(1))
        c.push_back(unlisted);

    // The walker takes the first excluded slot; the unlisted civilian takes none, so the other two are dropped.
    const auto plan = PlanAnyGuardCanonical(pool, c, 0.0, &walkers, &excluded);
    const std::vector<fr::TargetSwap> expected {{0, 0, true}};
    CHECK(plan.swaps == expected);
    CHECK(plan.verdicts[1] == fr::CandidateReject::StandingCivilian);
    CHECK(plan.excludedInPool == 3);
    CHECK(plan.excludedReplaced == 1);
    CHECK(plan.excludedDropped == 2);
    CHECK(plan.excludedKept == 0);
    CHECK(plan.stationaryInPool == 2);
    CHECK(plan.stationaryKept == 2);
    CHECK(plan.drops == std::vector<size_t> {3, 5});
    const std::vector<fr::PoolMove> moves {{4, 3}};
    CHECK(plan.moves == moves);
    // Shorter than the five the picker may draw: dropped all the same (the mod logs an error).
    CHECK(plan.length == 4);
    CHECK(plan.length < fr::kMinTargetPoolLength);

    const std::vector<uint64_t> written {1001, 2, 3, 5};
    CHECK(Applied(pool, c, plan) == written);

    // Without the trim they stay, counted as kept.
    const auto kept = PlanAnyGuardCanonical(pool, c, 0.0, &walkers, &excluded, false);
    CHECK(kept.swaps == expected);
    CHECK(kept.excludedKept == 2);
    CHECK(kept.drops.empty());
    CHECK(kept.length == 6);

    // Only the unlisted civilian: every excluded entry is dropped, none replaced; the stationary ones stay.
    const auto unlisted = UnlistedCivilians(1);
    const auto alone = PlanAnyGuardCanonical(pool, unlisted, 0.0, &walkers, &excluded);
    CHECK(alone.swaps.empty());
    CHECK(alone.drops == std::vector<size_t> {0, 3, 5});
    CHECK(alone.stationaryKept == 2);
    const std::vector<uint64_t> trimmed {5, 2, 3};
    CHECK(Applied(pool, unlisted, alone) == trimmed);
}

TEST_CASE("without a mover table: no stationary entry; excluded entries go when guards run out") {
    const auto pool = Pool(6);
    const std::set<fr::Guid> excluded {*pool[1].repo, *pool[2].repo};
    const std::vector<fr::TargetCandidate> c {Candidate(1001, kGuard), Candidate(2001, kCivilian)};

    const auto plan = PlanAnyGuardCanonical(pool, c, 0.0, nullptr, &excluded);
    const std::vector<fr::CandidateReject> verdicts {fr::CandidateReject::None, fr::CandidateReject::UnknownMovement};
    CHECK(plan.verdicts == verdicts);
    CHECK(plan.stationaryInPool == 0);
    const std::vector<fr::TargetSwap> expected {{1, 0, true}};
    CHECK(plan.swaps == expected);
    CHECK(plan.drops == std::vector<size_t> {2});
    const std::vector<fr::PoolMove> moves {{5, 2}};
    CHECK(plan.moves == moves);
    CHECK(plan.length == 5);
}

TEST_CASE("unlisted civilians: of the pool's bricks the table does not list, rejected after every other rule") {
    const auto pool = Pool(8);
    const std::set<fr::Guid> walkers {Repo(1001)};
    const std::set<fr::Guid> excluded {Repo(1006)};
    std::vector<fr::TargetCandidate> c {
        Candidate(1001),                        // 0: listed civilian
        Candidate(1002),                        // 1: unlisted civilian
        Candidate(1003, kGuard),                // 2: unlisted guard (any guard off)
        Candidate(1004),                        // 3: unlisted civilian of another brick
        Candidate(1005),                        // 4: unlisted civilian, a crowd character
        Candidate(1006),                        // 5: unlisted civilian, never a target here
        Candidate(1007),                        // 6: unlisted civilian, a mule
        Candidate(1008, fr::kUnknownActorKind), // 7: unlisted, kind unknown
        Candidate(1009),                        // 8: unlisted civilian sharing a pool entry's repository id
        Candidate(1010),                        // 9: unlisted civilian, start disabled
    };
    c[3].brickRid = 0x1234;
    c[4].crowd = true;
    c[6].role = "mule";
    c[8].repo = Repo(3);
    c[9].startEnabled = false;

    using R = fr::CandidateReject;
    const auto plan = fr::PlanTargetSwaps(1, kScene, pool, c, 0.5, kMissionBrick, &walkers, false, &excluded);
    const std::vector<R> expected {
        R::None,     R::StandingCivilian, R::GuardNotWalker, R::OtherBrick,   R::Crowd,
        R::Excluded, R::RoleActor,        R::OtherKind,      R::SharedRepoId, R::StartDisabled,
    };
    CHECK(plan.verdicts == expected);
    CHECK(plan.eligible == 1);
    CHECK(plan.rejected.at(R::StandingCivilian) == 1);
    CHECK_FALSE(plan.rejected.contains(R::None));
    // Every pool entry is stationary (none listed, guards too with any guard off): the one walker takes one.
    CHECK(plan.stationaryInPool == 8);
    REQUIRE(plan.swaps.size() == 1);
    CHECK(plan.swaps[0].candidate == 0);
    CHECK(plan.stationaryKept == 7);

    // Without a table no civilian is a standing civilian (nor a walker): its movement is unknown.
    const auto noTable = fr::PlanTargetSwaps(1, kScene, pool, c, 0.5, kMissionBrick, nullptr, false, &excluded);
    CHECK(noTable.verdicts[0] == R::UnknownMovement);
    CHECK(noTable.verdicts[1] == R::UnknownMovement);
    CHECK(noTable.verdicts[2] == R::GuardNotWalker);
    CHECK(noTable.verdicts[7] == R::OtherKind);
    CHECK_FALSE(noTable.rejected.contains(R::StandingCivilian));

    // Any guard on: the unlisted guard is eligible.
    const auto anyGuard = fr::PlanTargetSwaps(1, kScene, pool, c, 0.5, kMissionBrick, &walkers, true, &excluded);
    CHECK(anyGuard.verdicts[2] == R::None);
    CHECK(anyGuard.verdicts[1] == R::StandingCivilian);
}

TEST_CASE("each non-walker of a pool brick gets the reject reason of its own situation, and the counts add up") {
    const auto pool = Pool(8);
    const std::set<fr::Guid> walkers {Repo(1001)};
    const std::vector<fr::TargetCandidate> c {
        Candidate(1001, kGuard),                // 0: a guard the table lists as a walker
        Candidate(1002, kGuard),                // 1: a guard the table does not list
        Candidate(1003, kGuard),                // 2: another
        Candidate(1004, kCivilian),             // 3: a civilian the table does not list
        Candidate(1005, fr::kUnknownActorKind), // 4: kind unknown
        Candidate(1006, 2),                     // 5: another actor type (eAT_Hitman)
    };
    using R = fr::CandidateReject;
    const auto rejectedTotal = [](const fr::TargetPoolPlan& plan) {
        size_t total = 0;
        for (const auto& [reject, count] : plan.rejected)
            total += count;
        return total;
    };

    // Any guard off: the unlisted guards are rejected as guards, not lumped in with the other kinds.
    const auto off = fr::PlanTargetSwaps(1, kScene, pool, c, 0.5, kMissionBrick, &walkers, false);
    CHECK(off.verdicts == std::vector<R> {R::None, R::GuardNotWalker, R::GuardNotWalker, R::StandingCivilian,
                                          R::OtherKind, R::OtherKind});
    CHECK(off.rejected.at(R::GuardNotWalker) == 2);
    CHECK(off.rejected.at(R::StandingCivilian) == 1);
    CHECK(off.rejected.at(R::OtherKind) == 2);
    CHECK(off.eligible + rejectedTotal(off) == c.size());

    // Any guard on: the guards join; the civilian and the other kinds keep their reasons.
    const auto on = fr::PlanTargetSwaps(1, kScene, pool, c, 0.5, kMissionBrick, &walkers, true);
    CHECK(on.verdicts == std::vector<R> {R::None, R::None, R::None, R::StandingCivilian, R::OtherKind, R::OtherKind});
    CHECK_FALSE(on.rejected.contains(R::GuardNotWalker));
    CHECK(on.eligible + rejectedTotal(on) == c.size());

    // No table, any guard off: the guards are still rejected as guards; the civilian is not known to walk.
    const auto noTable = fr::PlanTargetSwaps(1, kScene, pool, c, 0.5, kMissionBrick, nullptr, false);
    CHECK(noTable.verdicts == std::vector<R> {R::GuardNotWalker, R::GuardNotWalker, R::GuardNotWalker,
                                              R::UnknownMovement, R::OtherKind, R::OtherKind});
    CHECK(noTable.rejected.at(R::GuardNotWalker) == 3);
    CHECK(noTable.rejected.at(R::UnknownMovement) == 1);
    CHECK_FALSE(noTable.rejected.contains(R::StandingCivilian));
    CHECK(noTable.eligible + rejectedTotal(noTable) == c.size());
}

TEST_CASE("PlanTargetSwaps draws its order with ShuffleTargetOrder, then assigns it") {
    // Pool(12): excluded 1 and 4; stationary 2, 6, 10; one guard and one listed civilian; three unlisted civilians.
    const auto pool = Pool(12);
    const std::set<fr::Guid> excluded {*pool[1].repo, *pool[4].repo};
    const auto walkers = Union(PoolWalkersOf(pool), {Repo(1002)});
    std::vector<fr::TargetCandidate> c {Candidate(1001, kGuard), Candidate(1002)};

    for (const auto& unlisted : UnlistedCivilians(3))
        c.push_back(unlisted);

    // Candidate 1 is a walker (listed); candidate 0 a stationary guard.
    auto order = Order({1, 4}, {2, 6, 10}, {0, 3, 5, 7, 8, 9, 11}, {0, 1});
    order.walkers = {1};
    fr::ShuffleTargetOrder(99, kScene, order);
    auto expected = fr::AssignTargetSlots(order, 6).swaps;
    std::sort(expected.begin(), expected.end(),
              [](const fr::TargetSwap& a, const fr::TargetSwap& b) { return a.slot < b.slot; });

    const auto plan = fr::PlanTargetSwaps(99, kScene, pool, c, 0.5, kMissionBrick, &walkers, true, &excluded);
    CHECK(plan.wanted == 6);
    CHECK(plan.eligibleWalkers == 1);
    CHECK(plan.swaps == expected);
    // The two eligible actors take the two excluded slots, whatever the draw; the stationary ones keep theirs.
    CHECK(plan.swaps.size() == 2);
    CHECK(plan.excludedReplaced == 2);
    CHECK(plan.stationaryReplaced == 0);
    CHECK(plan.stationaryKept == 3);
    CHECK(plan.drops.empty());

    // Deterministic, and independent of the candidates' order.
    CHECK(fr::PlanTargetSwaps(99, kScene, pool, c, 0.5, kMissionBrick, &walkers, true, &excluded).swaps == plan.swaps);
    const std::vector<fr::TargetCandidate> reversed(c.rbegin(), c.rend());
    const auto again = fr::PlanTargetSwaps(99, kScene, pool, reversed, 0.5, kMissionBrick, &walkers, true, &excluded);
    CHECK(Applied(pool, reversed, again) == Applied(pool, c, plan));
}

TEST_CASE("stationary rule: the mission brick's dedicated targets and a table-less scene are left alone") {
    auto pool = Pool(30);

    for (size_t i = 0; i < 6; ++i) {
        pool[i].brickRid = kMissionBrick;
        pool[i].startEnabled = false;
    }

    const std::vector<fr::TargetCandidate> none;
    const std::set<fr::Guid> walkers {Repo(9999)};
    const auto plan = PlanAnyGuard(5, pool, none, 1.0, &walkers);
    CHECK(plan.swaps.empty());
    CHECK(plan.drops.empty());
    CHECK(plan.length == pool.size());

    for (size_t i = 0; i < 6; ++i)
        CHECK_FALSE(fr::IsStationaryEntry(pool[i], kMissionBrick, &walkers, true));

    // No mover table: civilians are unknown, nothing is swapped beyond the share or dropped.
    const auto candidates = Candidates(30);
    const auto noTable = PlanAnyGuard(5, pool, candidates, 0.0, nullptr);
    CHECK(noTable.stationaryInPool == 0);
    CHECK(noTable.swaps.empty());
    CHECK(noTable.drops.empty());
    CHECK(noTable.length == pool.size());
}

TEST_CASE("stationary rule: a pool like the full Bad Boy's swaps every eligible actor onto stationary entries") {
    // 52 entries: 3 dedicated targets, 13 guards, 36 civilians of which 11 listed walkers (25 stationary).
    std::vector<fr::PoolEntry> pool;

    for (uint64_t i = 0; i < 3; ++i)
        pool.push_back({1 + i, true, kCivilian, Repo(1 + i), kMissionBrick, false});

    for (uint64_t i = 3; i < 16; ++i)
        pool.push_back({1 + i, true, kGuard, Repo(1 + i), kSceneBrick, true});

    for (uint64_t i = 16; i < 52; ++i)
        pool.push_back({1 + i, true, kCivilian, Repo(1 + i), kSceneBrick, true});

    std::vector<fr::TargetCandidate> candidates;

    for (uint64_t i = 0; i < 7; ++i)
        candidates.push_back(Candidate(1001 + i, kCivilian));

    for (uint64_t i = 7; i < 15; ++i)
        candidates.push_back(Candidate(1001 + i, kGuard));

    std::set<fr::Guid> walkers = CivilianWalkersOf(candidates);

    for (uint64_t i = 16; i < 27; ++i)
        walkers.insert(Repo(1 + i));

    const auto stationary = StationaryHandles(pool, &walkers);
    REQUIRE(stationary.size() == 25);

    // 25 wanted, 25 stationary, 15 eligible actors: all 15 go to stationary slots, 10 stay.
    const auto plan = PlanAnyGuard(-291838821, pool, candidates, 0.489, &walkers);
    CHECK(plan.stationaryInPool == 25);
    CHECK(plan.wanted == 25);
    CHECK(plan.capped);
    CHECK(plan.swaps.size() == 15);
    CHECK(plan.stationaryReplaced == 15);
    CHECK(plan.stationaryKept == 10);
    CHECK(plan.drops.empty());
    CHECK(plan.length == 52);

    for (const auto& swap : plan.swaps)
        CHECK(stationary.contains(pool[swap.slot].handle));

    const auto after = Applied(pool, candidates, plan);
    REQUIRE(after.size() == 52);
    CHECK(std::set<uint64_t>(after.begin(), after.end()).size() == 52);

    for (uint64_t handle = 1; handle <= 3; ++handle) // the dedicated targets stay
        CHECK(std::find(after.begin(), after.end(), handle) != after.end());
}

TEST_CASE("excluded trim: a pool like the Garden Show's keeps none of the mansion's staff") {
    // 28 entries: 5 start-enabled scene guards (0-3, 27) and 23 dedicated targets of the mission brick (4-26), 5 of
    // them guards; 19 of the 23 are inside the closed mansion (SealedActors.inc). Eight scene guards are eligible.
    std::vector<fr::PoolEntry> pool;
    const std::set<size_t> guards {0, 1, 2, 3, 6, 9, 17, 19, 23, 27};
    const std::set<size_t> outside {0, 1, 2, 3, 5, 9, 10, 26, 27};
    std::set<fr::Guid> excluded;

    for (uint64_t i = 0; i < 28; ++i) {
        const bool scene = i < 4 || i == 27;
        pool.push_back({1 + i, true, guards.contains(i) ? kGuard : kCivilian, Repo(1 + i),
                        scene ? kSceneBrick : kMissionBrick, scene});

        if (!outside.contains(i))
            excluded.insert(Repo(1 + i));
    }

    REQUIRE(excluded.size() == 19);
    std::vector<fr::TargetCandidate> candidates;

    for (uint64_t i = 0; i < 8; ++i)
        candidates.push_back(Candidate(1001 + i, kGuard));

    const std::set<fr::Guid> walkers {Repo(9999)}; // the variant's table: none of its movers eligible here

    const auto plan =
        fr::PlanTargetSwaps(-291838821, kScene, pool, candidates, 0.811, kMissionBrick, &walkers, true, &excluded);
    CHECK(plan.excludedInPool == 19);
    CHECK(plan.excludedReplaced == 8); // every eligible guard took an excluded entry
    CHECK(plan.excludedDropped == 11);
    CHECK(plan.excludedKept == 0);
    CHECK(plan.length == 17);

    const auto after = Applied(pool, candidates, plan);
    REQUIRE(after.size() == 17);
    CHECK(std::set<uint64_t>(after.begin(), after.end()).size() == 17);

    for (const auto& entry : pool) {
        const bool kept = std::find(after.begin(), after.end(), entry.handle) != after.end();
        CHECK(kept == !excluded.contains(*entry.repo));
    }

    for (const auto& candidate : candidates)
        CHECK(std::find(after.begin(), after.end(), candidate.handle) != after.end());

    // No eligible actor at all: the 19 still go.
    const std::vector<fr::TargetCandidate> none;
    const auto alone =
        fr::PlanTargetSwaps(-291838821, kScene, pool, none, 0.811, kMissionBrick, &walkers, true, &excluded);
    CHECK(alone.length == 9);
    CHECK(alone.excludedDropped == 19);
    CHECK(alone.excludedKept == 0);
}

TEST_CASE("ShareAt puts the per-load roll between the least and most swap") {
    const fr::ShareRange range =
        fr::ClampShareRange(0.25, 0.75, {fr::kDefaultTargetPoolSwapMin, fr::kDefaultTargetPoolSwapMax});
    CHECK(fr::ShareAt(range, 0.0) == 0.25);
    CHECK(fr::ShareAt(range, 1.0) == 0.75);
    CHECK(fr::ShareAt(range, 0.5) == 0.5);

    // The full range [0, 1] uses the roll as is.
    const fr::ShareRange all = fr::ClampShareRange(0.0, 1.0, {});
    CHECK(fr::ShareAt(all, fr::DrawSwapShare(1234, kScene)) == fr::DrawSwapShare(1234, kScene));
    // The least and most equal: a fixed share.
    CHECK(fr::ShareAt(fr::ClampShareRange(0.3, 0.3, {}), 0.9) == doctest::Approx(0.3));
}

namespace {

// Walkers: civilians 1001.. the mover table lists. Stationary guards: guards
// 2001.. it does not list (eligible through anyGuard only).
std::vector<fr::TargetCandidate> WalkersAndGuards(size_t walkers, size_t guards) {
    std::vector<fr::TargetCandidate> out;

    for (size_t i = 0; i < walkers; ++i)
        out.push_back(Candidate(1001 + i, kCivilian));

    for (size_t i = 0; i < guards; ++i)
        out.push_back(Candidate(2001 + i, kGuard));

    return out;
}

// The pool's entries and the walkers listed: no pool entry is stationary.
std::set<fr::Guid> WalkerTable(std::span<const fr::PoolEntry> pool, std::span<const fr::TargetCandidate> candidates) {
    std::set<fr::Guid> walkers = PoolRepos(pool);

    for (const auto& c : candidates) {
        if (c.kind == kCivilian)
            walkers.insert(*c.repo);
    }

    return walkers;
}

struct PickCounts {
    size_t walkers = 0;
    size_t guards = 0;
};

// Who one plan's swaps picked, by kind.
PickCounts CountPicks(const fr::TargetPoolPlan& plan, std::span<const fr::TargetCandidate> candidates) {
    PickCounts counts;

    for (const fr::TargetSwap& swap : plan.swaps) {
        if (candidates[swap.candidate].kind == kGuard)
            ++counts.guards;
        else
            ++counts.walkers;
    }

    return counts;
}

// The same over seeds 1..seeds.
PickCounts CountPicks(int32_t seeds, std::span<const fr::PoolEntry> pool,
                      std::span<const fr::TargetCandidate> candidates, double share,
                      const std::set<fr::Guid>* walkers) {
    PickCounts counts;

    for (int32_t seed = 1; seed <= seeds; ++seed) {
        const PickCounts one = CountPicks(PlanAnyGuard(seed, pool, candidates, share, walkers), candidates);
        counts.walkers += one.walkers;
        counts.guards += one.guards;
    }

    return counts;
}

// Five swaps per load over 4000 loads: 20000 picks, each a stationary guard
// with chance 0.1 while both kinds last, independently. Binomial(20000, 0.1):
// mean 2000, sd sqrt(20000 x 0.1 x 0.9) = 42.4, so 5 sd either side is
// (1788, 2212). A uniform draw over the 80 actors gives about 10000.
constexpr int32_t kShareSeeds = 4000;
constexpr size_t kShareGuardsLow = 1788;
constexpr size_t kShareGuardsHigh = 2212;

} // namespace

TEST_CASE("stander share: with plenty of both, about 1 swap in 10 takes a stationary guard") {
    const auto pool = Pool(5); // all of it: five swaps per load, fewer than either kind
    const auto candidates = WalkersAndGuards(40, 40);
    const auto walkers = WalkerTable(pool, candidates);

    const auto plan = PlanAnyGuard(1, pool, candidates, 1.0, &walkers);
    CHECK(plan.eligible == 80);
    CHECK(plan.eligibleWalkers == 40);
    CHECK(plan.eligibleGuards == 40);
    REQUIRE(plan.swaps.size() == 5);

    const PickCounts counts = CountPicks(kShareSeeds, pool, candidates, 1.0, &walkers);
    REQUIRE(counts.walkers + counts.guards == static_cast<size_t>(5 * kShareSeeds));
    CHECK(counts.guards > kShareGuardsLow);
    CHECK(counts.guards < kShareGuardsHigh);
}

TEST_CASE("stander share: the same 1 in 10 however many walkers and stationary guards there are") {
    const auto pool = Pool(5); // five swaps per load: walkers and guards both last

    // Both kinds outnumber the five swaps, so every pick is still a stationary guard with chance 0.1:
    // Binomial(20000, 0.1), inside (1788, 2212) as above. A uniform draw lands outside on both sides: ten
    // walkers against 100 stationary guards gives about 20000 x 100/110 = 18182 guards, and 100 walkers
    // against 40 gives about 20000 x 40/140 = 5714.
    for (const std::pair<size_t, size_t>& mix : std::vector<std::pair<size_t, size_t>> {{10, 100}, {100, 40}}) {
        CAPTURE(mix.first);
        CAPTURE(mix.second);
        const auto candidates = WalkersAndGuards(mix.first, mix.second);
        const auto walkers = WalkerTable(pool, candidates);

        const PickCounts counts = CountPicks(kShareSeeds, pool, candidates, 1.0, &walkers);
        REQUIRE(counts.walkers + counts.guards == static_cast<size_t>(5 * kShareSeeds));
        CHECK(counts.guards > kShareGuardsLow);
        CHECK(counts.guards < kShareGuardsHigh);
    }
}

TEST_CASE("stander share: once the walkers run out, the remaining swaps take stationary guards") {
    const auto pool = Pool(20); // all of it: 20 swaps per load
    const auto candidates = WalkersAndGuards(2, 30);
    const auto walkers = WalkerTable(pool, candidates);

    // Both walkers are picked, then the other 18 swaps all take guards.
    for (int32_t seed = 1; seed <= 200; ++seed) {
        CAPTURE(seed);
        const auto plan = PlanAnyGuard(seed, pool, candidates, 1.0, &walkers);
        CHECK_FALSE(plan.capped);
        const PickCounts counts = CountPicks(plan, candidates);
        CHECK(counts.walkers == 2);
        CHECK(counts.guards == 18);
    }
}

TEST_CASE("stander share: once the stationary guards run out, the remaining swaps take walkers") {
    const auto pool = Pool(20); // all of it: 20 swaps per load
    const auto candidates = WalkersAndGuards(30, 1);
    const auto walkers = WalkerTable(pool, candidates);

    // Every load makes its 20 swaps: once the one guard is picked, the rest are walkers. It is among the 20
    // with chance 1 - 0.9^20 = 0.878: over 400 loads mean 351.4, sd 6.5, so 5 sd either side is (318, 384).
    size_t withGuard = 0;

    for (int32_t seed = 1; seed <= 400; ++seed) {
        CAPTURE(seed);
        const auto plan = PlanAnyGuard(seed, pool, candidates, 1.0, &walkers);
        CHECK_FALSE(plan.capped);
        const PickCounts counts = CountPicks(plan, candidates);
        CHECK(counts.walkers + counts.guards == 20);
        CHECK(counts.guards <= 1);
        withGuard += counts.guards;
    }

    CHECK(withGuard > 318);
    CHECK(withGuard < 384);
}

TEST_CASE("stander share: when both run out the plan is capped, excluded slots dropped and stationary ones kept") {
    // Pool(12): guards at 0, 4 and 8. Excluded: 1, 2 and 6. Stationary: 3 and 5 (civilians the table does not list).
    const auto pool = Pool(12);
    const std::set<fr::Guid> excluded {*pool[1].repo, *pool[2].repo, *pool[6].repo};
    const auto candidates = WalkersAndGuards(1, 1);
    std::set<fr::Guid> walkers = WalkerTable(pool, candidates);
    walkers.erase(*pool[3].repo);
    walkers.erase(*pool[5].repo);

    for (int32_t seed = 1; seed <= 20; ++seed) {
        CAPTURE(seed);
        const auto plan =
            fr::PlanTargetSwaps(seed, kScene, pool, candidates, 0.5, kMissionBrick, &walkers, true, &excluded);
        CHECK(plan.wanted == 6);
        CHECK(plan.eligible == 2);
        CHECK(plan.eligibleWalkers == 1);
        CHECK(plan.capped);
        CHECK(plan.swaps.size() == 2);

        // The walker and the guard take two of the three excluded slots; the third is dropped.
        CHECK(plan.excludedReplaced == 2);
        CHECK(plan.excludedDropped == 1);
        CHECK(plan.stationaryInPool == 2);
        CHECK(plan.stationaryReplaced == 0);
        CHECK(plan.stationaryKept == 2);
        CHECK(plan.length == 11);

        const auto after = Applied(pool, candidates, plan);
        REQUIRE(after.size() == 11);
        CHECK(std::find(after.begin(), after.end(), candidates[0].handle) != after.end());
        CHECK(std::find(after.begin(), after.end(), candidates[1].handle) != after.end());
        CHECK(std::find(after.begin(), after.end(), pool[3].handle) != after.end());
        CHECK(std::find(after.begin(), after.end(), pool[5].handle) != after.end());

        for (const size_t gone : std::vector<size_t> {1, 2, 6})
            CHECK(std::find(after.begin(), after.end(), pool[gone].handle) == after.end());
    }
}

TEST_CASE("stander share: without a mover table every pick is a guard, each equally likely") {
    const auto pool = Pool(4);
    const auto candidates = WalkersAndGuards(0, 6);

    const auto plan = PlanAnyGuard(1, pool, candidates, 0.25, nullptr);
    CHECK_FALSE(plan.moverTable);
    CHECK(plan.eligible == 6);
    CHECK(plan.eligibleWalkers == 0);

    // The first pick over many seeds: every guard, each about a sixth of the time.
    constexpr int32_t kSeeds = 3000;
    std::vector<size_t> firsts(candidates.size(), 0);

    for (int32_t seed = 1; seed <= kSeeds; ++seed) {
        const auto swaps = PlanAnyGuard(seed, pool, candidates, 0.25, nullptr).swaps;
        REQUIRE(swaps.size() == 1);
        ++firsts[swaps[0].candidate];
    }

    for (const size_t count : firsts) {
        CHECK(count > 400);
        CHECK(count < 600);
    }

    // Over a whole draw, every guard is reached.
    std::set<size_t> reached;

    for (int32_t seed = 1; seed <= 50; ++seed) {
        for (const auto& swap : PlanAnyGuard(seed, pool, candidates, 1.0, nullptr).swaps)
            reached.insert(swap.candidate);
    }

    CHECK(reached.size() == candidates.size());
}

TEST_CASE("stander share: the same for a seed and scene, whatever the candidates' order") {
    const auto pool = Pool(8);
    const auto candidates = WalkersAndGuards(6, 6);
    const auto walkers = WalkerTable(pool, candidates);
    const std::vector<fr::TargetCandidate> reversed(candidates.rbegin(), candidates.rend());

    for (int32_t seed = 1; seed <= 20; ++seed) {
        const auto plan = PlanAnyGuard(seed, pool, candidates, 0.5, &walkers);
        CHECK(PlanAnyGuard(seed, pool, candidates, 0.5, &walkers).swaps == plan.swaps);

        const auto again = PlanAnyGuard(seed, pool, reversed, 0.5, &walkers);
        CHECK(Applied(pool, reversed, again) == Applied(pool, candidates, plan));
    }
}

TEST_CASE("stander share: a guard and a civilian the table lists as walkers, one from another brick, are walkers") {
    constexpr uint64_t kOtherBrick = 0x55;
    const auto pool = Pool(4);
    std::vector<fr::TargetCandidate> candidates;

    // Six walkers: three guards the table lists, three listed civilians of another brick.
    for (uint64_t i = 0; i < 3; ++i)
        candidates.push_back(Candidate(3001 + i, kGuard));

    for (uint64_t i = 0; i < 3; ++i) {
        auto walker = Candidate(4001 + i, kCivilian);
        walker.brickRid = kOtherBrick;
        candidates.push_back(walker);
    }

    // Six stationary guards: not in the table.
    for (uint64_t i = 0; i < 6; ++i)
        candidates.push_back(Candidate(5001 + i, kGuard));

    std::set<fr::Guid> walkers = PoolRepos(pool);

    for (size_t i = 0; i < 6; ++i)
        walkers.insert(*candidates[i].repo);

    const auto plan = PlanAnyGuard(1, pool, candidates, 0.25, &walkers);
    CHECK(plan.eligible == 12);
    CHECK(plan.eligibleWalkers == 6);
    CHECK(plan.eligibleGuards == 9);
    CHECK(plan.addedByTable == 3);

    // The one pick is an unlisted guard with chance 0.1: over 3000 loads mean 300, sd 16.4, so 5 sd either
    // side is (218, 382). A uniform draw over the 12 actors gives about 1500.
    constexpr int32_t kSeeds = 3000;
    size_t unlisted = 0;

    for (int32_t seed = 1; seed <= kSeeds; ++seed) {
        const auto swaps = PlanAnyGuard(seed, pool, candidates, 0.25, &walkers).swaps;
        REQUIRE(swaps.size() == 1);
        unlisted += swaps[0].candidate >= 6 ? 1 : 0;
    }

    CHECK(unlisted > 218);
    CHECK(unlisted < 382);
}

TEST_CASE("stander share: with any guard off, only listed walkers join and each is equally likely") {
    const auto pool = Pool(4);
    auto candidates = WalkersAndGuards(5, 3);      // 0-4: listed civilians; 5-7: unlisted guards
    candidates.push_back(Candidate(3001, kGuard)); // 8: a guard the table lists
    std::set<fr::Guid> walkers = WalkerTable(pool, candidates);
    walkers.insert(*candidates[8].repo);

    const auto plan = fr::PlanTargetSwaps(1, kScene, pool, candidates, 0.25, kMissionBrick, &walkers, false);
    CHECK(plan.moverTable);
    CHECK(plan.eligible == 6);
    CHECK(plan.eligibleWalkers == plan.eligible);
    CHECK(plan.eligibleGuards == 1);

    for (size_t i = 5; i < 8; ++i)
        CHECK(plan.verdicts[i] == fr::CandidateReject::GuardNotWalker);

    CHECK(plan.rejected.at(fr::CandidateReject::GuardNotWalker) == 3);

    // The first pick over many seeds: every walker, each about a sixth of the time.
    constexpr int32_t kSeeds = 3000;
    std::vector<size_t> firsts(candidates.size(), 0);

    for (int32_t seed = 1; seed <= kSeeds; ++seed) {
        const auto swaps =
            fr::PlanTargetSwaps(seed, kScene, pool, candidates, 0.25, kMissionBrick, &walkers, false).swaps;
        REQUIRE(swaps.size() == 1);
        ++firsts[swaps[0].candidate];
    }

    for (size_t i = 0; i < candidates.size(); ++i) {
        CAPTURE(i);

        if (i >= 5 && i < 8) {
            CHECK(firsts[i] == 0);
        }
        else {
            CHECK(firsts[i] > 400);
            CHECK(firsts[i] < 600);
        }
    }
}

TEST_CASE(
    "TargetPoolWalkers: good walkers and other walkers walk; a stopper's civilian stands, its guard is a stander") {
    // The scene's rows: a civilian and a guard of each tier.
    const fr::Guid stopperCivilian = Repo(1001);
    const fr::Guid stopperGuard = Repo(1002);
    const fr::Guid goodCivilian = Repo(1003);
    const fr::Guid goodGuard = Repo(1004);
    const fr::Guid moverCivilian = Repo(1005);
    const fr::Guid moverGuard = Repo(1006);
    const fr::Guid stopperInPool = Repo(2);
    const fr::Guid moverInPool = Repo(3);
    const std::map<fr::Guid, fr::MoverTier> tiers {
        {stopperCivilian, fr::MoverTier::Stopper}, {stopperGuard, fr::MoverTier::Stopper},
        {goodCivilian, fr::MoverTier::GoodWalker}, {goodGuard, fr::MoverTier::GoodWalker},
        {moverCivilian, fr::MoverTier::Walker},    {moverGuard, fr::MoverTier::Walker},
        {stopperInPool, fr::MoverTier::Stopper},   {moverInPool, fr::MoverTier::Walker},
    };
    const fr::TargetPoolWalkerSets walkers = fr::TargetPoolWalkers(tiers);
    CHECK(walkers.all == std::set<fr::Guid> {goodCivilian, goodGuard, moverCivilian, moverGuard, moverInPool});
    CHECK(walkers.good == std::set<fr::Guid> {goodCivilian, goodGuard});

    // Pool(4): a guard at 0, civilians at 1 (stopper), 2 (walker) and 3 (unlisted).
    auto pool = Pool(4);
    pool[1].repo = stopperInPool;
    pool[2].repo = moverInPool;
    const std::vector<fr::TargetCandidate> c {Candidate(1001), Candidate(1002, kGuard),
                                              Candidate(1003), Candidate(1004, kGuard),
                                              Candidate(1005), Candidate(1006, kGuard)};

    fr::TargetOrder drawn;
    const fr::TargetOrderDraw keep = [&](fr::TargetOrder& order) { drawn = order; };
    const auto plan = fr::PlanTargetSwapsWithDraw(keep, pool, c, 0.0, kMissionBrick, &walkers.all, true, nullptr, true,
                                                  nullptr, &walkers.good);

    using R = fr::CandidateReject;
    // The stopper civilian never joins the pool; the stopper guard does, through any guard.
    CHECK(plan.verdicts == std::vector<R> {R::StandingCivilian, R::None, R::None, R::None, R::None, R::None});
    CHECK(plan.eligible == 5);
    // Walkers: the good walkers and the other walkers; the stopper guard is on the stander side of the draw.
    CHECK(plan.eligibleWalkers == 4);
    CHECK(plan.eligibleGood == 2);
    CHECK(drawn.walkers == std::vector<size_t> {2, 3, 4, 5});
    CHECK(drawn.good == std::vector<size_t> {2, 3});
    // The stopper in the pool stands still: swapped first, like the unlisted civilian; the walker does not.
    CHECK(fr::IsStationaryEntry(pool[1], kMissionBrick, &walkers.all, true));
    CHECK_FALSE(fr::IsStationaryEntry(pool[2], kMissionBrick, &walkers.all, true));
    CHECK(drawn.stationary == std::vector<size_t> {1, 3});
    CHECK(plan.stationaryInPool == 2);
}

TEST_CASE("TargetPoolWalkers: with any guard off, a stopper guard of the pool's brick is not a walker") {
    const fr::Guid stopperGuard = Repo(1002);
    const fr::Guid stopperGuardInPool = Repo(1);
    const std::map<fr::Guid, fr::MoverTier> tiers {
        {Repo(1001), fr::MoverTier::GoodWalker},
        {stopperGuard, fr::MoverTier::Stopper},
        {stopperGuardInPool, fr::MoverTier::Stopper},
        {Repo(2), fr::MoverTier::GoodWalker},
        {Repo(3), fr::MoverTier::Walker},
        {Repo(4), fr::MoverTier::GoodWalker},
    };
    const fr::TargetPoolWalkerSets walkers = fr::TargetPoolWalkers(tiers);

    // Pool(4): entry 0 is a guard, here the stopper one.
    const auto pool = Pool(4);
    REQUIRE(pool[0].repo == stopperGuardInPool);
    const std::vector<fr::TargetCandidate> c {Candidate(1001), Candidate(1002, kGuard)};

    const auto off = fr::PlanTargetSwaps(1, kScene, pool, c, 0.25, kMissionBrick, &walkers.all, false);
    const auto on = fr::PlanTargetSwaps(1, kScene, pool, c, 0.25, kMissionBrick, &walkers.all, true);
    CHECK(off.verdicts[1] == fr::CandidateReject::GuardNotWalker);
    CHECK(on.verdicts[1] == fr::CandidateReject::None);
    CHECK(off.eligible == 1);
    CHECK(off.eligibleWalkers == on.eligibleWalkers);
    CHECK(off.eligibleWalkers == 1);

    // In the pool it stands still: swapped first with any guard off, like an unlisted civilian.
    CHECK(fr::IsStationaryEntry(pool[0], kMissionBrick, &walkers.all, false));
    CHECK_FALSE(fr::IsStationaryEntry(pool[0], kMissionBrick, &walkers.all, true));
    CHECK(off.stationaryInPool == 1);
    CHECK(on.stationaryInPool == 0);
}

TEST_CASE("TargetPoolWalkers: a stopper guard is drawn about as often as any stationary guard") {
    // One Walker-tier civilian and one stopper guard; every pool entry a good walker (none stationary), so a share of 1
    // in 4 makes exactly one swap: the draw's first pick.
    auto pool = Pool(4);
    std::map<fr::Guid, fr::MoverTier> tiers {{Repo(1001), fr::MoverTier::Walker}, {Repo(1002), fr::MoverTier::Stopper}};

    for (const auto& entry : pool)
        tiers[*entry.repo] = fr::MoverTier::GoodWalker;

    const fr::TargetPoolWalkerSets walkers = fr::TargetPoolWalkers(tiers);
    const std::vector<fr::TargetCandidate> c {Candidate(1001), Candidate(1002, kGuard)};

    constexpr int32_t kSeeds = 4000;
    size_t guardFirst = 0;

    for (int32_t seed = 1; seed <= kSeeds; ++seed) {
        const auto plan = fr::PlanTargetSwaps(seed, kScene, pool, c, 0.25, kMissionBrick, &walkers.all, true, nullptr,
                                              true, nullptr, &walkers.good);
        REQUIRE(plan.swaps.size() == 1);
        guardFirst += plan.swaps[0].candidate == 1 ? 1 : 0;
    }

    // kStanderSwapPercent of the picks, not half of them as a walker would get.
    const double share = static_cast<double>(guardFirst) / kSeeds;
    CHECK(share > 0.06);
    CHECK(share < 0.14);
}

TEST_CASE("Good walkers are drawn before the other walkers") {
    // 0-3: good walkers, 4-7: other walkers, 8-11: stationary guards (any guard).
    const auto pool = Pool(12);
    std::map<fr::Guid, fr::MoverTier> tiers;

    for (const auto& entry : pool)
        tiers[*entry.repo] = fr::MoverTier::GoodWalker;

    std::vector<fr::TargetCandidate> c;

    for (uint64_t i = 0; i < 4; ++i) {
        c.push_back(Candidate(1001 + i));
        tiers[Repo(1001 + i)] = fr::MoverTier::GoodWalker;
    }

    for (uint64_t i = 0; i < 4; ++i) {
        c.push_back(Candidate(2001 + i));
        tiers[Repo(2001 + i)] = fr::MoverTier::Walker;
    }

    for (uint64_t i = 0; i < 4; ++i)
        c.push_back(Candidate(3001 + i, kGuard));

    const fr::TargetPoolWalkerSets walkers = fr::TargetPoolWalkers(tiers);
    const auto tierOf = [](size_t candidate) { return candidate < 4 ? 0 : candidate < 8 ? 1 : 2; };
    size_t standers = 0;
    size_t picks = 0;

    for (int32_t seed = 1; seed <= 2000; ++seed) {
        CAPTURE(seed);
        // Every slot: twelve swaps.
        const auto plan = fr::PlanTargetSwaps(seed, kScene, pool, c, 1.0, kMissionBrick, &walkers.all, true, nullptr,
                                              true, nullptr, &walkers.good);
        REQUIRE(plan.swaps.size() == 12);
        CHECK(plan.eligibleGood == 4);
        CHECK(plan.eligibleWalkers == 8);

        // The draw itself: the walkers in the order taken are every good one, then the others.
        fr::TargetOrder order;
        const fr::TargetOrderDraw keep = [&](fr::TargetOrder& drawn) {
            fr::ShuffleTargetOrder(seed, kScene, drawn);
            order = drawn;
        };
        fr::PlanTargetSwapsWithDraw(keep, pool, c, 1.0, kMissionBrick, &walkers.all, true, nullptr, true, nullptr,
                                    &walkers.good);
        std::vector<int> walkerTiers;
        size_t standersTaken = 0;

        for (const size_t candidate : order.primary) {
            const int tier = tierOf(candidate);

            // While both last, a stander takes about 1 pick in 10.
            if (walkerTiers.size() < 8 && standersTaken < 4) {
                ++picks;
                standers += tier == 2 ? 1 : 0;
            }

            if (tier == 2)
                ++standersTaken;
            else
                walkerTiers.push_back(tier);
        }

        CHECK(walkerTiers == std::vector<int> {0, 0, 0, 0, 1, 1, 1, 1});
    }

    const double share = static_cast<double>(standers) / static_cast<double>(picks);
    CHECK(share > 0.07);
    CHECK(share < 0.13);
}

TEST_CASE("Good walkers first: with one swap, another walker is drawn only when no good one is left") {
    const auto pool = Pool(4);
    std::map<fr::Guid, fr::MoverTier> tiers;

    for (const auto& entry : pool)
        tiers[*entry.repo] = fr::MoverTier::GoodWalker;

    tiers[Repo(1001)] = fr::MoverTier::GoodWalker;
    tiers[Repo(1002)] = fr::MoverTier::Walker;
    tiers[Repo(1003)] = fr::MoverTier::Walker;
    const fr::TargetPoolWalkerSets walkers = fr::TargetPoolWalkers(tiers);
    const std::vector<fr::TargetCandidate> c {Candidate(1001), Candidate(1002), Candidate(1003)};

    for (int32_t seed = 1; seed <= 200; ++seed) {
        CAPTURE(seed);
        const auto plan = fr::PlanTargetSwaps(seed, kScene, pool, c, 0.25, kMissionBrick, &walkers.all, true, nullptr,
                                              true, nullptr, &walkers.good);
        REQUIRE(plan.swaps.size() == 1);
        CHECK(plan.swaps[0].candidate == 0);
    }

    // Without the good one, both other walkers are drawn, each about half the time.
    const std::vector<fr::TargetCandidate> others {Candidate(1002), Candidate(1003)};
    size_t first = 0;

    for (int32_t seed = 1; seed <= 2000; ++seed) {
        const auto plan = fr::PlanTargetSwaps(seed, kScene, pool, others, 0.25, kMissionBrick, &walkers.all, true,
                                              nullptr, true, nullptr, &walkers.good);
        REQUIRE(plan.swaps.size() == 1);
        first += plan.swaps[0].candidate == 0 ? 1 : 0;
    }

    CHECK(first > 850);
    CHECK(first < 1150);
}

TEST_CASE("TargetPoolWalkers on the recorded table: a stopper is not a walker, a Walker row and a takedown are") {
    // Paris: Bruce Idle walked 50 m early, then stood in a crowd all mission (a stopper row). A re-record may make
    // him a walker, a good walker or drop him: then pick another MoverTier::Stopper row here.
    constexpr const char* kCraps = "assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity";
    const auto paris = fr::SceneMovers(kCraps);
    REQUIRE(paris.has_value());
    const auto bruce = *fr::ParseGuid("1495eec0-764f-4646-a456-c2cf63d41d32");
    REQUIRE(paris->at(bruce) == fr::MoverTier::Stopper);
    const auto parisWalkers = fr::TargetPoolWalkers(*paris);
    CHECK_FALSE(parisWalkers.all.contains(bruce));

    auto pool = Pool(4);
    auto candidate = Candidate(1001);
    candidate.repo = bruce;
    const auto asCandidate = fr::PlanTargetSwaps(1, kCraps, pool, std::span(&candidate, 1), 1.0, kMissionBrick,
                                                 &parisWalkers.all, true, nullptr, true, nullptr, &parisWalkers.good);
    CHECK(asCandidate.verdicts[0] == fr::CandidateReject::StandingCivilian);
    pool[1].repo = bruce;
    CHECK(fr::IsStationaryEntry(pool[1], kMissionBrick, &parisWalkers.all, true));

    // Colorado: Mario Jarosz, a guard, paces a loop 8 m across all mission (stationary by the census's 10 m
    // diagonal, yet still walking at its end): a Walker row, so a walker, even with any guard off. A re-record may
    // make him a good walker, a stopper or drop him: then pick another MoverTier::Walker row here.
    constexpr const char* kSpades = "assembly:/_pro/scenes/missions/colorado_2/scene_bull_mild_spades.entity";
    const auto colorado = fr::SceneMovers(kSpades);
    REQUIRE(colorado.has_value());
    const auto mario = *fr::ParseGuid("d71ecc2a-feb1-41e6-a680-394ea9e8e8b8");
    REQUIRE(colorado->at(mario) == fr::MoverTier::Walker);
    const auto coloradoWalkers = fr::TargetPoolWalkers(*colorado);
    CHECK(coloradoWalkers.all.contains(mario));
    CHECK_FALSE(coloradoWalkers.good.contains(mario));
    auto guard = Candidate(1001, kGuard);
    guard.repo = mario;
    const auto asOtherWalker =
        fr::PlanTargetSwaps(1, kSpades, Pool(4), std::span(&guard, 1), 1.0, kMissionBrick, &coloradoWalkers.all, false,
                            nullptr, true, nullptr, &coloradoWalkers.good);
    CHECK(asOtherWalker.verdicts[0] == fr::CandidateReject::None);
    CHECK(asOtherWalker.eligibleWalkers == 1);
    CHECK(asOtherWalker.eligibleGood == 0);
    auto inPool = Pool(4);
    inPool[0].repo = mario;
    CHECK_FALSE(fr::IsStationaryEntry(inPool[0], kMissionBrick, &coloradoWalkers.all, false));

    // The Icon: Doroteo Milani was killed 8 s in, before he could move: a GoodWalker row all the same.
    const auto icon = fr::SceneMovers(fr::kIconScene);
    REQUIRE(icon.has_value());
    const auto doroteo = *fr::ParseGuid("7592b04e-4ba6-4559-a8d4-661a55e3f8a0");
    const auto iconWalkers = fr::TargetPoolWalkers(*icon);
    CHECK(iconWalkers.good.contains(doroteo));
    auto taken = Candidate(1001);
    taken.repo = doroteo;
    const auto asWalker = fr::PlanTargetSwaps(1, fr::kIconScene, Pool(4), std::span(&taken, 1), 1.0, kMissionBrick,
                                              &iconWalkers.all, false, nullptr, true, nullptr, &iconWalkers.good);
    CHECK(asWalker.verdicts[0] == fr::CandidateReject::None);
    CHECK(asWalker.eligibleWalkers == 1);
    CHECK(asWalker.eligibleGood == 1);
}

namespace {

constexpr uint64_t kStoryBrick = 0x55; // a brick no pool actor is in (a story or variant brick)

// A candidate of kStoryBrick.
fr::TargetCandidate StoryCandidate(uint64_t handle, int32_t kind) {
    auto c = Candidate(handle, kind);
    c.brickRid = kStoryBrick;
    return c;
}

// A scene's mover table as the swap passes it: the walkers (good walkers and others, the good ones apart) and every
// listed actor.
struct TableSets {
    fr::TargetPoolWalkerSets walkers;
    std::set<fr::Guid> listed;
};

// The rows given, plus every pool entry as a good walker (none stationary).
TableSets TableOf(std::span<const fr::PoolEntry> pool, std::map<fr::Guid, fr::MoverTier> tiers) {
    for (const auto& entry : pool)
        tiers[*entry.repo] = fr::MoverTier::GoodWalker;

    TableSets sets {fr::TargetPoolWalkers(tiers), {}};

    for (const auto& [repo, tier] : tiers)
        sets.listed.insert(repo);

    return sets;
}

// The plan and its canonical order, as the draw received it.
struct DrawnPlan {
    fr::TargetPoolPlan plan;
    fr::TargetOrder drawn;
};

DrawnPlan PlanWithTable(std::span<const fr::PoolEntry> pool, std::span<const fr::TargetCandidate> candidates,
                        const TableSets& table, bool anyGuard) {
    DrawnPlan out;
    const fr::TargetOrderDraw keep = [&](fr::TargetOrder& order) { out.drawn = order; };
    out.plan = fr::PlanTargetSwapsWithDraw(keep, pool, candidates, 0.25, kMissionBrick, &table.walkers.all, anyGuard,
                                           nullptr, true, &table.listed, &table.walkers.good);
    return out;
}

} // namespace

TEST_CASE("another brick: a guard the table lists as a stopper is a stander, only with any guard") {
    const auto pool = Pool(4);
    // 0-2: good walker civilians of the pool's brick; 3: a stopper guard of a story brick.
    const std::vector<fr::TargetCandidate> c {Candidate(1001), Candidate(1002), Candidate(1003),
                                              StoryCandidate(1004, kGuard)};
    const TableSets table = TableOf(pool, {{Repo(1001), fr::MoverTier::GoodWalker},
                                           {Repo(1002), fr::MoverTier::GoodWalker},
                                           {Repo(1003), fr::MoverTier::GoodWalker},
                                           {Repo(1004), fr::MoverTier::Stopper}});

    // Any guard on: vouched for by the table, a stander.
    const DrawnPlan on = PlanWithTable(pool, c, table, true);
    CHECK(on.plan.verdicts[3] == fr::CandidateReject::None);
    CHECK(on.plan.eligible == 4);
    CHECK(on.plan.eligibleWalkers == 3);
    CHECK(on.drawn.walkers == std::vector<size_t> {0, 1, 2});
    CHECK(on.plan.moverBricks == std::vector<uint64_t> {kStoryBrick});
    CHECK(on.plan.addedByTable == 1);
    CHECK(on.plan.addedWalkers == 0);

    // Any guard off: only walkers join, from any brick.
    const DrawnPlan off = PlanWithTable(pool, c, table, false);
    CHECK(off.plan.verdicts[3] == fr::CandidateReject::OtherBrick);
    CHECK(off.plan.eligible == 3);
    CHECK(off.plan.eligibleWalkers == 3);
    CHECK(off.drawn.walkers == std::vector<size_t> {0, 1, 2});
    CHECK(off.plan.moverBricks.empty());
    CHECK(off.plan.addedByTable == 0);

    // One swap per load: the guard is the first pick about 1 time in 10 (kStanderSwapPercent), not 1 in 4 as a
    // walker would be. Over 4000 loads the share's sd is 0.0047, so (0.06, 0.14) is over 8 sd either side.
    constexpr int32_t kSeeds = 4000;
    size_t guardFirst = 0;

    for (int32_t seed = 1; seed <= kSeeds; ++seed) {
        const auto plan = fr::PlanTargetSwaps(seed, kScene, pool, c, 0.25, kMissionBrick, &table.walkers.all, true,
                                              nullptr, true, &table.listed, &table.walkers.good);
        REQUIRE(plan.swaps.size() == 1);
        guardFirst += plan.swaps[0].candidate == 3 ? 1 : 0;
    }

    const double share = static_cast<double>(guardFirst) / kSeeds;
    CHECK(share > 0.06);
    CHECK(share < 0.14);
}

TEST_CASE("another brick: a civilian the table lists as a stopper is rejected") {
    const auto pool = Pool(4);
    const std::vector<fr::TargetCandidate> c {StoryCandidate(1001, kCivilian)};
    const TableSets table = TableOf(pool, {{Repo(1001), fr::MoverTier::Stopper}});

    const DrawnPlan got = PlanWithTable(pool, c, table, true);
    CHECK(got.plan.verdicts[0] == fr::CandidateReject::OtherBrick);
    CHECK(got.plan.eligible == 0);
    CHECK(got.plan.swaps.empty());
    CHECK(got.plan.moverBricks.empty());
    CHECK(got.plan.addedByTable == 0);
}

TEST_CASE("another brick: a guard or civilian the table lists as a Walker is a walker, even with any guard off") {
    const auto pool = Pool(4);
    const std::vector<fr::TargetCandidate> c {StoryCandidate(1001, kGuard), StoryCandidate(1002, kCivilian)};
    const TableSets table = TableOf(pool, {{Repo(1001), fr::MoverTier::Walker}, {Repo(1002), fr::MoverTier::Walker}});

    for (const bool anyGuard : {true, false}) {
        CAPTURE(anyGuard);
        const DrawnPlan got = PlanWithTable(pool, c, table, anyGuard);
        CHECK(got.plan.verdicts ==
              std::vector<fr::CandidateReject> {fr::CandidateReject::None, fr::CandidateReject::None});
        CHECK(got.plan.eligibleWalkers == 2);
        CHECK(got.plan.eligibleGood == 0);
        CHECK(got.drawn.walkers == std::vector<size_t> {0, 1});
        CHECK(got.plan.addedByTable == 2);
        CHECK(got.plan.addedWalkers == 2);
    }
}

TEST_CASE("another brick: a guard the table lists as a good walker is a walker") {
    const auto pool = Pool(4);
    const std::vector<fr::TargetCandidate> c {StoryCandidate(1001, kGuard)};
    const TableSets table = TableOf(pool, {{Repo(1001), fr::MoverTier::GoodWalker}});

    const DrawnPlan got = PlanWithTable(pool, c, table, true);
    CHECK(got.plan.verdicts[0] == fr::CandidateReject::None);
    CHECK(got.plan.eligibleWalkers == 1);
    CHECK(got.drawn.walkers == std::vector<size_t> {0});
    CHECK(got.plan.addedByTable == 1);
    CHECK(got.plan.addedWalkers == 1);
    REQUIRE(got.plan.swaps.size() == 1);
    CHECK(got.plan.swaps[0].candidate == 0);
}

TEST_CASE("another brick: a guard the table does not list is rejected, even with any guard") {
    const auto pool = Pool(4);
    // 0: unlisted guard of a story brick; 1: an unlisted guard of the pool's brick, who any guard lets in.
    const std::vector<fr::TargetCandidate> c {StoryCandidate(1001, kGuard), Candidate(1002, kGuard)};
    const TableSets table = TableOf(pool, {});

    const DrawnPlan got = PlanWithTable(pool, c, table, true);
    CHECK(got.plan.verdicts[0] == fr::CandidateReject::OtherBrick);
    CHECK(got.plan.verdicts[1] == fr::CandidateReject::None);
    CHECK(got.plan.moverBricks.empty());
    CHECK(got.plan.addedByTable == 0);
    REQUIRE(got.plan.swaps.size() == 1);
    CHECK(got.plan.swaps[0].candidate == 1);
}

// --- Target decisions (TargetDecisions.inc): people the user prefers or declines ---

namespace {

// The variants the scene has a mover table for, the normal map ("") among them.
std::vector<std::string_view> RecordedVariants(std::string_view scene) {
    std::vector<std::string_view> names {""};

    for (const fr::VariantOption* option : fr::AllVariantOptions())
        names.push_back(option->name);

    for (const fr::FullVariant* full : fr::FullVariants())
        names.push_back(full->key);

    std::erase_if(names, [&](std::string_view name) { return !fr::SceneMovers(scene, name); });
    return names;
}

// tiers as kScene's recorded table, with candidate preferred by hand.
std::map<fr::Guid, fr::MoverTier> WithPreferred(std::map<fr::Guid, fr::MoverTier> tiers, uint64_t candidate) {
    const std::string repo = fr::FormatGuid(Repo(candidate));
    const fr::TargetDecisionRow row {kScene, repo, "preferred", fr::TargetDecision::Prefer};
    const std::pair<std::string, std::string> normalMap {kScene, ""};
    fr::MoverTables tables {{normalMap, std::move(tiers)}};
    fr::ApplyTargetDecisions(tables, std::span(&row, 1));
    return tables.at(normalMap);
}

fr::TargetPoolPlan PlanWithExclusions(std::span<const fr::PoolEntry> pool,
                                      std::span<const fr::TargetCandidate> candidates, const TableSets& table,
                                      double share, const std::set<fr::Guid>& excluded) {
    return fr::PlanTargetSwaps(1, kScene, pool, candidates, share, kMissionBrick, &table.walkers.all, true, &excluded,
                               true, &table.listed, &table.walkers.good);
}

} // namespace

TEST_CASE("ApplyTargetDecisions: a preferred person is a good walker in every table of the scene, and only there") {
    using T = fr::MoverTier;
    fr::MoverTables tables {
        {{"assembly:/a.entity", ""}, {{Repo(1), T::Stopper}, {Repo(2), T::Walker}, {Repo(9), T::Stopper}}},
        {{"assembly:/a.entity", "the_drop"}, {{Repo(2), T::GoodWalker}, {Repo(9), T::Walker}}},
        {{"assembly:/b.entity", ""}, {{Repo(1), T::Stopper}}},
    };
    const std::string one = fr::FormatGuid(Repo(1));
    const std::string two = fr::FormatGuid(Repo(2));
    const std::string three = fr::FormatGuid(Repo(3));
    const fr::TargetDecisionRow rows[] = {
        {"assembly:/a.entity", one, "a stopper, or not listed", fr::TargetDecision::Prefer},
        {"ASSEMBLY:/A.entity", two, "a walker, or good already", fr::TargetDecision::Prefer},
        {"assembly:/a.entity", three, "listed nowhere", fr::TargetDecision::Prefer},
        {"assembly:/unrecorded.entity", one, "in a scene without a table", fr::TargetDecision::Prefer},
    };
    fr::ApplyTargetDecisions(tables, rows);

    const fr::MoverTables expected {
        {{"assembly:/a.entity", ""},
         {{Repo(1), T::GoodWalker}, {Repo(2), T::GoodWalker}, {Repo(3), T::GoodWalker}, {Repo(9), T::Stopper}}},
        {{"assembly:/a.entity", "the_drop"},
         {{Repo(1), T::GoodWalker}, {Repo(2), T::GoodWalker}, {Repo(3), T::GoodWalker}, {Repo(9), T::Walker}}},
        {{"assembly:/b.entity", ""}, {{Repo(1), T::Stopper}}},
    };
    CHECK(tables == expected);
}

TEST_CASE("ApplyTargetDecisions: declined people and malformed ids change nothing") {
    using T = fr::MoverTier;
    const fr::MoverTables before {
        {{"assembly:/a.entity", ""}, {{Repo(1), T::Stopper}, {Repo(2), T::GoodWalker}}},
    };
    const std::string one = fr::FormatGuid(Repo(1));
    const std::string two = fr::FormatGuid(Repo(2));
    const std::string three = fr::FormatGuid(Repo(3));
    const std::string empty = fr::FormatGuid(fr::Guid {});
    const fr::TargetDecisionRow rows[] = {
        {"assembly:/a.entity", one, "a stopper", fr::TargetDecision::Decline},
        {"assembly:/a.entity", two, "a good walker", fr::TargetDecision::Decline},
        {"assembly:/a.entity", three, "not listed", fr::TargetDecision::Decline},
        {"assembly:/a.entity", "not-an-id", "malformed", fr::TargetDecision::Prefer},
        {"assembly:/a.entity", empty, "empty", fr::TargetDecision::Prefer},
    };
    auto tables = before;
    fr::ApplyTargetDecisions(tables, rows);
    CHECK(tables == before);
}

namespace {

struct RecordedRow {
    const char* scene;
    const char* repo;
    fr::MoverTier tier;
    const char* variant {""};
};

using fr::MoverTier;
constexpr RecordedRow kRecordedRows[] = {
#include "MoverTable.inc"
};

// The person's tier in the recordings alone, before any decision.
std::optional<fr::MoverTier> RecordedTier(std::string_view scene, std::string_view variant, const fr::Guid& repo) {
    std::optional<fr::MoverTier> tier;

    for (const RecordedRow& row : kRecordedRows) {
        if (row.variant == variant && fr::ToLower(row.scene) == fr::ToLower(scene) && fr::ParseGuid(row.repo) == repo)
            tier = tier ? std::max(*tier, row.tier) : row.tier;
    }

    return tier;
}

// Three tables of one scene, with Repo(1) a stopper, a walker and not listed, once row is applied to them.
fr::MoverTables WithLimit(fr::MapVersions versions) {
    using T = fr::MoverTier;
    const std::string repo = fr::FormatGuid(Repo(1));
    const fr::TargetDecisionRow row {"assembly:/a.entity", repo, "limited", fr::TargetDecision::Prefer, versions};
    fr::MoverTables tables {
        {{"assembly:/a.entity", ""}, {{Repo(1), T::Stopper}, {Repo(9), T::Stopper}}},
        {{"assembly:/a.entity", "the_drop"}, {{Repo(1), T::Walker}, {Repo(9), T::Stopper}}},
        {{"assembly:/a.entity", "the_rage"}, {{Repo(9), T::Stopper}}},
    };
    fr::ApplyTargetDecisions(tables, std::span(&row, 1));
    return tables;
}

// Repo(1)'s tier on the normal map, on the_drop and on the_rage. Fails when anyone else changed.
std::vector<std::optional<fr::MoverTier>> LimitedTiers(fr::MapVersions versions) {
    std::vector<std::optional<fr::MoverTier>> tiers;

    for (const auto& [key, movers] : WithLimit(versions)) {
        const auto it = movers.find(Repo(1));
        tiers.push_back(it == movers.end() ? std::nullopt : std::optional(it->second));
        CHECK(movers.at(Repo(9)) == fr::MoverTier::Stopper);
        CHECK(movers.size() == (it == movers.end() ? 1 : 2));
    }

    return tiers;
}

} // namespace

TEST_CASE("ApplyTargetDecisions: a row for named versions leaves every other table as recorded") {
    using T = fr::MoverTier;
    using Tiers = std::vector<std::optional<T>>;
    CHECK(LimitedTiers(fr::OnlyIn("the_rage")) == Tiers {T::Stopper, T::Walker, T::GoodWalker});
    CHECK(LimitedTiers(fr::OnlyIn("the_drop", "the_rage")) == Tiers {T::Stopper, T::GoodWalker, T::GoodWalker});
    CHECK(LimitedTiers(fr::OnlyIn(fr::kNormalMap)) == Tiers {T::GoodWalker, T::Walker, std::nullopt});
}

TEST_CASE("ApplyTargetDecisions: a row for all but the named versions leaves those as recorded") {
    using T = fr::MoverTier;
    using Tiers = std::vector<std::optional<T>>;
    CHECK(LimitedTiers(fr::NotIn("the_drop")) == Tiers {T::GoodWalker, T::Walker, T::GoodWalker});
    CHECK(LimitedTiers(fr::NotIn("the_rage")) == Tiers {T::GoodWalker, T::GoodWalker, std::nullopt});
    CHECK(LimitedTiers(fr::NotIn(fr::kNormalMap)) == Tiers {T::Stopper, T::GoodWalker, T::GoodWalker});
}

TEST_CASE("MapVersions: a limit can name all but one version of the map with the most") {
    constexpr auto kLimit = fr::OnlyIn("a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l");
    CHECK(kLimit.Include("l"));
    CHECK_FALSE(kLimit.Include("m"));
    CHECK_FALSE(kLimit.Include(""));
}

TEST_CASE("TargetDecisions: every row has a name, a valid id and a recorded scene, once") {
    std::set<std::pair<std::string, fr::Guid>> seen;

    for (const fr::TargetDecisionRow& row : fr::TargetDecisions()) {
        CAPTURE(row.scene);
        CAPTURE(row.repo);
        CAPTURE(row.name);
        CHECK_FALSE(row.name.empty());
        // No table: a typo in the scene, or a scene nobody has recorded yet (record it first).
        CHECK_FALSE(RecordedVariants(row.scene).empty());
        const auto repo = fr::ParseGuid(row.repo);
        REQUIRE(repo.has_value());
        CHECK_FALSE(repo->IsEmpty());
        CHECK(seen.emplace(fr::ToLower(row.scene), *repo).second);
    }

    CHECK_FALSE(seen.empty());
}

TEST_CASE("TargetDecisions: a limit names versions with a table of their own, on preferred people only") {
    for (const fr::TargetDecisionRow& row : fr::TargetDecisions()) {
        CAPTURE(row.scene);
        CAPTURE(row.name);

        for (const std::string_view version : row.versions.named) {
            if (version.empty())
                continue;

            CAPTURE(version);
            CHECK(row.decision == fr::TargetDecision::Prefer);
            // No table: a typo, or a variant that uses another version's rows, so the limit would do nothing.
            CHECK(fr::SceneMovers(row.scene, version == fr::kNormalMap ? std::string_view() : version).has_value());
        }
    }
}

TEST_CASE("TargetDecisions: every preferred person is a good walker on each version their row covers") {
    for (const fr::TargetDecisionRow& row : fr::TargetDecisions()) {
        if (row.decision != fr::TargetDecision::Prefer)
            continue;

        CAPTURE(row.scene);
        CAPTURE(row.name);
        const auto parsed = fr::ParseGuid(row.repo);
        REQUIRE(parsed.has_value());
        const fr::Guid repo = *parsed;
        size_t covered = 0;

        for (const std::string_view variant : RecordedVariants(row.scene)) {
            if (!row.versions.Include(variant))
                continue;

            CAPTURE(variant);
            ++covered;
            CHECK(fr::KnownMovers(row.scene, fr::MoverTier::GoodWalker, variant)->contains(repo));

            // A variant nobody has recorded, on the normal map or as a layer on this one.
            const std::string_view loaded[] = {"unrecorded", variant};
            const auto choice = fr::ChooseMoverTable(row.scene, loaded);
            const auto good = fr::KnownMovers(row.scene, fr::MoverTier::GoodWalker, choice.variant);
            REQUIRE(good.has_value());
            CHECK(good->contains(repo));
        }

        CHECK(covered > 0);
    }
}

TEST_CASE("TargetDecisions: a version a limit leaves out keeps what the recordings say about the person") {
    size_t leftOut = 0;

    for (const fr::TargetDecisionRow& row : fr::TargetDecisions()) {
        if (row.decision != fr::TargetDecision::Prefer)
            continue;

        const auto repo = fr::ParseGuid(row.repo);
        REQUIRE(repo.has_value());

        for (const std::string_view variant : RecordedVariants(row.scene)) {
            if (row.versions.Include(variant))
                continue;

            CAPTURE(row.name);
            CAPTURE(variant);
            ++leftOut;
            // Loaded with a variant nobody has recorded, which falls back to this one's rows.
            const std::string_view loaded[] = {"unrecorded", variant};
            const auto movers = fr::SceneMovers(row.scene, fr::ChooseMoverTable(row.scene, loaded).variant);
            REQUIRE(movers.has_value());
            const auto it = movers->find(*repo);
            CHECK((it == movers->end() ? std::nullopt : std::optional(it->second)) ==
                  RecordedTier(row.scene, variant, *repo));
        }
    }

    CHECK(leftOut > 0);
}

TEST_CASE("a preferred civilian of a pool brick joins as a good walker, ahead of the other walkers") {
    const auto pool = Pool(4);
    // 0: stands in the recordings; 1 and 2: other walkers.
    const std::vector<fr::TargetCandidate> c {Candidate(1001), Candidate(1002), Candidate(1003)};
    const std::map<fr::Guid, fr::MoverTier> recorded {{Repo(1002), fr::MoverTier::Walker},
                                                      {Repo(1003), fr::MoverTier::Walker}};

    const auto before = PlanWithExclusions(pool, c, TableOf(pool, recorded), 0.25, {});
    CHECK(before.verdicts[0] == fr::CandidateReject::StandingCivilian);

    const auto after = PlanWithExclusions(pool, c, TableOf(pool, WithPreferred(recorded, 1001)), 0.25, {});
    CHECK(after.verdicts[0] == fr::CandidateReject::None);
    CHECK(after.eligibleWalkers == 3);
    CHECK(after.eligibleGood == 1);
    REQUIRE(after.swaps.size() == 1);
    CHECK(after.swaps[0].candidate == 0);
}

TEST_CASE("a preferred person who may never be a target stays excluded") {
    const auto pool = Pool(4);
    const std::vector<fr::TargetCandidate> c {Candidate(1001), Candidate(1002)};
    const auto table = TableOf(pool, WithPreferred({{Repo(1002), fr::MoverTier::Walker}}, 1001));

    const auto plan = PlanWithExclusions(pool, c, table, 1.0, {Repo(1001)});
    CHECK(plan.verdicts[0] == fr::CandidateReject::Excluded);
    CHECK(plan.eligibleGood == 0);
    REQUIRE(plan.swaps.size() == 1);
    CHECK(plan.swaps[0].candidate == 1);
}

TEST_CASE("a preferred person who is not in the level changes nothing in the plan") {
    const auto pool = Pool(8);
    const auto c = Candidates(12);
    const std::map<fr::Guid, fr::MoverTier> recorded {{*c[1].repo, fr::MoverTier::GoodWalker},
                                                      {*c[2].repo, fr::MoverTier::Walker},
                                                      {*c[4].repo, fr::MoverTier::Stopper}};

    const auto before = PlanWithExclusions(pool, c, TableOf(pool, recorded), 0.5, {});
    const auto after = PlanWithExclusions(pool, c, TableOf(pool, WithPreferred(recorded, 5005)), 0.5, {});
    REQUIRE_FALSE(before.swaps.empty());
    CHECK(after.swaps == before.swaps);
    CHECK(after.verdicts == before.verdicts);
    CHECK(after.eligibleWalkers == before.eligibleWalkers);
    CHECK(after.eligibleGood == before.eligibleGood);
    CHECK(after.drops == before.drops);
    CHECK(after.length == before.length);
}

TEST_CASE("KnownTargetPoolHelper: a known mission brick has a helper; other bricks have none") {
    CHECK(fr::KnownTargetPoolHelper(0x0085023077F99752).has_value()); // Mumbai's mission_mild_ludo.brick
    CHECK_FALSE(fr::KnownTargetPoolHelper(0));
    CHECK_FALSE(fr::KnownTargetPoolHelper(0x00ABCDEF01234567));
}
