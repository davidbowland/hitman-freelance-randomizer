#include "doctest.h"

#include "TimedRoll.h"

#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <string_view>

namespace {

constexpr std::string_view kScene = "assembly:/missions/scene_one.entity";

// How many of 1,000 seeds roll differently.
template <class A, class B>
int Differences(A a, B b) {
    int count = 0;

    for (int32_t seed = 0; seed < 1000; ++seed)
        count += a(seed) != b(seed);

    return count;
}

} // namespace

TEST_CASE("timed roll: every whole second from -amount to +amount, equally often") {
    constexpr int kRolls = 70000;
    std::map<int, int> counts;

    for (int32_t seed = 0; seed < kRolls; ++seed)
        ++counts[fr::RollTimedOffset(seed, kScene, 119, 3)];

    REQUIRE(counts.size() == 7);
    CHECK(counts.begin()->first == -3);
    CHECK(counts.rbegin()->first == 3);

    // 10,000 each; the standard deviation is about 93.
    for (const auto& [offset, count] : counts) {
        CAPTURE(offset);
        CHECK(count > 9500);
        CHECK(count < 10500);
    }
}

TEST_CASE("timed roll: the same mission keeps its roll, in any case of its scene") {
    const auto roll = [](std::string_view scene) {
        return [scene](int32_t seed) { return fr::RollTimedOffset(seed, scene, 117, 30); };
    };
    CHECK(Differences(roll(kScene), roll("ASSEMBLY:/Missions/scene_ONE.entity")) == 0);
    CHECK(Differences(roll(kScene), roll("assembly:/missions/scene_two.entity")) > 900);
}

TEST_CASE("timed roll: each objective and seed rolls its own") {
    const auto roll = [](int objective, int32_t shift) {
        return [=](int32_t seed) { return fr::RollTimedOffset(seed + shift, kScene, objective, 30); };
    };
    CHECK(Differences(roll(117, 0), roll(118, 0)) > 900);
    CHECK(Differences(roll(119, 0), roll(119, 5000)) > 900);
}

TEST_CASE("timed roll: no amount, no change") {
    for (const int amount : {0, -30, std::numeric_limits<int>::min()})
        CHECK(fr::RollTimedOffset(7, kScene, 119, amount) == 0);
}
