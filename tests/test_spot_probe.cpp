#include "doctest.h"

#include "SpotProbe.h"

#include <vector>

TEST_CASE("StandStill reports once per stop, after the still time") {
    fr::StandStill still;
    double t = 0.0;
    const auto feed = [&](fr::SpotPoint p) {
        const bool fired = still.Update(t, p);
        t += fr::kSpotSampleEvery;
        return fired;
    };

    // Walking: every sample 2 m from the last.
    for (int i = 0; i < 20; ++i)
        CHECK_FALSE(feed({static_cast<float>(2 * i), 0, 0}));

    // Stopping at (100, 0, 0) with small sway: fires once, kSpotStillSeconds after the stop.
    int fired = 0;
    double firedAt = -1.0;
    const double stopAt = t;

    for (int i = 0; i < 40; ++i) {
        const double now = t;

        if (feed({100.0f + (i % 2 ? 0.3f : -0.3f), 0.2f, 0})) {
            ++fired;
            firedAt = now;
        }
    }

    CHECK(fired == 1);
    CHECK(firedAt - stopAt == doctest::Approx(fr::kSpotStillSeconds));
    REQUIRE(still.Reported());
    CHECK(still.Reported()->x == doctest::Approx(99.7f));
    CHECK(still.StillFor() >= fr::kSpotStillSeconds);

    // A step within the re-arm distance and a new stop there: no second report.
    for (int i = 0; i < 40; ++i)
        CHECK_FALSE(feed({102.0f, 0, 0}));

    // Leaving and stopping elsewhere: a second report.
    fired = 0;

    for (int i = 0; i < 40; ++i)
        fired += feed({120.0f, 5.0f, 1.0f}) ? 1 : 0;

    CHECK(fired == 1);
    CHECK(still.Reported()->x == doctest::Approx(120.0f));

    still.Reset();
    CHECK_FALSE(still.Reported());
}

TEST_CASE("StandStill: a drift past the radius restarts the stop") {
    fr::StandStill still;
    double t = 0.0;
    bool fired = false;

    // 0.2 m per sample: past 1 m after 6 samples (3 s), so no 8 s stop ever forms.
    for (int i = 0; i < 100; ++i) {
        fired = still.Update(t, {0.2f * static_cast<float>(i), 0, 0}) || fired;
        t += fr::kSpotSampleEvery;
    }

    CHECK_FALSE(fired);
}
