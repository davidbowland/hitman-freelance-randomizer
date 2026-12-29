#include "doctest.h"

#include "Config.h"
#include "ParamNames.h"
#include "RandomizerConfig.h"

#include <iterator>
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

TEST_CASE("config: footsteps are turned off only for an older install with dials off") {
    CHECK(fr::ShouldTurnFootstepsOff(true, false));

    CHECK_FALSE(fr::ShouldTurnFootstepsOff(true, true));
    CHECK_FALSE(fr::ShouldTurnFootstepsOff(true, std::nullopt)); // no dials in the ini: they default to on

    for (const std::optional<bool> dials : {std::optional<bool> {}, std::optional(false), std::optional(true)}) {
        CAPTURE(dials.has_value());
        CAPTURE(dials.value_or(false));
        CHECK_FALSE(fr::ShouldTurnFootstepsOff(false, dials)); // a new install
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

TEST_CASE("config: the golden AI rolls with the default settings") {
    // One dial per group of the table, some of them re-rolled.
    const struct {
        std::string_view name;
        double factor[3];
    } golden[] = {
        {"EDP_HearRangeGunShot", {2.20654622233, 1.36962486476, 0.677277646516}},
        {"EDP_AIRunningAttentionModifier", {0.708644913457, 0.614178223024, 1.88850994083}},
        {"EDP_SightReactionMinAttention", {0.94483452018, 1.02308321717, 1.31642780534}},
        {"EDP_ManhuntGroupSearchAreaRadius", {1.31413228761, 0.517713505001, 0.683570545513}},
        {"EDP_AISentry_WarningDelay", {1.94560959623, 0.921285092473, 0.876431567728}},
        {"EDP_AICombat_FlashGrenadeThrow_GlobalCooldown", {0.454331691034, 0.877352540618, 0.974554872455}},
        {"EDP_AICombat_ShootingAccuracy_MinimumDistance", {1.04975761655, 0.413491638926, 0.590175679575}},
        {"EDP_DamageMultiplierHandgun_NPC", {0.51124683028, 2.45270486268, 1.65546519871}},
        {"EDP_NPCDamageReceivedMultiplier", {0.860978222576, 1.06626311491, 1.47878090367}},
        {"EDP_PlayerHitPointsMax", {1.14868708456, 0.517518282393, 1.72043801322}},
        {"EDP_PlayerHitPointsRegenerationDelay", {1.04078311498, 1.06874679084, 1.45516610571}},
        {"EDP_InstinctModeBurnRate", {1.22003339751, 1.38933461907, 1.33889874526}},
        {"EDP_InstinctRegenRate", {1.10407328331, 0.53513835702, 1.75520930701}},
        {"EDP_SocialGreetingDistance", {0.495847914771, 1.23473661666, 1.31438808771}},
    };
    constexpr int32_t seeds[] = {1, 7, -5};
    const fr::RandomizerConfig cfg;
    const std::string_view scene = "assembly:/_pro/scenes/missions/elegant/scene_elegant_mild_sapo.entity";

    for (const auto& dial : golden) {
        CAPTURE(dial.name);
        const auto param = fr::ParamFromName(dial.name);
        REQUIRE(param.has_value());

        for (size_t i = 0; i < std::size(seeds); ++i) {
            CAPTURE(seeds[i]);
            const auto factor = fr::ModeFactor(fr::Mode::Dials, cfg, seeds[i], scene, *param, 60.0);
            REQUIRE(factor.has_value());
            CHECK(*factor == doctest::Approx(dial.factor[i]).epsilon(1e-9));
            CHECK_FALSE(fr::ModeFactor(fr::Mode::DialsOff, cfg, seeds[i], scene, *param, 60.0).has_value());
        }
    }
}

TEST_CASE("config: only the dials mode writes values") {
    using fr::Mode;
    CHECK(fr::ModeWrites(Mode::Dials));
    CHECK_FALSE(fr::ModeWrites(Mode::DialsOff));
    CHECK_FALSE(fr::ModeWrites(Mode::NotMission));
}

TEST_CASE("invalid ini values fall back to the settings' defaults") {
    const fr::RandomizerConfig def;
    const double nan = std::numeric_limits<double>::quiet_NaN();

    fr::PayoutScaleConfig payout = def.payoutScale;
    payout.sigma = -1.0;
    payout.lean = nan;
    const fr::PayoutScaleConfig safePayout = fr::SanitizePayoutScaleConfig(payout, def.payoutScale);
    CHECK(safePayout.sigma == def.payoutScale.sigma);
    CHECK(safePayout.lean == def.payoutScale.lean);

    fr::RollConfig roll = def.roll;
    roll.sigma = std::numeric_limits<double>::infinity();
    roll.lean = nan;
    const fr::RollConfig safeRoll = fr::SanitizeRollConfig(roll, def.roll);
    CHECK(safeRoll.sigma == def.roll.sigma);
    CHECK(safeRoll.lean == def.roll.lean);
}
