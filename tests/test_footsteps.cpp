#include "doctest.h"

#include "Dials.h"
#include "Footsteps.h"
#include "ParamNames.h"

#include <algorithm>
#include <limits>
#include <set>
#include <string_view>

namespace {

constexpr const char* kScene = "assembly:/_pro/scenes/missions/ancestral/scene_ancestral_mild_bridge.entity";

int32_t P(std::string_view name) {
    return *fr::ParamFromName(name);
}

} // namespace

TEST_CASE("footstep_gaits: the default config, the indexes and the dials agree") {
    const auto gaits = fr::FootstepGaits();
    const fr::FootstepConfig cfg = fr::DefaultFootstepConfig();

    for (size_t i = 0; i < gaits.size(); ++i) {
        CHECK(fr::FootstepGaitIndex(gaits[i].param) == static_cast<int>(i));
        CHECK(cfg.enabled[i] == gaits[i].defaultOn);
        CHECK(cfg.range[i] == gaits[i].defaultRange);
        // Every gait is an AI dial too, harder in the same direction.
        const fr::DialSpec* dial = fr::FindDial(gaits[i].param);
        REQUIRE(dial != nullptr);
        CHECK(dial->dir == fr::kFootstepRollDir);
    }

    // Vegetation variants and other parameters are not gaits.
    CHECK(fr::FootstepGaitIndex(P("EDP_HearRangeFootstepVegetationLVARun")) == -1);
    CHECK(fr::FootstepGaitIndex(P("EDP_HearRangeGunShot")) == -1);
}

TEST_CASE("footstep_sanitize_ranges") {
    fr::FootstepConfig cfg = fr::DefaultFootstepConfig();
    cfg.range[0] = std::numeric_limits<double>::quiet_NaN();
    cfg.range[1] = 0.0;
    cfg.range[2] = -3.0;
    cfg.range[3] = std::numeric_limits<double>::infinity();
    cfg.range[4] = 7.5;
    const fr::FootstepConfig out = fr::SanitizeFootstepConfig(cfg);
    const auto gaits = fr::FootstepGaits();
    // Not finite or not positive: the gait's default range.
    for (size_t i = 0; i < 4; ++i)
        CHECK(out.range[i] == gaits[i].defaultRange);
    CHECK(out.range[4] == 7.5);
    CHECK(out.range[5] == cfg.range[5]);
}

TEST_CASE("footstep_decisions") {
    const fr::RollConfig roll = fr::kDefaultFootstepRoll;
    const std::set<int32_t> none;
    const int32_t run = P("EDP_HearRangeFootstepRun");
    const int32_t crouch = P("EDP_HearRangeFootstepCrouchWalk");
    fr::FootstepConfig cfg = fr::DefaultFootstepConfig();

    SUBCASE("enabled gait rolls the dial on the configured base") {
        const fr::FootstepDecision d = fr::DecideFootstep(1234, kScene, run, cfg, none);
        CHECK(d.skip == fr::FootstepSkip::None);
        CHECK(d.base == 18.0);
        CHECK(d.rolled);
        // The same multiplier as the AI dial roll for this parameter.
        CHECK(d.multiplier == fr::RollMultiplier(1234, kScene, run, +1, roll).multiplier);
        CHECK(d.value == doctest::Approx(18.0 * d.multiplier));
        CHECK(d.multiplier >= roll.clampMin);
        CHECK(d.multiplier <= roll.clampMax);
    }

    SUBCASE("configured base") {
        cfg.range[2] = 30.0;
        const fr::FootstepDecision d = fr::DecideFootstep(1234, kScene, run, cfg, none);
        CHECK(d.base == 30.0);
        CHECK(d.value == doctest::Approx(30.0 * d.multiplier));
    }

    SUBCASE("crouched gaits are off by default") {
        CHECK(fr::DecideFootstep(1234, kScene, crouch, cfg, none).skip == fr::FootstepSkip::GaitOff);
        cfg.enabled[3] = true;
        const fr::FootstepDecision d = fr::DecideFootstep(1234, kScene, crouch, cfg, none);
        CHECK(d.skip == fr::FootstepSkip::None);
        CHECK(d.base == 4.0);
    }

    SUBCASE("master switch") {
        cfg.on = false;
        CHECK(fr::DecideFootstep(1234, kScene, run, cfg, none).skip == fr::FootstepSkip::SwitchOff);
    }

    SUBCASE("off list writes the base unrolled") {
        const fr::FootstepDecision d = fr::DecideFootstep(1234, kScene, run, cfg, {run});
        CHECK(d.skip == fr::FootstepSkip::None);
        CHECK_FALSE(d.rolled);
        CHECK(d.multiplier == 1.0);
        CHECK(d.value == 18.0);
    }

    SUBCASE("a range too small for the game's float32 is written unrolled") {
        cfg.range[2] = 1e-60;
        const fr::FootstepDecision d = fr::DecideFootstep(1234, kScene, run, cfg, none);
        CHECK(d.skip == fr::FootstepSkip::None);
        CHECK_FALSE(d.rolled);
        CHECK(d.multiplier == 1.0);
        CHECK(d.value == 1e-60);
    }

    SUBCASE("not a gait") {
        CHECK(fr::DecideFootstep(1234, kScene, P("EDP_HearRangeFootstepVegetationLVAWalk"), cfg, none).skip ==
              fr::FootstepSkip::NotFootstep);
        CHECK(fr::DecideFootstep(1234, kScene, P("EDP_HearRangeGunShot"), cfg, none).skip ==
              fr::FootstepSkip::NotFootstep);
    }

    SUBCASE("rerolls per mission") {
        const double a = fr::DecideFootstep(1234, kScene, run, cfg, none).multiplier;
        const double b = fr::DecideFootstep(1234, "assembly:/_pro/scenes/other.entity", run, cfg, none).multiplier;
        const double c = fr::DecideFootstep(99, kScene, run, cfg, none).multiplier;
        CHECK(a != b);
        CHECK(a != c);
    }
}

TEST_CASE("footstep_vary") {
    fr::FootstepConfig cfg = fr::DefaultFootstepConfig();
    cfg.enabled.fill(true);
    cfg.range = {11.0, 5.5, 21.0, 3.25, 1.5, 9.0};
    const std::set<int32_t> none;
    const auto gaits = fr::FootstepGaits();

    SUBCASE("off: every seed gets exactly the configured ranges") {
        cfg.vary = false;

        for (const int32_t seed : {1, 7, -5}) {
            for (size_t i = 0; i < gaits.size(); ++i) {
                CAPTURE(seed);
                CAPTURE(gaits[i].key);
                const fr::FootstepDecision d = fr::DecideFootstep(seed, kScene, gaits[i].param, cfg, none);
                CHECK(d.skip == fr::FootstepSkip::None);
                CHECK(d.value == cfg.range[i]);
                CHECK(d.multiplier == 1.0);
                CHECK_FALSE(d.rolled);
            }
        }

        // A gait that is off stays off, and an invalid range still falls back.
        cfg.enabled[2] = false;
        cfg.range[0] = -1.0;
        CHECK(fr::DecideFootstep(1, kScene, gaits[2].param, cfg, none).skip == fr::FootstepSkip::GaitOff);
        CHECK(fr::DecideFootstep(1, kScene, gaits[0].param, cfg, none).value == gaits[0].defaultRange);
    }

    SUBCASE("on: the golden rolls") {
        struct Golden {
            int32_t seed;
            double multiplier[fr::kFootstepGaits];
        };
        constexpr Golden kGolden[] = {
            {1, {1.05517569028, 0.980785582086, 0.875084020887, 1.03824386169, 0.933788630009, 1.04961179341}},
            {7, {0.861447177667, 0.839847200686, 0.896259028562, 1.07079297053, 1.05761218385, 1.17231793782}},
            {-5, {1.09603824614, 1.03512205976, 0.917585981451, 0.854690846146, 0.909900600977, 1.00320922884}},
        };

        for (const Golden& golden : kGolden) {
            for (size_t i = 0; i < gaits.size(); ++i) {
                CAPTURE(golden.seed);
                CAPTURE(gaits[i].key);
                const fr::FootstepDecision d = fr::DecideFootstep(golden.seed, kScene, gaits[i].param, cfg, none);
                CHECK(d.rolled);
                CHECK(d.multiplier == doctest::Approx(golden.multiplier[i]).epsilon(1e-9));
                CHECK(d.value == doctest::Approx(cfg.range[i] * golden.multiplier[i]).epsilon(1e-9));
            }
        }
    }
}

TEST_CASE("footstep_skip_names") {
    CHECK(std::string_view(fr::FootstepSkipName(fr::FootstepSkip::None)) == "written");
    CHECK(std::string_view(fr::FootstepSkipName(fr::FootstepSkip::GaitOff)) == "gait off");
    CHECK(std::string_view(fr::FootstepSkipName(fr::FootstepSkip::SwitchOff)) == "footsteps = false");
    CHECK(std::string_view(fr::FootstepSkipName(fr::FootstepSkip::NotFootstep)) == "not a footstep gait");
}

TEST_CASE("footstep_own_roll") {
    const fr::FootstepConfig def = fr::DefaultFootstepConfig();
    const std::set<int32_t> none;
    const int32_t run = P("EDP_HearRangeFootstepRun");

    // Every mission's run range stays within 0.7 to 1.4 x 18 m, never the general dial's x0.4 to x3.
    double lo = 1e9, hi = 0.0;
    for (int32_t seed = 0; seed < 2000; ++seed) {
        const fr::FootstepDecision d = fr::DecideFootstep(seed, kScene, run, def, none);
        REQUIRE(d.skip == fr::FootstepSkip::None);
        CHECK(d.multiplier >= 0.7);
        CHECK(d.multiplier <= 1.4);
        lo = std::min(lo, d.value);
        hi = std::max(hi, d.value);
    }
    CHECK(lo >= 18.0 * 0.7 - 1e-9);
    CHECK(hi <= 18.0 * 1.4 + 1e-9);
    CHECK(hi - lo > 2.0); // it still varies

    // The general roll does not reach footsteps.
    fr::FootstepConfig custom = def;
    custom.roll = {0.0, 0.0, 0.7, 1.4}; // sigma 0: always x1
    CHECK(fr::DecideFootstep(7, kScene, run, custom, none).multiplier == 1.0);
}

TEST_CASE("footstep_roll_sanitize") {
    fr::FootstepConfig cfg = fr::DefaultFootstepConfig();
    cfg.roll = {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), 2.0, 1.0};
    const fr::RollConfig def = fr::kDefaultFootstepRoll;
    const fr::RollConfig out = fr::SanitizeFootstepConfig(cfg).roll;
    CHECK(out.sigma == def.sigma);
    CHECK(out.lean == def.lean);
    CHECK(out.clampMin == def.clampMin);
    CHECK(out.clampMax == def.clampMax);

    cfg.roll = {0.3, 0.5, 0.5, 2.0};
    const fr::RollConfig kept = fr::SanitizeFootstepConfig(cfg).roll;
    CHECK(kept.sigma == 0.3);
    CHECK(kept.lean == 0.5);
    CHECK(kept.clampMin == 0.5);
    CHECK(kept.clampMax == 2.0);

    cfg.roll = {-1.0, 0.0, 0.0, 1.4};
    const fr::RollConfig reset = fr::SanitizeFootstepConfig(cfg).roll;
    CHECK(reset.sigma == def.sigma);
    CHECK(reset.clampMin == def.clampMin);
    CHECK(reset.clampMax == def.clampMax);
}

TEST_CASE("footstep_always_emit") {
    fr::FootstepConfig cfg = fr::DefaultFootstepConfig();
    CHECK(fr::DecideAlwaysEmit(cfg).write);

    cfg.on = false;
    CHECK_FALSE(fr::DecideAlwaysEmit(cfg).write);
    CHECK(std::string_view(fr::DecideAlwaysEmit(cfg).why) == "footsteps = false");

    cfg = fr::DefaultFootstepConfig();
    cfg.enabled.fill(false);
    CHECK_FALSE(fr::DecideAlwaysEmit(cfg).write);
    CHECK(std::string_view(fr::DecideAlwaysEmit(cfg).why) == "every gait off");
    cfg.enabled[4] = true; // a crouched gait alone counts
    CHECK(fr::DecideAlwaysEmit(cfg).write);
}
