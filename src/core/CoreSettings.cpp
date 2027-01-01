#include "CoreSettings.h"

#include "Config.h"

#include <algorithm>
#include <array>

namespace fr {

namespace {

using T = SettingType;
constexpr SettingApplies kRestart = SettingApplies::Restart;
constexpr SettingApplies kNow = SettingApplies::Now;

// Trailing fields a row leaves out keep their defaults.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
// clang-format off
constexpr std::array kRows = {
    SettingInfo {"enabled", &groups::General, "Mod enabled",
        "Turns the whole mod on or off. Off: the mod changes nothing in the game.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kRestart, {}},
    SettingInfo {"check_for_updates", &groups::General, "Check for updates",
        "At each game start, the mod asks GitHub whether a newer version is out and, if so, tells you. Nothing is "
        "downloaded unless you choose to update.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kNow, {}},
    SettingInfo {"update_channel", &groups::General, "Update channel",
        "Stable: only stable releases. Beta: every change as soon as it's released, for fixes and features sooner, "
        "with a little more risk. Switching from Beta to Stable downloads and installs the newest stable release at "
        "once if your version is newer, and it runs from the next game start.",
        T::Choice, "stable", 0, 0, 0, false, "stable|beta", "check_for_updates", kNow, {}},
    SettingInfo {"auto_update", &groups::General, "Install updates automatically",
        "Downloads and installs a new version when one is found; it runs from the next game start.",
        T::Bool, "false", 0, 0, 0, false, {}, "check_for_updates", kNow, {}},
    SettingInfo {"log_missions", &groups::Logs, "Log: level loads",
        "Logs each level load and which of the mod's features run in it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
};
// clang-format on
#pragma GCC diagnostic pop

// Trailing fields a row leaves out keep their defaults.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
// clang-format off
constexpr std::array kAiLogRows = {
    SettingInfo {"log_ai_difficulty", &groups::Logs, "Log: NPC behavior",
        "Logs what the mod changes in how NPCs behave.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
};
// clang-format on
#pragma GCC diagnostic pop

// A setting's value in the config that holds it, as ini text.
struct Start {
    std::string_view key;
    std::string (*value)(const Config&);
};

constexpr std::array kStarts = {
    Start {"enabled", +[](const Config& c) { return SettingText(c.enabled); }},
    Start {"check_for_updates", +[](const Config& c) { return SettingText(c.checkForUpdates); }},
    Start {"update_channel", +[](const Config& c) { return std::string(UpdateChannelName(c.updateChannel)); }},
    Start {"auto_update", +[](const Config& c) { return SettingText(c.autoUpdate); }},
};

} // namespace

std::span<const SettingInfo> CoreRows() {
    return kRows;
}

std::span<const SettingInfo> AiLogRows() {
    return kAiLogRows;
}

std::vector<SettingChoiceName> CoreChoiceNames() {
    return {
        {"update_channel", "stable", "Stable"},
        {"update_channel", "beta", "Beta"},
    };
}

std::optional<std::string> CoreStartValue(std::string_view key) {
    const auto at =
        std::find_if(kStarts.begin(), kStarts.end(), [key](const Start& start) { return start.key == key; });

    if (at == kStarts.end())
        return std::nullopt;

    return at->value(Config {});
}

constinit const std::string_view kSafehouseUpdateHelp =
    "At each game start, the mod asks GitHub whether a newer version is out and, if so, tells you in the "
    "safehouse and in this window. Nothing is downloaded unless you choose to update.";

SettingTimingWords SmallLoadWords() {
    return {SettingApplies::NextLoad,
            "at the next mission start or restart",
            "the next mission start or restart",
            "next mission",
            {}};
}

SettingIntroOverride SmallLogsIntro(std::string_view modName, std::string_view alwaysWritten, std::string_view holds) {
    const std::string file = std::string(modName) + ".log";
    return {&groups::Logs,
            "What the mod did, and why it did nothing when it didn't, goes into the log file, " + file +
                ", next to the mod. Turn a log setting off to leave its lines out; nothing in the game changes. Some "
                "lines are always written: the mod loading, the settings it read, " +
                std::string(alwaysWritten) + "and errors. The log holds " + std::string(holds) +
                ": check it before you share it."};
}

} // namespace fr
