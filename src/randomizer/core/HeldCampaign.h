#pragma once

// The started campaign's state, kept while the mod follows a newer campaign
// that has not been started ([campaign] started_seed and held). The game
// saves a newly generated or picked campaign only once one of its missions
// runs: a player who aborts a campaign and quits before that goes on with the
// old one in the next session, so the mod has to go back to it too. The game
// tells by the live seed (CampaignSeed.h), which is the campaign's own mission seed.

#include "PayoutSeed.h"
#include "WeaponRarity.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace fr {

// What the mod follows of a campaign, as [campaign] holds it.
struct CampaignState {
    std::optional<int32_t> seed;   // seed
    RarityCampaign rarity;         // rarity_seed, rarity_live
    PayoutCampaign payout;         // payout_seed, payout_live
    std::string clientReqsChecked; // client_reqs_checked
    std::string prestige;          // prestige_shuffle (FormatPrestigePickState)

    bool operator==(const CampaignState&) const = default;
};

struct HeldCampaign {
    int32_t mission = 0; // the started campaign's mission seed
    CampaignState state;

    bool operator==(const HeldCampaign&) const = default;
};

// A campaign is generated. Returns what to hold: the current state when
// `started` (the mission seed of the last campaign a mission ran in) is known
// and the mod follows that campaign, else `held` unchanged (a second abort
// before any mission). A payout campaign not paired with the mission seed is
// held as paired with itself: the amounts are the same, and PayoutOnMission
// can't pair the restored campaign with the discarded one's seed.
std::optional<HeldCampaign> HoldOnGenerate(const std::optional<HeldCampaign>& held, const CampaignState& current,
                                           std::optional<int32_t> started);

// The live seed was read. True: the game continues the held campaign, so its
// state is restored.
bool ContinuesHeld(const std::optional<HeldCampaign>& held, const CampaignState& current, std::optional<int32_t> live);

// The held state as it is restored. inMission: the restoring mission already
// played a taken prestige card, so the pick state is consumed
// (ConsumePrestigePick).
CampaignState RestoredState(const HeldCampaign& held, bool inMission);

// The ini text: the mission seed and the state's fields in order, separated by
// "|", "-" for an empty seed. Empty when a text field contains a "|".
std::string FormatHeldCampaign(const HeldCampaign& held);

// Empty for any other text.
std::optional<HeldCampaign> ParseHeldCampaign(std::string_view text);

} // namespace fr
