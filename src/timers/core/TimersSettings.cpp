#include "TimersSettings.h"

#include "CoreSettings.h"
#include "Edition.h"
#include "LogTopics.h"

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

namespace fr {

namespace {

using T = SettingType;

// Trailing fields a row leaves out keep their defaults.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
// clang-format off
constexpr std::array kRows = {
    SettingInfo {"timed_objectives", &groups::TimedObjectives, "Change timed objectives' time limits",
        "Timed objectives use the time limits below. Off: they use the game's own. Your win times are still saved.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"timed_trial_base", &groups::TimedObjectives, "Time Trial: base time per mission",
        "Time Trial starts with this much time, however many targets there are. Not used once your pace sets the "
        "limit. If both times would be 0:00, the other becomes 0:15.",
        T::Int, "120", 0, 600, 15, false, {}, "timed_objectives", {}, {}, {}, {}, false, true,
        "timed_trial_per_target"},
    SettingInfo {"timed_trial_per_target", &groups::TimedObjectives, "Time Trial: time per target",
        "Time Trial adds this much for each target, the first included. Once your pace sets the limit, it's used only "
        "until you win with Time Trial on that map with two or more targets. If both times would be 0:00, the other "
        "becomes 0:15.",
        T::Int, "120", 0, 600, 15, false, {}, "timed_objectives", {}, {}, {}, {}, false, true, "timed_trial_base"},
    SettingInfo {"timed_get_disguises", &groups::TimedObjectives, "Get Disguises: reset time",
        "The countdown starts at this time and goes back to it each time 47 puts on a new disguise. Not used "
        "once your pace sets the limit.",
        T::Int, "240", 15, 600, 15, false, {}, "timed_objectives", {}, {}, {}, {}, false, true},
    SettingInfo {"timed_hide_and_seek", &groups::TimedObjectives, "Hide and Seek: reset time",
        "The countdown starts at this time and goes back to it each time 47 enters or leaves a closet or crate. "
        "Not used once your pace sets the limit.",
        T::Int, "180", 15, 600, 15, false, {}, "timed_objectives", {}, {}, {}, {}, false, true},
    SettingInfo {"timed_silent_takedown", &groups::TimedObjectives, "Silent Takedown: reset time",
        "The countdown starts at this time and goes back to it after each unnoticed knockout. Not used once your "
        "pace sets the limit.",
        T::Int, "240", 15, 600, 15, false, {}, "timed_objectives", {}, {}, {}, {}, false, true},
    SettingInfo {"timed_pacify_suspects", &groups::TimedObjectives, "Timed - Pacify Suspects - Silent (showdown): reset time",
        "The countdown starts at this time and goes back to it each time 47 pacifies a suspect. Not used once "
        "your pace sets the limit.",
        T::Int, "270", 15, 600, 15, false, {}, "timed_objectives", {}, {}, {}, {}, false, true},
    SettingInfo {"timed_pace", &groups::TimedObjectives, "Limits from your past wins",
        "Sets each limit from your wins with the same objective on the same map. Time Trial uses your usual time to the "
        "first target's death, plus your usual time between deaths for each extra target. The others use the longest "
        "you usually go before the countdown resets. Until you have such a win, the times above are used. In "
        "showdowns, only Timed - Pacify Suspects - Silent uses your pace.",
        T::Bool, "true", 0, 0, 0, false, {}, "timed_objectives", {}, {}},
    SettingInfo {"timed_pace_percent", &groups::TimedObjectives, "Percent of your usual time",
        "Below 100%, you have to beat your usual time. Above 100%, you get longer. At 90%, a usual 5:00 becomes 4:30.",
        T::Int, "90", 50, 150, 5, false, {}, "timed_pace", {}, "%"},
};
// clang-format on
#pragma GCC diagnostic pop

// A setting's value in TimedSettings, as ini text.
struct Start {
    std::string_view key;
    std::string (*value)(const TimedSettings&);
};

constexpr std::array kStarts = {
    Start {"timed_objectives", +[](const TimedSettings& s) { return SettingText(s.on); }},
    Start {"timed_trial_base", +[](const TimedSettings& s) { return SettingText(s.trialBase); }},
    Start {"timed_trial_per_target", +[](const TimedSettings& s) { return SettingText(s.trialPerTarget); }},
    Start {"timed_get_disguises", +[](const TimedSettings& s) { return SettingText(s.getDisguises); }},
    Start {"timed_hide_and_seek", +[](const TimedSettings& s) { return SettingText(s.hideAndSeek); }},
    Start {"timed_silent_takedown", +[](const TimedSettings& s) { return SettingText(s.silentTakedown); }},
    Start {"timed_pacify_suspects", +[](const TimedSettings& s) { return SettingText(s.pacifySuspects); }},
    Start {"timed_pace", +[](const TimedSettings& s) { return SettingText(s.pace); }},
    Start {"timed_pace_percent", +[](const TimedSettings& s) { return SettingText(s.pacePercent); }},
};

// As the other small editions', but for the safehouse: its card never shows there (IsUpdateCardScene).
constexpr std::string_view kUpdateHelp =
    "At each game start, the mod asks GitHub whether a newer version is out and, if so, tells you at the main menu and "
    "in this window. Nothing is downloaded unless you choose to update.";

ModSettings Make() {
    ModSettings mod;
    mod.sections = {
        {&sections::General, {&groups::General}},
        {&sections::TimedObjectives, {&groups::TimedObjectives}},
        {&sections::Advanced, {&groups::Logs}},
    };
    mod.overrides = {
        {.key = "check_for_updates", .help = kUpdateHelp},
        {.key = "log_missions", .help = "Logs each level load, the time limits set, and your times when you win."},
    };
    // Mod enabled is the feature's switch here.
    std::vector<const SettingInfo*> rows = SettingRows({CoreRows(), TimedRows()});
    std::erase_if(rows, [](const SettingInfo* info) { return info->key == "timed_objectives"; });
    mod.rows = ArrangeSettings(mod, std::move(rows));
    mod.intros = {SmallLogsIntro(EditionOf(Edition::Timers).modName, {}, "your win times and file paths on your PC")};
    mod.choiceNames = CoreChoiceNames();
    // Built, then moved in: GCC 13 warns falsely (array-bounds) when a one-entry list is assigned directly.
    mod.timings = std::vector {SmallLoadWords()};
    mod.notes = std::vector<SettingNote> {
        {"timed_trial_per_target", +[](const SettingLookup& value) { return SetTimesText(ReadTimedSettings(value)); }},
    };
    mod.topicsToLoad = std::vector {&topics::Missions};
    mod.topicsToShow = mod.topicsToLoad;
    mod.startValues = {CoreStartValue, TimedStartValue};
    IndexSettings(mod);
    return mod;
}

} // namespace

std::span<const SettingInfo> TimedRows() {
    return kRows;
}

std::optional<std::string> TimedStartValue(std::string_view p_Key) {
    const auto at =
        std::find_if(kStarts.begin(), kStarts.end(), [p_Key](const Start& start) { return start.key == p_Key; });

    if (at == kStarts.end())
        return std::nullopt;

    return at->value(TimedSettings {});
}

TimedSettings ReadTimedSettings(const SettingLookup& p_Value) {
    const auto number = [&p_Value](std::string_view key) { return ReadSettingInt(kRows, key, p_Value); };
    TimedSettings settings;
    settings.on = ReadSettingBool(kRows, "timed_objectives", p_Value);
    settings.trialBase = number("timed_trial_base");
    settings.trialPerTarget = number("timed_trial_per_target");
    settings.getDisguises = number("timed_get_disguises");
    settings.hideAndSeek = number("timed_hide_and_seek");
    settings.silentTakedown = number("timed_silent_takedown");
    settings.pacifySuspects = number("timed_pacify_suspects");
    settings.pace = ReadSettingBool(kRows, "timed_pace", p_Value);
    settings.pacePercent = number("timed_pace_percent");
    return ClampTimedSettings(settings);
}

TimedSettings ReadTimedSettings(const std::map<std::string, std::string>& p_Texts) {
    return ReadTimedSettings(LookupIn(p_Texts));
}

const ModSettings& TimersSettings() {
    static const ModSettings settings = Make();
    return settings;
}

} // namespace fr
