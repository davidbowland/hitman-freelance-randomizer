#include "PayoutSeed.h"
#include "doctest.h"

#include <string>

namespace {

using fr::PayoutCampaign;
using fr::PayoutRescale;
using fr::SeedSource;

// Game data (log 2026-12-15 14:57): the safehouse started with the persisted
// seed 158861976; the campaign was generated as 329209919 and its missions ran
// with -1897952919. The previous campaign's missions ran with -1878668843.
constexpr int32_t kEarlier = 158861976;
constexpr int32_t kGenerated = 329209919;
constexpr int32_t kMission = -1897952919;
constexpr int32_t kPreviousMission = -1878668843;

// The payouts' seed of a scene whose campaign seed resolves from these sources.
int32_t PayoutSeed(const PayoutCampaign& state, std::optional<int32_t> generated, std::optional<int32_t> persisted) {
    return fr::ResolvePayoutSeed(state, fr::ResolveSeed(std::nullopt, generated, persisted)).seed;
}

// The state as the next game session reads it from the ini.
PayoutCampaign Restarted(const PayoutCampaign& state) {
    const auto text = [](std::optional<int32_t> seed) { return seed ? std::to_string(*seed) : std::string(); };
    return fr::LoadPayoutCampaign(text(state.seed), text(state.live));
}

} // namespace

TEST_CASE("payouts keep the generated seed from the generation through the campaign") {
    PayoutCampaign state {kEarlier, kPreviousMission};

    // Generated, not picked yet.
    state = fr::PayoutOnGenerate(state, kGenerated);
    CHECK(PayoutSeed(state, kGenerated, kGenerated) == kGenerated);

    // Picked: the mission seed is adopted (persisted, the generated one dropped).
    state = fr::PayoutOnPick(state, kGenerated, kMission);
    CHECK(PayoutSeed(state, std::nullopt, kMission) == kGenerated);

    // Its missions' live reads change nothing, and neither does a restart of the game.
    state = fr::PayoutOnMission(state, kMission);
    CHECK(PayoutSeed(state, std::nullopt, kMission) == kGenerated);
    CHECK(PayoutSeed(Restarted(state), std::nullopt, kMission) == kGenerated);

    // The source is the campaign seed's.
    CHECK(fr::ResolvePayoutSeed(state, {SeedSource::Persisted, kMission}).source == SeedSource::Persisted);
}

TEST_CASE("a mission seed unknown at the pick is paired at the first mission") {
    PayoutCampaign state = fr::PayoutOnPick({kEarlier, kPreviousMission}, kGenerated, std::nullopt);

    // The previous campaign's pairing is gone, and the first mission still resolves the generated seed.
    CHECK(PayoutSeed(state, kGenerated, kGenerated) == kGenerated);
    CHECK(PayoutSeed(state, std::nullopt, kPreviousMission) == kPreviousMission);

    // A restart of the game before the first mission, and a read that says nothing yet.
    state = Restarted(state);
    CHECK(PayoutSeed(state, std::nullopt, kGenerated) == kGenerated);
    state = fr::PayoutOnMission(state, 0);
    state = fr::PayoutOnMission(state, std::nullopt);

    state = fr::PayoutOnMission(state, kMission);
    CHECK(PayoutSeed(state, std::nullopt, kMission) == kGenerated);
    CHECK(PayoutSeed(Restarted(state), std::nullopt, kMission) == kGenerated);

    // 0 at the pick is as unknown as no read.
    CHECK(fr::PayoutOnPick({}, kGenerated, 0) == fr::PayoutOnPick({}, kGenerated, std::nullopt));
}

TEST_CASE("a campaign without a pairing keeps its mission seed") {
    // In progress since an earlier build: nothing stored, and its missions pair nothing.
    PayoutCampaign state = fr::LoadPayoutCampaign("", "");
    CHECK(PayoutSeed(state, std::nullopt, kMission) == kMission);
    state = fr::PayoutOnMission(state, kMission);
    CHECK(PayoutSeed(state, std::nullopt, kMission) == kMission);

    // The pick was not seen: the previous campaign's pairing is not used for it.
    state = fr::PayoutOnGenerate({kEarlier, kPreviousMission}, kGenerated);
    state = fr::PayoutOnMission(state, kMission);
    CHECK(PayoutSeed(state, std::nullopt, kMission) == kMission);
    CHECK(PayoutSeed(state, std::nullopt, kPreviousMission) == kEarlier);

    // Nor is a campaign picked earlier that never got its mission seed.
    state = fr::PayoutOnGenerate({kEarlier, std::nullopt}, kGenerated);
    state = fr::PayoutOnMission(state, kMission);
    CHECK(PayoutSeed(state, std::nullopt, kMission) == kMission);
}

TEST_CASE("the next campaign's pick replaces the pairing") {
    const PayoutCampaign first {kGenerated, kMission};

    PayoutCampaign state = fr::PayoutOnGenerate(first, 42);
    CHECK(PayoutSeed(state, 42, 42) == 42);

    state = fr::PayoutOnPick(state, 42, 77);
    CHECK(PayoutSeed(state, std::nullopt, 77) == 42);
    CHECK(PayoutSeed(state, std::nullopt, kMission) == kMission);

    // The same pick seen again without a mission seed keeps the pairing; an unknown pick does too.
    CHECK(fr::PayoutOnPick(first, kGenerated, std::nullopt) == first);
    CHECK(fr::PayoutOnPick(first, 0, 77) == first);
}

TEST_CASE("the game generates again after a restart before the pick") {
    // The last session's campaign was not picked: the scene start shows it, the new one replaces it.
    PayoutCampaign state = Restarted(fr::PayoutOnGenerate({}, kEarlier));
    CHECK(PayoutSeed(state, std::nullopt, kEarlier) == kEarlier);

    state = fr::PayoutOnGenerate(state, kGenerated);
    CHECK(PayoutSeed(state, kGenerated, kGenerated) == kGenerated);
    state = fr::PayoutOnPick(state, kGenerated, kMission);
    CHECK(PayoutSeed(state, std::nullopt, kMission) == kGenerated);
}

TEST_CASE("payout seeds that are not known seeds are dropped at load") {
    CHECK(fr::LoadPayoutCampaign(" 329209919 ", "-1897952919") == PayoutCampaign {kGenerated, kMission});
    CHECK(fr::LoadPayoutCampaign("329209919", "x") == PayoutCampaign {kGenerated, std::nullopt});
    CHECK(fr::LoadPayoutCampaign("0", "-1897952919") == PayoutCampaign {});

    // No known campaign seed stays unknown, whatever is paired.
    CHECK(fr::ResolvePayoutSeed({kGenerated, kMission}, {SeedSource::Fallback, 0}).source == SeedSource::Fallback);
}

TEST_CASE("the safehouse table follows the generated campaign once the prestige bonus is known") {
    fr::PayoutTableState table;

    // Generated before the scene start: the scene start uses it.
    CHECK(fr::DecidePayoutRescale(table, kGenerated) == PayoutRescale::NextSceneStart);

    // Generated between the scene start and scene playing: the bonus may be in the table unseen.
    table.read = true;
    table.used = fr::SeedResolution {SeedSource::Persisted, kEarlier};
    CHECK(fr::DecidePayoutRescale(table, kGenerated) == PayoutRescale::AfterObserve);

    // The observe pass told the bonus.
    table.bonusTold = true;
    CHECK(fr::DecidePayoutRescale(table, kGenerated) == PayoutRescale::Now);

    // Rescaled: the pick of that campaign changes nothing.
    table.used = fr::SeedResolution {SeedSource::Generated, kGenerated};
    CHECK(fr::DecidePayoutRescale(table, kGenerated) == PayoutRescale::Keep);

    // Another campaign generated later in the visit.
    CHECK(fr::DecidePayoutRescale(table, 42) == PayoutRescale::Now);
    CHECK(fr::DecidePayoutRescale(table, 0) == PayoutRescale::Keep);

    // No pass could tell the bonus and none is left: not put off forever.
    table.bonusTold = false;
    table.observesLeft = false;
    CHECK(fr::DecidePayoutRescale(table, 42) == PayoutRescale::Now);

    // Not scaled at the scene start (no seed known then).
    table.used.reset();
    CHECK(fr::DecidePayoutRescale(table, kGenerated) == PayoutRescale::Now);
}
