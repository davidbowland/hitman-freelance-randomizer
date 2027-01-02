#pragma once

// The log topics (LogTopics.h) of the quality-of-life features (Randomizer and Essentials). The Randomizer's own
// features write to them too, so what each covers is worded for both.
// probe_npc_item_labels_all (Testing tools) has no lines of its own: it changes what the NPC item labels show, and
// their "npc labels:" lines stay under log_loadout.

#include "LogTopics.h"

namespace fr {

namespace topics {

// Random loadout, free items, lockpick when you bring none, gear put away.
inline constinit LogTopic Loadout {"log_loadout"};
// Supplier steering and force pick, supply crate items and guns.
inline constinit LogTopic SupplierCrates {"log_supplier_crates"};
// Weapon rarities, holstering, melee in briefcases, legal sniper rifles.
inline constinit LogTopic Weapons {"log_weapons"};
// The prestige card shuffle, the Arrange Meeting fix.
inline constinit LogTopic PrestigeCards {"log_prestige_cards"};
// Payouts and loot amounts set, loot paid, merces gains, read faults, death penalties.
inline constinit LogTopic Money {"log_money"};
// The mission details kept on the safehouse's screen, the bird's nest coin, the supply crate's coin, the fishing
// script, gear slots and the showdown selection.
inline constinit LogTopic Safehouse {"log_safehouse"};

} // namespace topics

} // namespace fr
