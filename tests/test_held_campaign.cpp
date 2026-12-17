#include "HeldCampaign.h"
#include "PrestigeCards.h"
#include "doctest.h"

#include <optional>
#include <string>

namespace {

using fr::CampaignState;
using fr::HeldCampaign;
using fr::SeedSource;

// Game data (logs 2026-12-16 02:09 and 17:09): the started campaign was
// generated as 329209919 and its missions run with -1897952919, in an ini
// from before payouts were paired. The player aborted it and generated three
// others without playing one; the last pick's missions would have run with
// 1486280983. The next session's game went on with the started campaign.
constexpr int32_t kGenerated = 329209919;
constexpr int32_t kMission = -1897952919;
constexpr int32_t kDiscarded = 1486280983;

CampaignState StartedState() {
    return {kMission, {kGenerated, kMission}, {}, "-1897952919 v2", "-1897952919 2 0 101 108 106"};
}

// What the mod follows once another campaign was generated and picked.
CampaignState PickedState(int32_t generated, int32_t mission) {
    return {mission, {generated, mission}, {generated, mission}, "", std::to_string(mission) + " 0 0"};
}

// The held campaign as the next game session reads it from the ini.
std::optional<HeldCampaign> Restarted(const std::optional<HeldCampaign>& held) {
    return held ? fr::ParseHeldCampaign(fr::FormatHeldCampaign(*held)) : std::nullopt;
}

} // namespace

TEST_CASE("held campaign: a generation holds the started campaign, and another before any mission keeps that hold") {
    const std::optional<HeldCampaign> first = fr::HoldOnGenerate(std::nullopt, StartedState(), kMission);
    REQUIRE(first);
    CHECK(first->mission == kMission);
    CHECK(first->state.seed == kMission);
    CHECK(first->state.rarity == StartedState().rarity);
    CHECK(first->state.clientReqsChecked == "-1897952919 v2");
    CHECK(first->state.prestige == "-1897952919 2 0 101 108 106");

    // Aborted again before any mission, whether or not the second campaign was picked.
    CHECK(fr::HoldOnGenerate(first, PickedState(-6832529, -1902950021), kMission) == first);
}

TEST_CASE("held campaign: an earlier hold gives way to the started campaign the mod follows") {
    const HeldCampaign earlier {12, PickedState(11, 12)};
    const std::optional<HeldCampaign> held = fr::HoldOnGenerate(earlier, StartedState(), kMission);
    REQUIRE(held);
    CHECK(held->mission == kMission);
    CHECK(held->state.rarity.seed == kGenerated);
}

TEST_CASE("held campaign: nothing is held before a campaign was started") {
    CHECK_FALSE(fr::HoldOnGenerate(std::nullopt, StartedState(), std::nullopt));
    CHECK_FALSE(fr::HoldOnGenerate(std::nullopt, CampaignState {}, std::nullopt));

    // 0 is no campaign, even when the mod's seed reads 0 too.
    CampaignState unknown;
    unknown.seed = 0;
    CHECK_FALSE(fr::HoldOnGenerate(std::nullopt, unknown, 0));
}

TEST_CASE("held campaign: the payouts keep a pairing with the mission seed and drop any other") {
    const auto payoutSeed = [](const CampaignState& state) {
        const auto held = fr::HoldOnGenerate(std::nullopt, state, kMission);
        REQUIRE(held);
        return fr::ResolvePayoutSeed(held->state.payout, {SeedSource::Persisted, kMission}).seed;
    };

    CampaignState state = StartedState();
    state.payout = {kGenerated, kMission};
    CHECK(payoutSeed(state) == kGenerated);

    // Paired with another campaign's missions: this one pays by its own seed.
    state.payout = {77, 78};
    CHECK(payoutSeed(state) == kMission);
}

TEST_CASE("held campaign: continued only when the live seed is the held campaign's and not the current one") {
    const auto held = fr::HoldOnGenerate(std::nullopt, StartedState(), kMission);
    const CampaignState current = PickedState(5, kDiscarded);

    CHECK(fr::ContinuesHeld(held, current, kMission));
    CHECK_FALSE(fr::ContinuesHeld(held, current, std::nullopt));
    CHECK_FALSE(fr::ContinuesHeld(held, current, 0));
    CHECK_FALSE(fr::ContinuesHeld(held, current, kDiscarded));
    CHECK_FALSE(fr::ContinuesHeld(held, current, 99));
    CHECK_FALSE(fr::ContinuesHeld(held, StartedState(), kMission)); // followed already
    CHECK_FALSE(fr::ContinuesHeld(std::nullopt, current, kMission));
}

TEST_CASE("held campaign: the ini text round-trips") {
    HeldCampaign held {kMission, StartedState()};
    held.state.payout = {kGenerated, kMission};
    CHECK(Restarted(held) == held);

    // Every optional empty, and no texts.
    const HeldCampaign bare {7, {}};
    CHECK(Restarted(bare) == bare);

    const HeldCampaign extremes {INT32_MIN, {INT32_MIN, {INT32_MAX, std::nullopt}, {-1, std::nullopt}, "", "1 0 0"}};
    CHECK(Restarted(extremes) == extremes);
}

TEST_CASE("held campaign: malformed text holds nothing") {
    REQUIRE(fr::ParseHeldCampaign("7|7|5|7|5|7|7 v2|7 1 0"));

    for (const char* text : {
             "", "7",
             "7|7|5|7|5|7|7 v2",           // a field short
             "7|7|5|7|5|7|7 v2|7 1 0|",    // a field more
             "-|7|5|7|5|7|7 v2|7 1 0",     // no mission seed
             "0|7|5|7|5|7|7 v2|7 1 0",     // an unknown one
             "7|x|5|7|5|7|7 v2|7 1 0",     // not a number
             "7||5|7|5|7|7 v2|7 1 0",      // neither a seed nor "-"
             "7|7|5|7|5|7z|7 v2|7 1 0",    // trailing text
             "7|7|5|99999999999|5|7||",    // over 32 bits
             "7|7|5|7|5|7|7 v2|7 1 maybe", // no pick state
         }) {
        CAPTURE(text);
        CHECK_FALSE(fr::ParseHeldCampaign(text));
    }
}

TEST_CASE("held campaign: a text that would break the format is not written") {
    HeldCampaign held {kMission, StartedState()};
    held.state.clientReqsChecked = "1|2";
    CHECK(fr::FormatHeldCampaign(held).empty());

    held = {kMission, StartedState()};
    held.state.prestige = "1|2";
    CHECK(fr::FormatHeldCampaign(held).empty());
}

TEST_CASE("held campaign: the logged case gets its rarities back and the mission leaves them alone") {
    auto held = Restarted(fr::HoldOnGenerate(std::nullopt, StartedState(), kMission));
    held = fr::HoldOnGenerate(held, PickedState(-6832529, -1902950021), kMission);
    held = fr::HoldOnGenerate(held, PickedState(1234567, 7654321), kMission);

    const CampaignState current = PickedState(424242, kDiscarded);
    REQUIRE(fr::ContinuesHeld(held, current, kMission));

    const CampaignState restored = fr::RestoredState(*held, true);
    CHECK(restored.seed == kMission);
    CHECK(restored.rarity.seed == kGenerated);

    // The restoring mission was loaded with the discarded campaign's seed.
    CHECK(fr::RarityOnMission(restored.rarity, kMission, true).step == fr::RarityStep::Keep);
    const fr::SeedResolution scene {SeedSource::Persisted, kDiscarded};
    CHECK(fr::PayoutOnMission(restored.payout, scene, kMission) == restored.payout);
    CHECK(fr::ResolvePayoutSeed(restored.payout, {SeedSource::Persisted, kMission}).seed == kMission);
}

TEST_CASE("held campaign: a showdown quit without penalty is still next when its record was made under another seed") {
    // The restoring mission loaded while the mod followed the discarded campaign.
    const fr::PrestigeLastMission recorded {kDiscarded, 13, true};
    fr::PrestigeNextMissionInput visit {
        fr::RekeyPrestigeLastMission(recorded, kMission), kMission, 13, {false, false, false}};
    CHECK(fr::PrestigeNextMissionKind(visit).kind == fr::PrestigePickKind::Showdown);

    // An unknown live seed changes nothing: the record stays the other campaign's.
    visit.last = fr::RekeyPrestigeLastMission(recorded, 0);
    CHECK(fr::PrestigeNextMissionKind(visit).kind == fr::PrestigePickKind::Regular);
}

TEST_CASE("held campaign: a taken prestige card waits in the safehouse and is played in a mission") {
    HeldCampaign held {kMission, StartedState()};
    held.state.prestige = "-1897952919 2 1 101 108 106";

    const auto safehouse = fr::ParsePrestigePickState(fr::RestoredState(held, false).prestige);
    REQUIRE(safehouse);
    CHECK(safehouse->taken);
    CHECK(safehouse->counter == 2);
    CHECK(safehouse->cards);

    const auto mission = fr::ParsePrestigePickState(fr::RestoredState(held, true).prestige);
    REQUIRE(mission);
    CHECK(mission->seed == kMission);
    CHECK_FALSE(mission->taken);
    CHECK(mission->counter == 3);
    CHECK_FALSE(mission->cards);
}
