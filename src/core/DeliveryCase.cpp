#include "DeliveryCase.h"

#include "ConcealableMace.h" // IsMeleeIcon
#include "Rng.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace fr {

namespace {

constexpr std::array<DeliveryCaseInfo, 3> kCases {{
    {DeliveryCase::Briefcase, kIcaBriefcaseId, 0x009D5759779228B0ull, "ICA Briefcase"},
    {DeliveryCase::Bouquet, "ac2b3ae6-f0ff-423c-959e-da725618f7a6", 0x0031D07D0A1C89CFull, "Flower Bouquet"},
    {DeliveryCase::LeatherBag, "25ecb0e7-a297-43e2-a360-6ca085b73a75", 0x0036DD5373437F23ull, "Small Leather Bag"},
}};

// Name words of the small containers' UnconcealableItems keywords (ITEM_BASEBALLBAT, ITEM_GOLFCLUB, ...).
constexpr std::array<std::string_view, 15> kRefusedWords {
    "katana", "rake",     "didgeridoo", "bat",       "baseballbat", "golf",  "golfclub", "sword",
    "shovel", "branding", "axe",        "battleaxe", "driftwood",   "radio", "paddle",
};

std::string Lower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

// The first refused word among the name's words (letters and digits between other characters), or empty.
std::string_view RefusedWordIn(std::string_view name) {
    const std::string lower = Lower(name);
    size_t at = 0;

    while (at < lower.size()) {
        while (at < lower.size() && !std::isalnum(static_cast<unsigned char>(lower[at])))
            ++at;

        size_t end = at;
        while (end < lower.size() && std::isalnum(static_cast<unsigned char>(lower[end])))
            ++end;

        const std::string_view word(lower.data() + at, end - at);

        for (const std::string_view refused : kRefusedWords) {
            if (word == refused)
                return refused;
        }

        at = end;
    }

    return {};
}

} // namespace

const DeliveryCaseInfo& DeliveryCaseOf(DeliveryCase kind) {
    for (const DeliveryCaseInfo& info : kCases) {
        if (info.kind == kind)
            return info;
    }

    return kCases[0];
}

CaseFit JudgeSmallCaseFit(const LoadoutItem& item) {
    if (std::find(item.traits.begin(), item.traits.end(), "case") != item.traits.end() || item.kind == "eSuitcase")
        return {false, "it is a container itself"};

    if (IsMeleeIcon(item.icon))
        return {false, "a melee item (the small containers refuse the long ones)"};

    if (const std::string_view word = RefusedWordIn(item.name); !word.empty())
        return {false, "its name has \"" + std::string(word) + "\", a kind the small containers refuse"};

    return {true, "fits a small container"};
}

CaseChances ClampCaseChances(CaseChances chances) {
    const auto clamp = [](double chance) { return std::isnan(chance) ? 0.0 : std::clamp(chance, 0.0, 1.0); };
    const double bouquet = clamp(chances.bouquet);
    return {bouquet, std::min(clamp(chances.bag), 1.0 - bouquet)};
}

CaseChoice ChooseDeliveryCase(const LoadoutItem& item, CaseChances chances, int32_t seed, std::string_view scene,
                              int32_t startCount) {
    const CaseChances odds = ClampCaseChances(chances);

    if (odds.bouquet <= 0.0 && odds.bag <= 0.0)
        return {DeliveryCase::Briefcase, "bouquet and bag chances 0"};

    const CaseFit fit = JudgeSmallCaseFit(item);

    if (!fit.fits)
        return {DeliveryCase::Briefcase, "kept the briefcase: " + fit.why};

    const double roll = UniformFromHash(DialHash(seed, scene, "loadout_case", startCount));
    const DeliveryCase kind = roll < odds.bouquet              ? DeliveryCase::Bouquet
                              : roll < odds.bouquet + odds.bag ? DeliveryCase::LeatherBag
                                                               : DeliveryCase::Briefcase;
    char text[96];
    std::snprintf(text, sizeof(text), "roll %.3f: bouquet %.0f%%, bag %.0f%%, the rest the briefcase", roll,
                  odds.bouquet * 100.0, odds.bag * 100.0);
    return {kind, text};
}

} // namespace fr
