#include "CashGain.h"
#include "doctest.h"

#include <optional>

namespace {

void CheckGain(const std::optional<fr::CashGain>& gain, int32_t before, int32_t after, bool last = false) {
    REQUIRE(gain.has_value());
    CHECK(gain->before == before);
    CHECK(gain->after == after);
    CHECK(gain->last == last);
}

} // namespace

TEST_CASE("cash gain: the first read is the baseline") {
    fr::CashGainTracker s_Tracker(10);
    CHECK_FALSE(s_Tracker.Update(1000).has_value());
    CheckGain(s_Tracker.Update(16150), 1000, 16150);
}

TEST_CASE("cash gain: a baseline of 0 counts") {
    fr::CashGainTracker s_Tracker(10);
    CHECK_FALSE(s_Tracker.Update(0).has_value());
    CheckGain(s_Tracker.Update(500), 0, 500);
}

TEST_CASE("cash gain: each rise counts from the last read, and the same value gives nothing") {
    fr::CashGainTracker s_Tracker(10);
    s_Tracker.Update(1000);
    CheckGain(s_Tracker.Update(1200), 1000, 1200);
    CHECK_FALSE(s_Tracker.Update(1200).has_value());
    CheckGain(s_Tracker.Update(1201), 1200, 1201);
}

TEST_CASE("cash gain: a drop gives nothing, and the next rise counts from it") {
    fr::CashGainTracker s_Tracker(10);
    s_Tracker.Update(5000);
    CHECK_FALSE(s_Tracker.Update(2000).has_value());
    // Still below the first read.
    CheckGain(s_Tracker.Update(3000), 2000, 3000);
}

TEST_CASE("cash gain: only rises count toward the limit, and none is reported after the last") {
    fr::CashGainTracker s_Tracker(2);
    s_Tracker.Update(100);
    CheckGain(s_Tracker.Update(200), 100, 200);
    CHECK_FALSE(s_Tracker.Update(200).has_value());
    CHECK_FALSE(s_Tracker.Update(50).has_value());
    CheckGain(s_Tracker.Update(60), 50, 60, true);
    CHECK_FALSE(s_Tracker.Update(70).has_value());
    CHECK_FALSE(s_Tracker.Update(80).has_value());
}
