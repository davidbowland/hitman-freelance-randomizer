#include "doctest.h"

#include "Config.h"
#include "RandomizerConfig.h"

#include <array>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

TEST_CASE("config: the off list parses parameter names into ids") {
    std::vector<std::string> unknown;
    const auto off = fr::ParseOffList("EDP_PlayerHitPointsMax, EDP_HearRangeGunShot", unknown);
    CHECK(off == std::set<int32_t> {131, 107});
    CHECK(unknown.empty());
}

TEST_CASE("config: the off list skips empty entries and reports unknown names") {
    std::vector<std::string> unknown;
    const auto off = fr::ParseOffList("EDP_HearRangeGunshot,,EDP_PlayerHitPointsMax", unknown);
    CHECK(off == std::set<int32_t> {131});
    CHECK(unknown == std::vector<std::string> {"EDP_HearRangeGunshot"});
}

TEST_CASE("variants_and_guard_weapons_are_independent_of_mode") {
    fr::RandomizerConfig cfg;
    cfg.variants = false;
    cfg.variantChances.fill(100);
    cfg.guardWeapons = true;
    CHECK(fr::ChooseMode(cfg, true) == fr::Mode::Dials);
}

TEST_CASE("config: footsteps are turned off only for an unhandled older install with dials off") {
    CHECK(fr::ShouldTurnFootstepsOff(true, false, false));

    CHECK_FALSE(fr::ShouldTurnFootstepsOff(true, false, true));
    CHECK_FALSE(fr::ShouldTurnFootstepsOff(true, false, std::nullopt)); // no dials in the ini: they default to on

    for (const std::optional<bool> dials : {std::optional<bool> {}, std::optional(false), std::optional(true)}) {
        CAPTURE(dials.has_value());
        CAPTURE(dials.value_or(false));
        CHECK_FALSE(fr::ShouldTurnFootstepsOff(true, true, dials));   // handled at an earlier start
        CHECK_FALSE(fr::ShouldTurnFootstepsOff(false, false, dials)); // a new install
        CHECK_FALSE(fr::ShouldTurnFootstepsOff(false, true, dials));
    }
}

TEST_CASE("config: a Freelancer mission rolls dials unless dials are off; elsewhere nothing changes") {
    using fr::Mode;

    fr::RandomizerConfig cfg;
    CHECK(fr::ChooseMode(cfg, false) == Mode::NotMission);
    CHECK(fr::ChooseMode(cfg, true) == Mode::Dials);

    cfg.dials = false;
    CHECK(fr::ChooseMode(cfg, true) == Mode::DialsOff);
    CHECK(fr::ChooseMode(cfg, false) == Mode::NotMission);
}

TEST_CASE("config: each mode has a display name") {
    using fr::Mode;
    CHECK(std::string_view(fr::ModeName(Mode::Dials)) == "Random AI values");
    CHECK(std::string_view(fr::ModeName(Mode::DialsOff)) == "AI values off");
    CHECK(std::string_view(fr::ModeName(Mode::NotMission)) == "No changes (not a Freelancer mission)");
}

TEST_CASE("config: the mode decides each parameter's factor, as DecideDial rolls it") {
    using fr::Mode;
    constexpr int32_t attention = 1;   // EDP_AIAttentionGainMultiplier: not a dial
    constexpr int32_t gunShot = 107;   // EDP_HearRangeGunShot
    constexpr int32_t hitPoints = 131; // EDP_PlayerHitPointsMax
    const fr::RandomizerConfig cfg;
    const std::string_view scene = "assembly:/_pro/scenes/missions/elegant/scene_elegant_mild_sapo.entity";

    CHECK_FALSE(fr::ModeFactor(Mode::DialsOff, cfg, 0, scene, gunShot, 60.0).has_value());
    CHECK_FALSE(fr::ModeFactor(Mode::NotMission, cfg, 0, scene, gunShot, 60.0).has_value());

    // Dials: the same multiplier as DecideDial, whatever the (non-zero) base.
    const auto dial = fr::DecideDial(42, scene, gunShot, 60.f, cfg.roll, cfg.off);
    REQUIRE(dial.apply);
    CHECK(fr::ModeFactor(Mode::Dials, cfg, 42, scene, gunShot, 60.0) == dial.multiplier);
    CHECK(fr::ModeFactor(Mode::Dials, cfg, 42, scene, gunShot, 35.0) == dial.multiplier);
    CHECK_FALSE(fr::ModeFactor(Mode::Dials, cfg, 42, scene, gunShot, 0.0).has_value());

    // Attention gain is not in the table, so it is never written.
    CHECK_FALSE(fr::ModeFactor(Mode::Dials, cfg, 42, scene, attention, 0.6).has_value());

    fr::RandomizerConfig off = cfg;
    off.off.insert(hitPoints);
    CHECK_FALSE(fr::ModeFactor(Mode::Dials, off, 42, scene, hitPoints, 100.0).has_value());

    // Footstep gaits are the footsteps', never the dials': a level's built value (18, no longer vanilla's 0) must not be
    // rolled a second time.
    for (const fr::FootstepGait& gait : fr::FootstepGaits()) {
        CAPTURE(gait.key);
        CHECK_FALSE(fr::ModeFactor(Mode::Dials, cfg, 42, scene, gait.param, 18.0).has_value());
    }
}

TEST_CASE("config: only the dials mode writes values") {
    using fr::Mode;
    CHECK(fr::ModeWrites(Mode::Dials));
    CHECK_FALSE(fr::ModeWrites(Mode::DialsOff));
    CHECK_FALSE(fr::ModeWrites(Mode::NotMission));
}

TEST_CASE("config: every mode checks the same three parameters") {
    using fr::Mode;
    using P = std::array<int32_t, 3>;
    // EDP_AIAttentionGainMultiplier, EDP_HearRangeFootstepRun, EDP_HearRangeGunShot.
    CHECK(fr::CheckedParams(Mode::Dials) == P {1, 96, 107});
    CHECK(fr::CheckedParams(Mode::DialsOff) == P {1, 96, 107});
    CHECK(fr::CheckedParams(Mode::NotMission) == P {1, 96, 107});
}

TEST_CASE("invalid ini values fall back to the settings' defaults") {
    const fr::RandomizerConfig def;
    const double nan = std::numeric_limits<double>::quiet_NaN();

    fr::PayoutScaleConfig payout = def.payoutScale;
    payout.sigma = -1.0;
    payout.lean = nan;
    const fr::PayoutScaleConfig safePayout = fr::SanitizePayoutScaleConfig(payout, def.payoutScale);
    CHECK(safePayout.sigma == 0.5);
    CHECK(safePayout.lean == -0.1);

    fr::RollConfig roll = def.roll;
    roll.sigma = std::numeric_limits<double>::infinity();
    roll.lean = nan;
    const fr::RollConfig safeRoll = fr::SanitizeRollConfig(roll, def.roll);
    CHECK(safeRoll.sigma == 0.7);
    CHECK(safeRoll.lean == def.roll.lean);
}
