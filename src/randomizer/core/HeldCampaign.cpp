#include "HeldCampaign.h"

#include "PrestigeCards.h"
#include "CampaignSeed.h"

#include <array>
#include <cstddef>

namespace fr {

namespace {

constexpr char kSeparator = '|';
constexpr std::string_view kNoSeed = "-";
constexpr size_t kFields = 8;

std::string SeedText(std::optional<int32_t> seed) {
    return seed ? std::to_string(*seed) : std::string(kNoSeed);
}

// False for text that is neither a known seed nor kNoSeed.
bool ParseSeed(std::string_view text, std::optional<int32_t>& seed) {
    seed = InitialRaritySeed(text, std::nullopt);
    return seed || text == kNoSeed;
}

} // namespace

std::optional<HeldCampaign> HoldOnGenerate(const std::optional<HeldCampaign>& held, const CampaignState& current,
                                           std::optional<int32_t> started) {
    if (!IsKnownSeed(started) || current.seed != started)
        return held;

    HeldCampaign next {*started, current};

    if (next.state.payout.live != started)
        next.state.payout = {started, started};

    return next;
}

bool ContinuesHeld(const std::optional<HeldCampaign>& held, const CampaignState& current, std::optional<int32_t> live) {
    return held && IsKnownSeed(live) && *live == held->mission && current.seed != live;
}

CampaignState RestoredState(const HeldCampaign& held, bool inMission) {
    CampaignState state = held.state;

    if (!inMission)
        return state;

    if (const std::optional<PrestigePickState> pick = ParsePrestigePickState(state.prestige))
        state.prestige = FormatPrestigePickState(ConsumePrestigePick(*pick));

    return state;
}

std::string FormatHeldCampaign(const HeldCampaign& held) {
    const CampaignState& state = held.state;

    if (state.clientReqsChecked.find(kSeparator) != std::string::npos ||
        state.prestige.find(kSeparator) != std::string::npos)
        return {};

    std::string text = std::to_string(held.mission);

    for (const std::optional<int32_t>& seed :
         {state.seed, state.rarity.seed, state.rarity.live, state.payout.seed, state.payout.live})
        text += kSeparator + SeedText(seed);

    return text + kSeparator + state.clientReqsChecked + kSeparator + state.prestige;
}

std::optional<HeldCampaign> ParseHeldCampaign(std::string_view text) {
    std::array<std::string_view, kFields> fields;

    for (size_t i = 0; i < kFields; ++i) {
        const size_t end = text.find(kSeparator);

        // A separator after every field but the last.
        if ((end == std::string_view::npos) != (i + 1 == kFields))
            return std::nullopt;

        fields[i] = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    }

    std::optional<int32_t> mission;
    HeldCampaign held;
    CampaignState& state = held.state;

    if (!ParseSeed(fields[0], mission) || !mission || !ParseSeed(fields[1], state.seed) ||
        !ParseSeed(fields[2], state.rarity.seed) || !ParseSeed(fields[3], state.rarity.live) ||
        !ParseSeed(fields[4], state.payout.seed) || !ParseSeed(fields[5], state.payout.live))
        return std::nullopt;

    // Blank: no card was ever drawn.
    if (!fields[7].empty() && !ParsePrestigePickState(fields[7]))
        return std::nullopt;

    held.mission = *mission;
    state.clientReqsChecked = fields[6];
    state.prestige = fields[7];
    return held;
}

} // namespace fr
