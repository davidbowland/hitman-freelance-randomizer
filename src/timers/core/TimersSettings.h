#pragma once

// The timed objectives' settings: their rows, group and words, and Personalized Timers' ModSettings. The Randomizer
// lists the same rows among its own (RandomizerSettings.cpp), with its random limits after them.

#include "ModSettings.h"
#include "TimedLimits.h"

#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace fr {

namespace sections {

// Personalized Timers. No intro: its group's shows there.
inline constexpr SettingSection TimedObjectives {"Timed objectives", {}};

} // namespace sections

namespace groups {

// A fold-out in the Randomizer, which adds its random limits; its section's one group in Personalized Timers.
inline constexpr SettingGroup TimedObjectives {
    "Timed objectives",
    "Time Trial gives you one countdown to kill every target. The others start at their reset time and go back to it "
    "each time you do what the objective asks."};

} // namespace groups

// The timed objectives' rows, but for the random limits, which only the Randomizer has (RandomizerRows). The first,
// timed_objectives, is the Randomizer's switch for them all: Personalized Timers leaves it out, and the rows under it
// stand on their own.
std::span<const SettingInfo> TimedRows();
// SettingStartValue for TimedRows.
std::optional<std::string> TimedStartValue(std::string_view p_Key);

// The timed objectives' settings from the ini's texts, as the config load reads them: each in its row's range, its
// default for text that doesn't parse or a key with none, and never both of Time Trial's times 0. Touches no game or
// mod state, so any thread can call it on a copy of the menu's values (FreelancerMod::MenuValues).
TimedSettings ReadTimedSettings(const SettingLookup& p_Value);
TimedSettings ReadTimedSettings(const std::map<std::string, std::string>& p_Texts);

const ModSettings& TimersSettings();

} // namespace fr
