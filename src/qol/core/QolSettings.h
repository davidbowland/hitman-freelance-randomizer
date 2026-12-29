#pragma once

// The quality-of-life settings: their rows, groups and words, and Freelancer Essentials' ModSettings. The Randomizer
// has the same rows but gear_slots, and lists them among its own (RandomizerSettings.cpp), with its own words for some.

#include "ModSettings.h"
#include "TimedLimits.h"

#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

namespace sections {

// Essentials: the rows by what they touch. Free items has no intro: its group's shows there.
inline constexpr SettingSection FreeItems {"Free items", {}};
inline constexpr SettingSection UnownedItems {"Items you don't own", "Spot the weapons and tools you don't own yet."};
inline constexpr SettingSection Weapons {"Weapons", "Carry some weapons more easily."};
inline constexpr SettingSection MissionsObjectives {
    "Missions & Objectives", "Fixes and small helps for missions, prestige objectives and showdowns."};
// No intro either: its group's shows there.
inline constexpr SettingSection TimedObjectives {"Timed objectives", {}};
inline constexpr SettingSection Safehouse {"Safehouse", {}};

} // namespace sections

namespace groups {

inline constexpr SettingGroup FreeItems {"Free items",
                                         "Start each mission with items you'd otherwise fetch from the safehouse."};
inline constexpr SettingGroup Safehouse {"Coin, crate, fishing and gear", {}};
// A fold-out in the Randomizer, which adds its random limits; its section's one group in Essentials.
inline constexpr SettingGroup TimedObjectives {
    "Timed objectives",
    "Time Trial gives you one countdown to kill every target. The others start at their reset time and go back to it "
    "each time you do what the objective asks. At 0:00, the objective fails."};
// Essentials: each its section's one group, under the section's name.
inline constexpr SettingGroup UnownedItems {"Items you don't own", {}};
inline constexpr SettingGroup Weapons {"Weapons", {}};
inline constexpr SettingGroup MissionsObjectives {"Missions & Objectives", {}};
// Under Advanced, after the logs.
inline constexpr SettingGroup Testing {
    "Testing tools",
    "For testing the mod. Leave these off when you play: They change behavior or perform a lot of work "
    "that isn't necessary for normal play."};

} // namespace groups

// Every quality-of-life row, in Essentials' groups and words. gear_slots is Essentials' alone.
std::span<const SettingInfo> QolRows();
// The plain names of those rows' choices.
std::vector<SettingChoiceName> QolChoiceNames();
// SettingStartValue for QolRows.
std::optional<std::string> QolStartValue(std::string_view p_Key);

// The timed objectives' settings from the ini's texts, as the config load reads them: each in its row's range, its
// default for text that doesn't parse or a key with none, and never both of Time Trial's times 0. Touches no game or
// mod state, so any thread can call it on a copy of the menu's values (FreelancerMod::MenuValues).
TimedSettings ReadTimedSettings(const SettingLookup& p_Value);
TimedSettings ReadTimedSettings(const std::map<std::string, std::string>& p_Texts);

// Words for the two mods that run these features, which both show in the safehouse.
// check_for_updates' help: where the update notice shows.
extern const std::string_view kQolUpdateHelp;
// The next load's words: a safehouse visit is one.
SettingTimingWords QolLoadWords();
// The Logs group's intro. p_ModName: the mod's file name (EditionInfo::modName); p_Holds: what else its log may hold of
// the player's ("items, win times and file paths on your PC").
SettingIntroOverride QolLogsIntro(std::string_view p_ModName, std::string_view p_Holds);

const ModSettings& EssentialsSettings();

} // namespace fr
