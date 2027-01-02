#pragma once

// The rows only Freelancer Randomizer has, and its groups and sections. RandomizerSettings.cpp lists them with the rows
// it shares with the other mods.

#include "SettingsTable.h"

#include <span>

namespace fr {

namespace sections {

inline constexpr SettingSection WeaponsGear {"Weapons & gear", {}};
inline constexpr SettingSection Maps {"Maps", {}};
inline constexpr SettingSection Guards {"Guards & AI", {}};
inline constexpr SettingSection ObjectivesMoney {"Objectives & money", {}};

} // namespace sections

namespace groups {

// Weapons & gear
inline constexpr SettingGroup Loadout {"Loadout", {}};
inline constexpr SettingGroup Briefcases {"Briefcases", {}};
inline constexpr SettingGroup GearSlots {"Gear slots", {}};
inline constexpr SettingGroup Supplier {"Supplier", {}};
inline constexpr SettingGroup Crates {"Supply crates", {}};
inline constexpr SettingGroup Rarity {"Weapon rarity", {}};
inline constexpr SettingGroup WeaponsMisc {"Miscellaneous", {}};
// Maps
inline constexpr SettingGroup Variants {"Map variants", {}};
inline constexpr SettingGroup Starts {
    "Starting locations",
    "Where 47 starts each mission. Freelancer picks a starting location; these settings can start him "
    "blended in at a bench, railing or table instead, or spread his starts evenly. With both off, "
    "47 always starts where Freelancer puts him."};
inline constexpr SettingGroup Doors {"Doors & locks", {}};
inline constexpr SettingGroup Targets {"Possible targets", {}};
inline constexpr SettingGroup Enforcers {"Enforcers", {}};
// Guards & AI
inline constexpr SettingGroup Dials {"AI difficulty", {}};
inline constexpr SettingGroup Senses {"Guard senses", {}};
inline constexpr SettingGroup SickNpcs {"Sick NPCs", {}};
inline constexpr SettingGroup Bumping {"Bumping into NPCs", {}};
// Objectives & money
inline constexpr SettingGroup ClientReqs {"Common objectives", {}};
inline constexpr SettingGroup Prestige {"Prestige objectives", {}};
inline constexpr SettingGroup Showdowns {"Showdowns", {}};
inline constexpr SettingGroup Money {"Payouts", {}};
inline constexpr SettingGroup Loot {"Loot money", {}};

} // namespace groups

// In the order the tab shows them, group by group.
std::span<const SettingInfo> RandomizerRows();

} // namespace fr
