#include "DeliveryCase.h"

#include "ConcealableMace.h" // IsMeleeIcon

#include <algorithm>
#include <array>
#include <cctype>

namespace fr {

namespace {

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

CaseFit JudgeSmallCaseFit(const LoadoutItem& item) {
    if (std::find(item.traits.begin(), item.traits.end(), "case") != item.traits.end() || item.kind == "eSuitcase")
        return {false, "it is a container itself"};

    if (IsMeleeIcon(item.icon))
        return {false, "a melee item (the small containers refuse the long ones)"};

    if (const std::string_view word = RefusedWordIn(item.name); !word.empty())
        return {false, "its name has \"" + std::string(word) + "\", a kind the small containers refuse"};

    return {true, "fits a small container"};
}

} // namespace fr
