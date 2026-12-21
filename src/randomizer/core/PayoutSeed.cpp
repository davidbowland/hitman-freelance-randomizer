#include "PayoutSeed.h"

#include "WeaponRarity.h"

namespace fr {

PayoutCampaign LoadPayoutCampaign(std::string_view seedText, std::string_view liveText) {
    const std::optional<int32_t> s_Seed = InitialRaritySeed(seedText, std::nullopt);

    if (!s_Seed)
        return {};

    return {s_Seed, InitialRaritySeed(liveText, std::nullopt)};
}

PayoutCampaign PayoutOnGenerate(const PayoutCampaign& current, int32_t generated) {
    if (!IsKnownSeed(generated) || current.live || current.seed == generated)
        return current;

    return {};
}

PayoutCampaign PayoutOnPick(const PayoutCampaign& current, int32_t picked, std::optional<int32_t> live) {
    if (!IsKnownSeed(picked))
        return current;

    if (IsKnownSeed(live))
        return {picked, live};

    // The same pick seen again keeps what it was paired with.
    return current.seed == picked ? current : PayoutCampaign {picked, std::nullopt};
}

PayoutCampaign PayoutOnMission(const PayoutCampaign& current, const std::optional<SeedResolution>& scene,
                               std::optional<int32_t> live) {
    if (!IsKnownSeed(live) || current.live == live)
        return current;

    // Without a known seed the mission's payouts were the game's own: nothing to pair.
    if (scene && scene->source != SeedSource::Fallback && DecideLateSeed(*scene, live) == LateSeed::FoundLate)
        return {ResolvePayoutSeed(current, *scene).seed, live};

    if (!current.seed || current.live)
        return current;

    return {current.seed, live};
}

SeedResolution ResolvePayoutSeed(const PayoutCampaign& current, const SeedResolution& campaign) {
    if (campaign.source == SeedSource::Fallback || !current.seed || current.live != campaign.seed)
        return campaign;

    return {campaign.source, *current.seed};
}

PayoutRescale DecidePayoutRescale(const PayoutTableState& table, int32_t seed) {
    if (!IsKnownSeed(seed))
        return PayoutRescale::Keep;

    if (!table.read)
        return PayoutRescale::NextSceneStart;

    if (table.used && table.used->source != SeedSource::Fallback && table.used->seed == seed)
        return PayoutRescale::Keep;

    return !table.bonusTold && table.observesLeft ? PayoutRescale::AfterObserve : PayoutRescale::Now;
}

} // namespace fr
