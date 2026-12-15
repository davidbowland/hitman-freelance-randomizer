#pragma once

// Which seed a campaign's payouts are rolled from (setting `payouts`): the
// seed the campaign was generated with, known in the safehouse before the
// pick, from its generation to its last mission. The campaign's missions run
// with another seed (Seed.h DecidePickSeed), known only from the pick on, so
// the two are paired once the pick was seen ([campaign] payout_seed and
// payout_live). A mission seed without a pairing (the pick was not seen, or
// an earlier build saw it) is the payouts' seed itself.

#include "Seed.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace fr {

// The last campaign whose pick was seen.
struct PayoutCampaign {
    std::optional<int32_t> seed; // the seed it was generated with: its payouts' (payout_seed)
    std::optional<int32_t> live; // its missions' seed (payout_live); empty until known

    bool operator==(const PayoutCampaign&) const = default;
};

// From the persisted texts: each a non-zero 32-bit integer, else empty; a
// mission seed without a payout seed is dropped.
PayoutCampaign LoadPayoutCampaign(std::string_view seedText, std::string_view liveText);

// A campaign was generated: a picked campaign whose missions' seed was never
// read is over, so it can't be paired with the new campaign's missions. A
// complete pairing stays until the next pick.
PayoutCampaign PayoutOnGenerate(const PayoutCampaign& current, int32_t generated);

// The pick of the campaign generated with `picked` was seen. live: its
// missions' seed, or empty when the live seed did not hold it yet (the first
// mission tells it, PayoutOnMission). 0 (unknown) keeps the current state.
PayoutCampaign PayoutOnPick(const PayoutCampaign& current, int32_t picked, std::optional<int32_t> live);

// A mission's live seed was read: the picked campaign's when that is still
// missing, else nothing changes.
PayoutCampaign PayoutOnMission(const PayoutCampaign& current, std::optional<int32_t> live);

// The payouts' seed for a scene whose campaign seed resolved to `campaign`:
// the payout seed paired with it, else the seed itself. The source stays.
SeedResolution ResolvePayoutSeed(const PayoutCampaign& current, const SeedResolution& campaign);

// The payout table of the scene now.
struct PayoutTableState {
    bool read = false;                  // found at this load's scene start
    std::optional<SeedResolution> used; // the seed it was scaled with; empty: not scaled
    bool bonusTold = false;             // an observe pass told the prestige bonus the game added to it
    bool observesLeft = true;           // an observe pass is still to come in this scene
};

enum class PayoutRescale {
    Keep,           // the seed is unknown, or already the one used
    NextSceneStart, // no table yet: the scene start scales with it
    AfterObserve,   // the game may have added the prestige bonus unseen: wait for an observe pass
    Now,
};

// What to do with the safehouse's payout table when the campaign it previews is the one generated with `seed`.
PayoutRescale DecidePayoutRescale(const PayoutTableState& table, int32_t seed);

} // namespace fr
