#pragma once

// The groups and sections of the Settings tabs (SettingsTable.h) that not every mod has.

#include "SettingsTable.h"

namespace fr {

namespace sections {

inline constexpr SettingSection WeaponsGear {"Weapons & gear", {}};
inline constexpr SettingSection Maps {"Maps", {}};
inline constexpr SettingSection Guards {"Guards & AI", {}};
inline constexpr SettingSection ObjectivesMoney {"Objectives & money", {}};
inline constexpr SettingSection Safehouse {"Safehouse", {}};
// Essentials: the quality-of-life rows by what they touch. Free items has no intro: its group's shows there.
inline constexpr SettingSection FreeItems {"Free items", {}};
inline constexpr SettingSection UnownedItems {"Items you don't own", "Spot the weapons and tools you don't own yet."};
inline constexpr SettingSection Weapons {"Weapons", "Carry some weapons more easily."};
inline constexpr SettingSection MissionsObjectives {
    "Missions & Objectives", "Fixes and small helps for missions, prestige objectives and showdowns."};
// The small editions. The feature's section says what the mod does: the Randomizer says it in the feature's switch,
// which they don't have.
inline constexpr SettingSection Places {"Where it works",
                                        "Never runs in elusive targets, sniper missions or player-made contracts."};
inline constexpr SettingSection Backup {
    "Backup",
    "When a guard radios in a noise and 47 takes him down before he's done checking, another guard may come."};
inline constexpr SettingSection Footsteps {"Footsteps", "Guards hear 47's footsteps and come to check."};

} // namespace sections

namespace groups {

// Weapons & gear
inline constexpr SettingGroup Loadout {"Loadout", {}};
inline constexpr SettingGroup Briefcases {"Briefcases", {}};
inline constexpr SettingGroup GearSlots {"Gear slots", {}};
inline constexpr SettingGroup FreeItems {"Free items",
                                         "Start each mission with items you'd otherwise fetch from the safehouse."};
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
inline constexpr SettingGroup Footsteps {"Footsteps", {}};
inline constexpr SettingGroup Backup {"Backup guards", {}};
inline constexpr SettingGroup SickNpcs {"Sick NPCs", {}};
// Objectives & money
inline constexpr SettingGroup ClientReqs {"Common objectives", {}};
inline constexpr SettingGroup Prestige {"Prestige objectives", {}};
inline constexpr SettingGroup Showdowns {"Showdowns", {}};
inline constexpr SettingGroup Money {"Payouts", {}};
inline constexpr SettingGroup Loot {"Loot money", {}};
inline constexpr SettingGroup Safehouse {"Coin, crate, fishing and gear", {}};
// Advanced
inline constexpr SettingGroup Testing {
    "Testing tools",
    "For testing the mod. Leave these off when you play: They change behavior or perform a lot of work "
    "that isn't necessary for normal play."};
// Essentials: each its section's one group, under the section's name.
inline constexpr SettingGroup UnownedItems {"Items you don't own", {}};
inline constexpr SettingGroup Weapons {"Weapons", {}};
inline constexpr SettingGroup MissionsObjectives {"Missions & Objectives", {}};
// The small editions: the mission types the mod runs in (where_*).
inline constexpr SettingGroup Places {"Where it works", {}};

} // namespace groups

} // namespace fr
