#include "GuardSettings.h"

#include "CoreSettings.h"
#include "Places.h"

#include <algorithm>
#include <array>

namespace fr {

namespace {

using T = SettingType;

// Trailing fields a row leaves out keep their defaults.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
// clang-format off
constexpr std::array kRows = {
    // Backup Investigations and Loud Footsteps only.
    SettingInfo {"where_campaign", &groups::Places, "Campaign",
        "Main story missions and special assignments.", T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"where_escalations", &groups::Places, "Escalations",
        "Escalation contracts.", T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"where_freelancer", &groups::Places, "Freelancer",
        "Freelancer missions.", T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
};
// clang-format on
#pragma GCC diagnostic pop

// A setting's value in PlaceChoices, as ini text.
struct Start {
    std::string_view key;
    std::string (*value)(const PlaceChoices&);
};

constexpr std::array kStarts = {
    Start {"where_campaign", +[](const PlaceChoices& p) { return SettingText(p.campaign); }},
    Start {"where_escalations", +[](const PlaceChoices& p) { return SettingText(p.escalations); }},
    Start {"where_freelancer", +[](const PlaceChoices& p) { return SettingText(p.freelancer); }},
};

} // namespace

constinit const std::string_view kGuardUpdateHelp =
    "At each game start, the mod asks GitHub whether a newer version is out and, if so, tells you at the main "
    "menu, in the safehouse and in this window. Nothing is downloaded unless you choose to update.";

std::span<const SettingInfo> PlaceRows() {
    return kRows;
}

std::optional<std::string> PlaceStartValue(std::string_view p_Key) {
    const auto at =
        std::find_if(kStarts.begin(), kStarts.end(), [p_Key](const Start& start) { return start.key == p_Key; });

    if (at == kStarts.end())
        return std::nullopt;

    return at->value(PlaceChoices {});
}

SettingIntroOverride GuardLogsIntro(std::string_view p_ModName) {
    return SmallLogsIntro(p_ModName, "the guards it sends to check, ", "file paths on your PC");
}

} // namespace fr
