#include "SettingsTable.h"

#include "GearSlots.h"
#include "SettingGroups.h"
#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <set>

namespace fr {

namespace {

using T = SettingType;
constexpr SettingApplies kRestart = SettingApplies::Restart;
constexpr SettingApplies kNextSyndicate = SettingApplies::NextSyndicate;
constexpr SettingApplies kNow = SettingApplies::Now;

// The same names as fr::VariantForceNames (test_variants checks it): the
// variants A-Z by their settings label, as the Map variants group lists them.
constexpr std::string_view kVariantForces =
    "|none|the_mutiny|the_ex_dictator|the_food_critic|the_infiltrator|the_source|the_veteran"
    "|the_warlord|lust|the_drop|liability|gluttony|the_rage|the_splitter"
    "|the_bookkeeper|the_chameleon|the_mercenary|garden_show|sloth|collector|harbinger"
    "|procurers|the_ascensionist|herbalist_party|patient_zero"
    "|snow_festival|the_controller|the_fugitive|reflection|the_surgeons|appraiser"
    "|stowaway|the_wizard|the_angel_of_death|the_entertainer|the_extractor|the_fixer"
    "|the_gunrunner|envy"
    "|heartbreaker|iconoclast|a_silver_tongue|the_undying|the_undying_returns|illusions_of_grandeur|holiday_hoarders"
    "|the_banker|the_black_hat|the_blackmailer|the_broker|the_chef|the_director|the_forger"
    "|the_identity_thief|the_paparazzo|the_pharmacist|the_sensation|embrace_of_the_serpent|revolutionary"
    "|landslide|tod_ebola_night|the_bad_boy|the_congressman|the_deceivers|the_enforcer|the_guru|lighting_copperhead"
    "|the_prince|the_twin|the_wildcard|a_bitter_pill|serial_killer";

// The rows leave out the trailing fields they don't use (lockedBy, lockedNote, soloLabel, soloHelp, smallLabel,
// smallHelp, smallParent, checkbox): their defaults are meant.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
// clang-format off
constexpr std::array kTable = {
    // --- General --------------------------------------------------------------------------------------------------
    SettingInfo {"enabled", &groups::General, "Mod enabled",
        "Turns the whole mod on or off. Off: the mod changes nothing in the game.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kRestart, {}},
    SettingInfo {"check_for_updates", &groups::General, "Check for updates",
        "At each game start, the mod asks GitHub whether a newer version is out and, if so, tells you in the "
        "safehouse and in this window. Nothing is downloaded unless you choose to update.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kNow, {}, {}, {}, {}, {}, {},
        // The small editions' players may never visit the safehouse.
        "At each game start, the mod asks GitHub whether a newer version is out and, if so, tells you at the main "
        "menu, in the safehouse and in this window. Nothing is downloaded unless you choose to update."},
    SettingInfo {"update_channel", &groups::General, "Update channel",
        "Stable: only stable releases. Beta: every change as soon as it's released, for fixes and features sooner, "
        "with a little more risk. Switching from Beta to Stable downloads and installs the newest stable release at "
        "once if your version is newer, and it runs from the next game start.",
        T::Choice, "stable", 0, 0, 0, false, "stable|beta", "check_for_updates", kNow, {}},
    SettingInfo {"auto_update", &groups::General, "Install updates automatically",
        "Downloads and installs a new version when one is found; it runs from the next game start.",
        T::Bool, "false", 0, 0, 0, false, {}, "check_for_updates", kNow, {}},

    // --- Weapons & gear: Loadout ----------------------------------------------------------------------------------
    SettingInfo {"random_loadout", &groups::Loadout, "Random loadout",
        "Fills your empty gear slots with items you own: a lockpick, then what your prestige and common objectives "
        "need, then random items that fit. Gear wall items are on loan, so they return to the wall even if 47 drops "
        "them or fails the mission. Freelancer tools aren't: lose one or use it up, and it's gone.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"random_loadout_holsterable_only", &groups::Loadout, "Holsterable items only",
        "The loadout never packs an item that comes in a briefcase, such as a rifle or a long melee weapon. Off: it "
        "may pack one.",
        T::Bool, "false", 0, 0, 0, false, {}, "random_loadout", {}, {}},
    SettingInfo {"random_loadout_objective_items", &groups::Loadout, "Items for objectives",
        "The loadout packs what the chosen prestige objective needs, then what the common objectives need (the "
        "one that pays most in that mission first), right after the lockpick. Off: it skips these, and random "
        "items fill the slots left (a no-firearms objective still keeps guns out).",
        T::Bool, "true", 0, 0, 0, false, {}, "random_loadout", {}, {}},
    SettingInfo {"random_loadout_lockpick_first", &groups::Loadout, "Lockpick first",
        "The loadout's first pick is your own lockpick from the gear wall: the Lockpick Mk III, or else the "
        "Collector's Lockpick. It skips this if you packed a lockpick. Off: you get a lockpick only if the random "
        "fill picks one.",
        T::Bool, "true", 0, 0, 0, false, {}, "random_loadout", {}, {}},
    SettingInfo {"npc_item_labels", &groups::Loadout, "Label NPCs carrying items you don't own",
        "Shows a label over any nearby NPC carrying a weapon or tool you could keep but don't own yet.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"npc_item_labels_range", &groups::Loadout, "Label range",
        "How far from 47 an NPC can be and still get a label, in steps of 5 m.", T::Number, "20", 5, 50, 5, false, {},
        "npc_item_labels", {}, "m"},
    SettingInfo {"npc_item_labels_keys", &groups::Loadout, "Also label keys you don't have",
        "The labels also name the keys and keycards NPCs carry, except any that 47 carries now.",
        T::Bool, "true", 0, 0, 0, false, {}, "npc_item_labels", {}, {}},
    SettingInfo {"pickup_notice", &groups::Loadout, "Show notification when picking up an unowned weapon or tool",
        "When 47 picks up a weapon or tool you could keep but don't own, \"UNOWNED WEAPON\" or \"UNOWNED TOOL\" "
        "appears above its name for 3 seconds. The same item won't trigger it again for 5 minutes.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Weapons & gear: Briefcases -------------------------------------------------------------------------------
    // Not locked by Holsterable items only: the briefcase you pack yourself still gets its case.
    SettingInfo {"random_loadout_briefcase_chance", &groups::Briefcases, "Random briefcase chance",
        "How often your briefcase becomes another model, a flower bouquet or a leather bag. Melee weapons never go "
        "in a bouquet or bag.",
        T::Int, "95", 0, 100, 5, false, {}, "random_loadout", {}, "%"},
    SettingInfo {"random_loadout_briefcase_exclude", &groups::Briefcases, "Never pick",
        "Check what Random briefcase chance must never pick. It picks from the rest with the same odds. At least one "
        "must stay unchecked.",
        T::List, "", 0, 0, 0, false, {}, "random_loadout", {}, {}},
    SettingInfo {"long_melee_briefcase", &groups::Briefcases, "Long melee weapons fit in a briefcase",
        "47 can put long melee weapons in a briefcase, such as the croquet mallet, katana, baseball bat, shovel and "
        "golf club. Other cases, remote detonators, cameras and radios still don't fit.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Weapons & gear: Gear slots -------------------------------------------------------------------------------
    SettingInfo {"random_gear_slots", &groups::GearSlots, "Random gear slots",
        "Each syndicate gives you a random number of gear slots, between Fewest and Most gear slots, instead of the "
        "number you've earned. If you're over the number, the safehouse makes you drop gear before you leave. Off: "
        "the game's own number.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"random_gear_slots_min", &groups::GearSlots, "Fewest gear slots",
        "The fewest gear slots a syndicate can give you. Changing it can change the number for the syndicate you're "
        "playing. Set both to the same number to get it every time.",
        T::Int, "12", kGearSlotsMin, kGearSlotsMax, 1, false, {}, "random_gear_slots", {}, {}},
    SettingInfo {"random_gear_slots_max", &groups::GearSlots, "Most gear slots",
        "The most gear slots a syndicate can give you. Below Fewest gear slots, it counts as Fewest gear slots. "
        "Changing it can change the number for the syndicate you're playing.",
        T::Int, "18", kGearSlotsMin, kGearSlotsMax, 1, false, {}, "random_gear_slots", {}, {}},

    // --- Weapons & gear: Free items -------------------------------------------------------------------------------
    SettingInfo {"grant_coin", &groups::FreeItems, "Free coin (bird's nest)",
        "Saves you a trip to the bird's nest: 47 starts with a Classic Coin if he has no coin. It lasts one mission "
        "and takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"grant_fish", &groups::FreeItems, "Free fish (fishing)",
        "Saves you a fishing trip: 47 starts with a Fish if he has none. It lasts one mission and takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"grant_lethal_poison", &groups::FreeItems, "Free lethal poison (shack distilled mushroom)",
        "Saves you distilling mushrooms in the shack: 47 starts with a Lethal Poison Vial if he has no lethal "
        "poison. It lasts one mission and takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"grant_makeshift_explosive", &groups::FreeItems, "Free makeshift explosive (garage explosive bench)",
        "Saves you a trip to the garage's explosive bench: 47 starts with a makeshift explosive if he has none. It "
        "lasts one mission and takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    // A checkbox: checked writes "nails", unchecked "off". The nail count hangs under it.
    SettingInfo {"lockpick_grant", &groups::FreeItems, "Rusty nails when you bring no lockpick",
        "If 47 has no lockpick, he starts with a few Rusty Old Nails, good for one lock each.",
        T::Choice, "nails", 0, 0, 0, false, "off|nails", {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, true},
    SettingInfo {"lockpick_nails", &groups::FreeItems, "Rusty nails given",
        "How many Rusty Old Nails 47 gets.",
        T::Int, "5", 1, 20, 1, false, {}, "lockpick_grant", {}, {}},

    // --- Weapons & gear: Supplier ---------------------------------------------------------------------------------
    SettingInfo {"supplier_steer", &groups::Supplier, "Even odds on new guns",
        "Each of the supplier's gun slots offers only guns you don't own, each equally likely.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"supplier_steer_gear", &groups::Supplier, "Even odds on new gear",
        "Each of the supplier's other slots (tools, explosives, poisons, distractions, melee) offers only items "
        "you don't own, each equally likely.",
        T::Bool, "true", 0, 0, 0, false, {}, "supplier_steer", {}, {}},
    SettingInfo {"supplier_force_pick", &groups::Supplier, "Fill empty gun slots",
        "When a supplier's gun slot would come up empty, it offers a gun you don't own, if he has one.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"supplier_small_zone", &groups::Supplier, "Small supplier busy zones",
        "A supplier won't deal while someone stands in the area around him. This shrinks every supplier's area to "
        "the size of the smallest one in the game, so passers-by bother him less. Off: each supplier keeps his own "
        "area.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Weapons & gear: Supply crates ----------------------------------------------------------------------------
    // Gun crates.
    SettingInfo {"crate_guns", &groups::Crates, "Guns in supply crates",
        "Crates can offer a gun you don't own, alone in its crate. With New items in supply crates off, only the 13 "
        "guns the game already puts in crates can appear.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"crate_gun_chance", &groups::Crates, "Gun crate chance",
        "The percent chance that an opened crate offers a gun you don't own, alone.",
        T::Int, "5", 0, 100, 5, false, {}, "crate_guns", {}, "%"},
    SettingInfo {"crate_guns_share", &groups::Crates, "Gun odds in a gun crate",
        "How often a gun crate offers a gun rather than merces. Does nothing while New items in supply crates is on.",
        T::Int, "80", 0, 100, 5, false, {}, "crate_guns", {}, "%"},
    SettingInfo {"crate_guns_mult_common", &groups::Crates, "Common gun odds",
        "Multiplies how often a gun crate offers a common gun (the game's weight: 70).", T::Number, "1", 0, 50, 0.5,
        true, {}, "crate_guns", {}, "x"},
    SettingInfo {"crate_guns_mult_rare", &groups::Crates, "Rare gun odds",
        "Multiplies how often a gun crate offers a rare gun (the game's weight: 20).", T::Number, "2", 0, 50, 0.5,
        true, {}, "crate_guns", {}, "x"},
    SettingInfo {"crate_guns_mult_epic", &groups::Crates, "Epic gun odds",
        "Multiplies how often a gun crate offers an epic gun (the game's weight: 9).", T::Number, "5", 0, 50, 0.5,
        true, {}, "crate_guns", {}, "x"},
    SettingInfo {"crate_guns_mult_legendary", &groups::Crates, "Legendary gun odds",
        "Multiplies how often a gun crate offers a legendary gun (the game's weight: 1).", T::Number, "25", 0, 50,
        0.5, true, {}, "crate_guns", {}, "x"},

    // Item crates.
    SettingInfo {"crate_items", &groups::Crates, "New items in supply crates",
        "Most crates offer three random items from the crates, the supplier and the map. Others offer a gun, "
        "Freelancer tools or only merces, at the odds below. A staff or other large item comes alone. No crate "
        "offers something you already own.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"crate_all_tools_chance", &groups::Crates, "Tool crate chance",
        "The percent chance that a crate offers up to three Freelancer tools you don't own. If fewer are left, "
        "other items fill the rest. If the gun, tool and merces chances add up to more than 100, all three are "
        "scaled down to fit.",
        T::Int, "10", 0, 100, 5, false, {}, "crate_items", {}, "%"},
    SettingInfo {"crate_merces_chance", &groups::Crates, "Merces crate chance",
        "The percent chance that a crate holds only merces. With Random loot money on, the amount follows its "
        "supply crate range.",
        T::Int, "5", 0, 100, 5, false, {}, "crate_items", {}, "%"},
    SettingInfo {"crate_level_items", &groups::Crates, "Items found around the level",
        "Crates can also offer things lying around the map, such as keys, keycards and tools. Guns, money, "
        "briefcases and story items never come this way. Needs New items in supply crates.",
        T::Bool, "true", 0, 0, 0, false, {}, "crate_items", {}, {}},
    SettingInfo {"crate_items_unloaded", &groups::Crates, "Items from beyond the map",
        "Gun and tool crates can offer any gun or Freelancer tool you don't own, even one that isn't on this map. "
        "Needs New items in supply crates.",
        T::Bool, "true", 0, 0, 0, false, {}, "crate_items", {}, {}},
    SettingInfo {"crate_even_boxes", &groups::Crates, "Same-size selection boxes",
        "With New items in supply crates on: the box that marks the crate item you are looking at is the same "
        "size for every item and sits on the item, instead of keeping the size of whatever the crate held there "
        "before. Off: each box keeps the size the game gives it.",
        T::Bool, "true", 0, 0, 0, false, {}, "crate_items", {}, {}},

    // --- Weapons & gear: Weapon rarity ----------------------------------------------------------------------------
    SettingInfo {"weapon_rarity", &groups::Rarity, "Shuffle weapon rarities",
        "Each syndicate shuffles the firearms' rarities. Each rarity keeps its number of guns, except that one more "
        "gun can become epic so that at least one unsilenced pistol is epic. The safehouse gear wall shows the new "
        "rarities.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"weapon_rarity_keep_min", &groups::Rarity, "Smallest share unchanged",
        "The smallest percent of firearms that keep their rarity. Each syndicate draws a percent between this and "
        "Largest share unchanged.",
        T::Int, "5", 0, 100, 5, false, {}, "weapon_rarity", {}, "%"},
    SettingInfo {"weapon_rarity_keep_max", &groups::Rarity, "Largest share unchanged",
        "The largest percent of firearms that keep their rarity.",
        T::Int, "15", 0, 100, 5, false, {}, "weapon_rarity", {}, "%"},
    SettingInfo {"weapon_rarity_capacity", &groups::Rarity, "Slot cost follows rarity",
        "A gun costs one gear slot less for each step its rarity goes up, and one more for each step down.",
        T::Bool, "true", 0, 0, 0, false, {}, "weapon_rarity", {}, {}},

    // --- Weapons & gear: Miscellaneous ----------------------------------------------------------------------------
    SettingInfo {"holster_long_melee", &groups::WeaponsMisc, "Holster long melee weapons",
        "47 can carry long melee weapons on his back, such as the croquet mallet, a baseball bat, an axe, a shovel or "
        "a cane. Ones that are legal to carry may start there instead of in a briefcase.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"concealable_mace", &groups::WeaponsMisc, "Holsterable mace",
        "47 can holster the mace, so it no longer comes in a briefcase.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"guard_weapons", &groups::WeaponsMisc, "Random guard weapons",
        "In Freelancer missions, guards carrying a pistol, SMG, assault rifle or shotgun get a random weapon from "
        "the ones their outfit allows. Assassins keep their own gun.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"legal_sniper_rifles", &groups::WeaponsMisc, "Sniper rifles legal where guns are",
        "In a disguise that lets 47 carry a gun openly, such as most guards', a sniper rifle in his hands is legal "
        "too, not only in the few disguises that already allow one.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Maps: Map variants ---------------------------------------------------------------------------------------
    SettingInfo {"variants", &groups::Variants, "Map variants",
        "Missions on 18 maps, from Paris to Ambrose Island, can take on the look of a bonus mission, special "
        "assignment, escalation or elusive target. Set the odds below; the normal map gets the rest. "
        "Raising one chance lowers the others for that map once they would pass 100%.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"variant_force", &groups::Variants, "Force a variant",
        "Every mission on the chosen variant's map gets that variant, whatever the chances say (a variant marked * "
        "is used only in regular missions, never in showdowns). \"Every map stays normal\" turns all variants off; \"Off: the chances decide\" "
        "uses the chances again.",
        T::Choice, "", 0, 0, 0, false, kVariantForces, "variants", {}, {}},
    SettingInfo {"full_map_variants", &groups::Variants, "Full map variants",
        "Some variants, such as Sapienza: Landslide, need map files the mod builds from your game's own files when "
        "the game starts (the first time, and again after a game or mod update, it takes a few seconds). Off: the mod "
        "removes those files at the next start and those variants never come up. To uninstall the mod, turn this "
        "off and restart the game once first.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kRestart, {}},
    SettingInfo {"variant_chance_the_mutiny", &groups::Variants, "Ambrose Island: The Mutiny",
        "Percent of Ambrose Island missions played in The Mutiny's flashback: the island in its pirate days, with "
        "its people and its starting points. It changes who is on the map and where NPCs can walk. The flashback's "
        "people take most of the targets' places, and many safes, stashes and money mules move to spots near those "
        "people. The one exit is the boat at the dock. The Mutiny's story is off: no Diana lines, objectives or "
        "treasure hunt. Not in showdowns.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_ex_dictator", &groups::Variants, "Bangkok: The Ex-Dictator",
        "Percent of Bangkok missions with the cast of the elusive target The Ex-Dictator.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_food_critic", &groups::Variants, "Bangkok: The Food Critic",
        "Percent of Bangkok missions with the cast of the elusive target The Food Critic.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_infiltrator", &groups::Variants, "Bangkok: The Infiltrator",
        "Percent of Bangkok missions with the cast, layout and story of the elusive target The Infiltrator.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_source", &groups::Variants, "Bangkok: The Source",
        "Percent of Bangkok missions that load all of The Source: night, the Zika outbreak and its NPCs.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_veteran", &groups::Variants, "Bangkok: The Veteran",
        "Percent of Bangkok missions with the cast of The Veteran, a Sarajevo Six bonus mission.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_warlord", &groups::Variants, "Bangkok: The Warlord",
        "Percent of Bangkok missions with the cast of the elusive target The Warlord.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_lust", &groups::Variants, "Berlin: Lust",
        "Percent of Berlin missions with the cast and layout of the Seven Deadly Sins escalation Lust.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_drop", &groups::Variants, "Berlin: The Drop",
        "Percent of Berlin missions during the rave of The Drop: club lights, a DJ, ravers, a bouncer and more "
        "guards.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_liability", &groups::Variants, "Berlin: The Liability",
        "Percent of Berlin missions with the cast of the elusive target The Liability.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_gluttony", &groups::Variants, "Chongqing: Gluttony",
        "Percent of Chongqing missions with the cast and layout of the Seven Deadly Sins escalation Gluttony.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_rage", &groups::Variants, "Chongqing: The Rage",
        "Percent of Chongqing missions with the streets of The Rage: Sully Bowden, his guards, and fences and "
        "barriers around the block.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_splitter", &groups::Variants, "Chongqing: The Splitter",
        "Percent of Chongqing missions with the training camp, cast and story of the elusive target The Splitter.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_bookkeeper", &groups::Variants, "Colorado: The Bookkeeper",
        "Percent of Colorado missions with the cast of the elusive target The Bookkeeper.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_chameleon", &groups::Variants, "Colorado: The Chameleon",
        "Percent of Colorado missions with the cast of the elusive target The Chameleon.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_mercenary", &groups::Variants, "Colorado: The Mercenary",
        "Percent of Colorado missions with the cast of The Mercenary, a Sarajevo Six bonus mission.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_garden_show", &groups::Variants, "Dartmoor: Garden Show",
        "Percent of Dartmoor missions during the Dartmoor Garden Show: themed gardens, a crowd of visitors and four "
        "garden contestants, under the show's own sky. A garden may cover a safe, a stash or the supplier. Not "
        "in showdowns: the show closes the mansion where the suspects stand.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_sloth", &groups::Variants, "Dartmoor: Sloth",
        "Percent of Dartmoor missions with the cast and layout of the Seven Deadly Sins escalation Sloth. Not in "
        "showdowns: it removes the showdown's start and most of its people.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_collector", &groups::Variants, "Dartmoor: The Collector",
        "Percent of Dartmoor missions with the cast of the elusive target The Collector.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_harbinger", &groups::Variants, "Dartmoor: The Harbinger",
        "Percent of Dartmoor missions with the lab, party, guests and story of the elusive target The Harbinger. Lab "
        "doors, door sensors and an airlock may block a route, an exit or the supplier.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_procurers", &groups::Variants, "Dartmoor: The Procurers",
        "Percent of Dartmoor missions with the cast and layout of the elusive target The Procurers.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_ascensionist", &groups::Variants, "Dubai: The Ascensionist",
        "Percent of Dubai missions with the cast, layout and story of the elusive target The Ascensionist.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_herbalist_party", &groups::Variants, "Haven: The Herbalist",
        "Percent of Haven missions with the party, guests, staff and story of the elusive target The Herbalist.",
        T::Int, "45", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_patient_zero", &groups::Variants, "Hokkaido: Patient Zero",
        "Percent of Hokkaido missions played in Patient Zero's outbreak: the quarantined hospital with its biosuit "
        "staff, doctors and quarantine guards, and the outbreak's lighting. Nobody gets infected. Some hospital "
        "doors become keycard doors, which may block a route. Not in showdowns.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_snow_festival", &groups::Variants, "Hokkaido: Snow Festival",
        "Percent of Hokkaido missions during the snow festival: garden lamps, light strings, snow sculptures and "
        "food stalls.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_controller", &groups::Variants, "Hokkaido: The Controller",
        "Percent of Hokkaido missions with the cast of The Controller, a Sarajevo Six bonus mission.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_fugitive", &groups::Variants, "Hokkaido: The Fugitive",
        "Percent of Hokkaido missions with the cast of the elusive target The Fugitive.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_reflection", &groups::Variants, "Hokkaido: The Reflection",
        "Percent of Hokkaido missions with the diner, stage, guests and story of the elusive target The Reflection.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_surgeons", &groups::Variants, "Hokkaido: The Surgeons",
        "Percent of Hokkaido missions with the cast of the elusive target The Surgeons.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_appraiser", &groups::Variants, "Isle of Sgail: The Appraiser",
        "Percent of Isle of Sgail missions with the cast of the elusive target The Appraiser.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_stowaway", &groups::Variants, "Isle of Sgail: The Stowaway",
        "Percent of Isle of Sgail missions with the cast of the elusive target The Stowaway.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_wizard", &groups::Variants, "Isle of Sgail: The Wizard",
        "Percent of Isle of Sgail missions with the cast, layout and story of the elusive target The Wizard.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_angel_of_death", &groups::Variants, "Marrakesh: The Angel of Death",
        "Percent of Marrakesh missions with the cast of the elusive target The Angel of Death.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_entertainer", &groups::Variants, "Marrakesh: The Entertainer",
        "Percent of Marrakesh missions played on the night level, as in the elusive target mission The "
        "Entertainer: the night bazaar and shisha café with their people, plus the target and his bodyguards. The "
        "consulate and the school are closed. Not in showdowns.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_extractor", &groups::Variants, "Marrakesh: The Extractor",
        "Percent of Marrakesh missions with the cast of The Extractor, a Sarajevo Six bonus mission.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_fixer", &groups::Variants, "Marrakesh: The Fixer",
        "Percent of Marrakesh missions with the cast of the elusive target The Fixer.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_gunrunner", &groups::Variants, "Marrakesh: The Gunrunner",
        "Percent of Marrakesh missions with the cast of the elusive target The Gunrunner.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_envy", &groups::Variants, "Mendoza: Envy",
        "Percent of Mendoza missions with the cast and layout of the Seven Deadly Sins escalation Envy.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_heartbreaker", &groups::Variants, "Mendoza: The Heartbreaker",
        "Percent of Mendoza missions with the cast and layout of the elusive target The Heartbreaker.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_iconoclast", &groups::Variants, "Mendoza: The Iconoclast",
        "Percent of Mendoza missions with the cast of the elusive target The Iconoclast.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_a_silver_tongue", &groups::Variants, "Miami: A Silver Tongue",
        "Percent of Miami missions with the cast and layout of the special assignment A Silver Tongue.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_undying", &groups::Variants, "Miami: The Undying",
        "Percent of Miami missions with the cast, layout and story of the elusive target The Undying.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_undying_returns", &groups::Variants, "Miami: The Undying Returns",
        "Percent of Miami missions with the cast, layout and story of the elusive target The Undying Returns.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_illusions_of_grandeur", &groups::Variants, "Mumbai: Illusions of Grandeur",
        "Percent of Mumbai missions with the cast and layout of the special assignment Illusions of Grandeur. One "
        "area is closed off.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_holiday_hoarders", &groups::Variants, "Paris: Holiday Hoarders",
        "Percent of Paris missions at Christmas, as in Holiday Hoarders.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_banker", &groups::Variants, "Paris: The Banker",
        "Percent of Paris missions with the cast, layout and story of the elusive target The Banker.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_black_hat", &groups::Variants, "Paris: The Black Hat",
        "Percent of Paris missions with the cast of the elusive target The Black Hat.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_blackmailer", &groups::Variants, "Paris: The Blackmailer",
        "Percent of Paris missions with the cast of the elusive target The Blackmailer.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_broker", &groups::Variants, "Paris: The Broker",
        "Percent of Paris missions with the cast of the elusive target The Broker.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_chef", &groups::Variants, "Paris: The Chef",
        "Percent of Paris missions with the cast of the elusive target The Chef.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_director", &groups::Variants, "Paris: The Director",
        "Percent of Paris missions with the cast of The Director, a Sarajevo Six bonus mission.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_forger", &groups::Variants, "Paris: The Forger",
        "Percent of Paris missions with the cast of the elusive target The Forger.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_identity_thief", &groups::Variants, "Paris: The Identity Thief",
        "Percent of Paris missions with the cast of the elusive target The Identity Thief.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_paparazzo", &groups::Variants, "Paris: The Paparazzo",
        "Percent of Paris missions with the cast of the elusive target The Paparazzo.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_pharmacist", &groups::Variants, "Paris: The Pharmacist",
        "Percent of Paris missions with the cast of the elusive target The Pharmacist.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_sensation", &groups::Variants, "Paris: The Sensation",
        "Percent of Paris missions with the cast of the elusive target The Sensation.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_embrace_of_the_serpent", &groups::Variants, "Santa Fortuna: Embrace of the Serpent",
        "Percent of Santa Fortuna missions with the cast and layout of the special assignment Embrace of the Serpent.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_revolutionary", &groups::Variants, "Santa Fortuna: The Revolutionary",
        "Percent of Santa Fortuna missions with the cast of the elusive target The Revolutionary.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_landslide", &groups::Variants, "Sapienza: Landslide",
        "Percent of Sapienza missions played on Landslide's level: the evening concert with its stage, crowd and "
        "lamps. Villa Caruso is closed. Not in showdowns.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_tod_ebola_night", &groups::Variants, "Sapienza: The Author",
        "Percent of Sapienza missions played on The Author's level: Craig Black's night-time book signing by the "
        "church, with its people. Villa Caruso is closed. Not in showdowns.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_bad_boy", &groups::Variants, "Sapienza: The Bad Boy",
        "Percent of Sapienza missions played on The Icon's movie set at night with Bartholomew Argus and his "
        "people, as in the elusive target mission The Bad Boy. Not in showdowns.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_congressman", &groups::Variants, "Sapienza: The Congressman",
        "Percent of Sapienza missions with the cast of the elusive target The Congressman.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_deceivers", &groups::Variants, "Sapienza: The Deceivers",
        "Percent of Sapienza missions with the cast of the elusive target The Deceivers, which brings The "
        "Congressman and The Guru together.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_enforcer", &groups::Variants, "Sapienza: The Enforcer",
        "Percent of Sapienza missions with the cast of The Enforcer, a Sarajevo Six bonus mission.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_guru", &groups::Variants, "Sapienza: The Guru",
        "Percent of Sapienza missions with the cast of the elusive target The Guru.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_lighting_copperhead", &groups::Variants, "Sapienza: The Icon",
        "Percent of Sapienza missions played on The Icon's level: Dino Bosco's night-time film shoot on the movie "
        "set. Only the set is open, so most places move onto it. Not in showdowns.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_prince", &groups::Variants, "Sapienza: The Prince",
        "Percent of Sapienza missions with the cast of the elusive target The Prince.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_twin", &groups::Variants, "Sapienza: The Twin",
        "Percent of Sapienza missions with the cast of the elusive target The Twin.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_the_wildcard", &groups::Variants, "Sapienza: The Wildcard",
        "Percent of Sapienza missions with the cast of the elusive target The Wildcard.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_a_bitter_pill", &groups::Variants, "Whittleton Creek: A Bitter Pill",
        "Percent of Whittleton Creek missions with the cast and layout of the special assignment A Bitter Pill.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%"},
    SettingInfo {"variant_chance_serial_killer", &groups::Variants, "Whittleton Creek: The Serial Killer",
        "Percent of Whittleton Creek missions with the cast of the elusive target The Serial Killer, in daylight.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%"},

    // --- Maps: Starting locations --------------------------------------------------------------------------------
    SettingInfo {"even_starting_locations", &groups::Starts, "Even starting locations",
        "Gives every starting location on the map about the same chance. With Start blended in on, each bench, "
        "railing and bar table spot counts too: with 4 starting locations and 4 blend spots, 47 starts blended in "
        "half the time. Showdowns never use the blend spots.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"blend_starts", &groups::Starts, "Start blended in",
        "Some missions start with 47 already blended in at a bench, railing or bar table, in his suit. Not in "
        "showdowns or on some map variants.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"blend_start_chance", &groups::Starts, "Blend start chance",
        "Percent of missions that start 47 blended in, on maps that have such spots. Ignored while Even starting "
        "locations is on.",
        T::Int, "35", 0, 100, 5, false, {}, "blend_starts", {}, "%",
        "even_starting_locations", "Set by Even starting locations"},

    // --- Maps: Doors & locks --------------------------------------------------------------------------------------
    SettingInfo {"door_locks", &groups::Doors, "Shuffle door locks",
        "In missions and showdowns, the mod unlocks some locked doors you could pick open and locks as many "
        "unlocked ones. It leaves keycard and keypad doors alone, and keys still open the same doors.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"door_locks_share_min", &groups::Doors, "Fewest swapped",
        "Each mission swaps a random share of its locked doors, between this percent and Most swapped.",
        T::Int, "50", 0, 100, 5, false, {}, "door_locks", {}, "%"},
    SettingInfo {"door_locks_share_max", &groups::Doors, "Most swapped",
        "The most a mission swaps, in percent of its locked doors. Below Fewest swapped, it counts as Fewest "
        "swapped. 100: up to all of them.",
        T::Int, "100", 0, 100, 5, false, {}, "door_locks", {}, "%"},

    // --- Maps: Possible targets -----------------------------------------------------------------------------------
    SettingInfo {"target_pool", &groups::Targets, "Shuffle possible targets",
        "Swaps some of the NPCs who can become targets for others, mostly people who walk around, plus some guards. "
        "A new target may be hard or impossible to reach. Not in showdowns.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"target_pool_swap_min", &groups::Targets, "Fewest swapped",
        "Each mission swaps a random share of its possible targets, between this percent and Most swapped.",
        T::Int, "35", 0, 100, 5, false, {}, "target_pool", {}, "%"},
    SettingInfo {"target_pool_swap_max", &groups::Targets, "Most swapped",
        "The most a mission swaps, in percent of its possible targets. Below Fewest swapped, it counts as Fewest "
        "swapped. 100: up to all of them.",
        T::Int, "100", 0, 100, 5, false, {}, "target_pool", {}, "%"},
    SettingInfo {"target_pool_any_guard", &groups::Targets, "Any guard may become a target",
        "On every map, any guard can join the possible targets. Off: only NPCs known to walk around that map can.",
        T::Bool, "true", 0, 0, 0, false, {}, "target_pool", {}, {}},

    // --- Maps: Enforcers ------------------------------------------------------------------------------------------
    SettingInfo {"enforcers", &groups::Enforcers, "Shuffle enforcers",
        "In missions and showdowns, some enforcers hand their role to another NPC of the same kind (guard to "
        "guard, civilian to civilian), so different NPCs see through your disguises. The number of enforcers stays "
        "the same.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"enforcers_share_min", &groups::Enforcers, "Fewest moved",
        "Each mission moves a random share of its enforcers, between this percent and Most moved.",
        T::Int, "55", 0, 100, 5, false, {}, "enforcers", {}, "%"},
    SettingInfo {"enforcers_share_max", &groups::Enforcers, "Most moved",
        "The most a mission moves, in percent of its enforcers. Below Fewest moved, it counts as Fewest moved. "
        "100: up to all of them.",
        T::Int, "90", 0, 100, 5, false, {}, "enforcers", {}, "%"},
    SettingInfo {"enforcers_include_late", &groups::Enforcers, "Include NPCs who arrive later",
        "NPCs who arrive after the mission starts take part, but swap only with each other.",
        T::Bool, "true", 0, 0, 0, false, {}, "enforcers", {}, {}},
    SettingInfo {"enforcers_include_targets", &groups::Enforcers, "Include possible targets",
        "Possible targets may lose or gain the enforcer role.",
        T::Bool, "true", 0, 0, 0, false, {}, "enforcers", {}, {}},
    SettingInfo {"enforcers_include_sentries", &groups::Enforcers, "Include sentries",
        "Checkpoint guards (who frisk you or check invitations) take part.",
        T::Bool, "true", 0, 0, 0, false, {}, "enforcers", {}, {}},
    SettingInfo {"enforcers_any_brick", &groups::Enforcers, "Move across NPC groups",
        "An enforcer with no one to swap with in its own group of NPCs may hand its role to an NPC from another "
        "group.",
        T::Bool, "true", 0, 0, 0, false, {}, "enforcers", {}, {}},

    // --- Guards & AI: AI difficulty -------------------------------------------------------------------------------
    SettingInfo {"dials", &groups::Dials, "Random AI difficulty",
        "Every mission rolls its own hearing, attention, search times, damage and more, usually harder than the "
        "game's. The Status tab shows the results.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"dials_sigma", &groups::Dials, "Spread",
        "How far the random values can stray from the game's values. Higher: bigger swings. 0: no change.",
        T::Number, "0.7", 0, 1.5, 0.05, false, {}, "dials", {}, {}},
    SettingInfo {"dials_lean", &groups::Dials, "Lean toward harder",
        "How much the random values lean toward harder. 0: easier and harder are equally likely. Below 0: they lean "
        "toward easier.",
        T::Number, "0.5", -2, 2, 0.1, false, {}, "dials", {}, {}},
    SettingInfo {"dials_min", &groups::Dials, "Lowest multiplier",
        "The lowest a value can go: 0.5 is half the game's value. Keep it at or below the highest multiplier.",
        T::Number, "0.4", 0.05, 1, 0.05, false, {}, "dials", {}, "x"},
    SettingInfo {"dials_max", &groups::Dials, "Highest multiplier",
        "The highest a value can go: 2 is twice the game's value.",
        T::Number, "3", 1, 5, 0.1, false, {}, "dials", {}, "x"},
    SettingInfo {"dials_off", &groups::Dials, "Values never changed",
        "Check the AI difficulty values that always keep the game's value. The Status tab shows what each one "
        "does.",
        T::List, "", 0, 0, 0, false, {}, "dials", {}, {}},

    // --- Guards & AI: Guard senses --------------------------------------------------------------------------------
    SettingInfo {"sensor_dials", &groups::Senses, "Random guard senses",
        "With Random AI difficulty on: each mission also randomizes how guards see 47 (how far they see, how fast "
        "they react, how long they keep following).",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"sensor_dials_off", &groups::Senses, "Senses never changed",
        "Check the guard senses that always keep the game's value.",
        T::List, "", 0, 0, 0, false, {}, "sensor_dials", {}, {}},

    // --- Guards & AI: Footsteps -----------------------------------------------------------------------------------
    SettingInfo {"footsteps", &groups::Footsteps, "Guards hear footsteps",
        "Guards hear 47 make the movements checked below when he's trespassing or in a hostile area. How far away "
        "they hear him changes each mission.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Footsteps: a heard footstep is investigated (Investigations.h); listed before the movements ---
    SettingInfo {"footsteps_investigate", &groups::Footsteps, "Guards investigate footsteps",
        "A guard who hears 47 trespassing can come over to check instead of only turning to look. At most one check "
        "every 8 seconds, and one every 20 seconds per guard.",
        T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_investigate_chance", &groups::Footsteps, "Investigate chance",
        "How often a guard who hears 47's footsteps comes over to check, instead of only turning to look.",
        T::Int, "70", 0, 100, 5, false, {}, "footsteps_investigate", {}, "%"},
    SettingInfo {"footsteps_crouch_run", &groups::Footsteps, "Crouch running heard",
        "Guards hear 47 crouch running.", T::Bool, "false", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_crouch_walk", &groups::Footsteps, "Crouch walking heard",
        "Guards hear 47 crouch walking. Off by default: crouching is how you sneak.",
        T::Bool, "false", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_run", &groups::Footsteps, "Running heard",
        "Guards hear 47 running.", T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_crouch_walk_slow", &groups::Footsteps, "Slow crouch walking heard",
        "Guards hear 47 crouch walking slowly.", T::Bool, "false", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_walk_slow", &groups::Footsteps, "Slow walking heard",
        "Guards hear 47 walking slowly.", T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_walk", &groups::Footsteps, "Walking heard",
        "Guards hear 47 walking.", T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}},

    // Footstep ranges.
    SettingInfo {"footsteps_walk_range", &groups::Footsteps, "Walk range",
        "How far away guards hear 47 walking, before each mission's random change.", T::Number, "10", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", {}, {}, {}, "How far away guards hear 47 walking.",
        {}, {}, "footsteps_walk"},
    SettingInfo {"footsteps_walk_slow_range", &groups::Footsteps, "Slow walk range",
        "How far away guards hear 47 walking slowly, before each mission's random change.", T::Number, "6", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", {}, {}, {}, "How far away guards hear 47 walking slowly.",
        {}, {}, "footsteps_walk_slow"},
    SettingInfo {"footsteps_run_range", &groups::Footsteps, "Run range",
        "How far away guards hear 47 running, before each mission's random change.", T::Number, "18", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", {}, {}, {}, "How far away guards hear 47 running.",
        {}, {}, "footsteps_run"},
    SettingInfo {"footsteps_crouch_walk_range", &groups::Footsteps, "Crouch walk range",
        "How far away guards hear 47 crouch walking, before each mission's random change.", T::Number, "4", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", {}, {}, {}, "How far away guards hear 47 crouch walking.",
        {}, {}, "footsteps_crouch_walk"},
    SettingInfo {"footsteps_crouch_walk_slow_range", &groups::Footsteps, "Slow crouch walk range",
        "How far away guards hear 47 crouch walking slowly, before each mission's random change.", T::Number, "2",
        0.5, 30, 0.5, false, {}, "footsteps", {}, "m", {}, {}, {}, "How far away guards hear 47 crouch walking slowly.",
        {}, {}, "footsteps_crouch_walk_slow"},
    SettingInfo {"footsteps_crouch_run_range", &groups::Footsteps, "Crouch run range",
        "How far away guards hear 47 crouch running, before each mission's random change.", T::Number, "8", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", {}, {}, {}, "How far away guards hear 47 crouch running.",
        {}, {}, "footsteps_crouch_run"},
    SettingInfo {"footsteps_sigma", &groups::Footsteps, "Footstep spread",
        "How far each mission's footstep ranges can stray from the ranges above. Separate from the AI difficulty "
        "spread.",
        T::Number, "0.15", 0, 1, 0.05, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_lean", &groups::Footsteps, "Footstep lean",
        "How much footstep ranges lean toward longer. 0: shorter and longer are equally likely.",
        T::Number, "0", -2, 2, 0.1, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_min", &groups::Footsteps, "Footstep lowest multiplier",
        "The shortest a footstep range can get: 0.5 is half the range set above.",
        T::Number, "0.7", 0.1, 1, 0.05, false, {}, "footsteps", {}, "x"},
    SettingInfo {"footsteps_max", &groups::Footsteps, "Footstep highest multiplier",
        "The longest a footstep range can get: 2 is twice the range set above.",
        T::Number, "1.4", 1, 3, 0.1, false, {}, "footsteps", {}, "x"},

    // --- Guards & AI: Backup guards (Investigations.h) --------------------------------------------------------------
    SettingInfo {"backup_guard", &groups::Backup, "Backup checks on a guard who never reported back",
        "When a guard radios in a noise and 47 takes him down before he's done checking, another guard may come "
        "looking.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"backup_guard_chance", &groups::Backup, "Backup chance",
        "How often a guard taken down after radioing in a noise brings a backup. Each backup rolls this once, "
        "when 47 takes the guard down.",
        T::Int, "85", 0, 100, 5, false, {}, "backup_guard", {}, "%"},
    SettingInfo {"backup_guard_delay_min", &groups::Backup, "Backup arrives after at least",
        "The shortest time after 47 takes the guard down before the backup sets off.",
        T::Int, "15", 0, 120, 5, false, {}, "backup_guard", {}, "s"},
    SettingInfo {"backup_guard_delay_max", &groups::Backup, "Backup arrives after at most",
        "The longest time after 47 takes the guard down before the backup sets off. Each backup picks a time "
        "between the two.",
        T::Int, "35", 0, 120, 5, false, {}, "backup_guard", {}, "s"},
    SettingInfo {"backup_guard_notice", &groups::Backup, "Show backup notices",
        "Short messages above the minimap: \"Backup has been called\" when the backup sets off, then \"Backup is on the "
        "way\" when a guard answers and comes to check (\"Someone is coming to investigate\" when a civilian gets there "
        "first). No second message when nobody comes.",
        T::Bool, "true", 0, 0, 0, false, {}, "backup_guard", {}, {}},

    // --- Guards & AI: Sick NPCs -----------------------------------------------------------------------------------
    SettingInfo {"new_york_toilet_fix", &groups::SickNpcs, "Fix applicant not occupying toilet in New York",
        "In New York, an NPC made sick by emetic poison can use the toilet by the second-floor waiting lounge, except "
        "while the job applicant is in that bathroom. Off: as in the normal game, they can use it only while he's in "
        "there.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"sick_spot_kills", &groups::SickNpcs, "Sick NPCs prefer going where you can kill them",
        "An NPC made sick by emetic poison prefers to throw up where 47 can kill them: a toilet or other water to "
        "drown them in, or a ledge or railing to push them off. Off: they pick a place as in the normal game.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"sick_spot_kill_boost", &groups::SickNpcs, "How strongly they prefer those places",
        "How much more those places attract a sick NPC than a bin, a bush or a corner. Higher: they walk farther "
        "to reach one. 0: no preference.",
        T::Int, "1000", 0, 1500, 50, false, {}, "sick_spot_kills", {}, {}},

    // --- Objectives & money: Common objectives --------------------------------------------------------------------
    SettingInfo {"client_reqs", &groups::ClientReqs, "Shuffle common objectives",
        "When you choose a syndicate, its missions get random common objectives in place of the game's. As in the "
        "game, the showdown gets the objectives of the syndicate's mission on the same map. The Status tab shows "
        "each syndicate's objectives before you choose.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kNextSyndicate, {}},
    SettingInfo {"client_reqs_mode", &groups::ClientReqs, "Pick from",
        "A list per syndicate: each syndicate draws its own list of 8 common objectives, and its missions pick from "
        "it. Its book in the safehouse shows the list. Sick Games' book doesn't, but the Status tab does. Every "
        "allowed objective: each mission picks from all the common objectives you allow.",
        T::Choice, "campaign", 0, 0, 0, false, "campaign|mission", "client_reqs", kNextSyndicate, {}},
    SettingInfo {"client_reqs_exclude", &groups::ClientReqs, "Never pick",
        "Check the common objectives the shuffle must never pick. At least eight must stay unchecked; Kill Only "
        "Targets and Do Not Pacify count as one, since a syndicate never gets both.",
        T::List, "3,4,18,72", 0, 0, 0, false, {}, "client_reqs", kNextSyndicate, {}},

    // --- Objectives & money: Prestige objectives ------------------------------------------------------------------
    SettingInfo {"prestige_shuffle", &groups::Prestige, "Shuffle prestige cards",
        "The safehouse laptop offers three random prestige objectives.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"prestige_exclude", &groups::Prestige, "Never pick",
        "Check the objectives you never want offered. Leave enough for three cards: the first is always Silent "
        "Assassin or Timed, and you get at most one Silent Assassin, one Timed and one Collateral Kill. If the game "
        "rejects a card, one you checked may appear.",
        T::List, "115,117,118,119,120", 0, 0, 0, false, {}, "prestige_shuffle", {}, {}},

    // Showdowns: their own switch and list, after the regular ones.
    SettingInfo {"showdown_prestige_shuffle", &groups::Prestige, "Shuffle showdown prestige cards",
        "Before a showdown, the laptop offers three random showdown objectives, such as Eliminate Leader - During "
        "Tell or Neutralize an Assassin. The first is always a Silent Assassin or Timed one.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"showdown_prestige_exclude", &groups::Prestige, "Never pick",
        "Check the showdown objectives the laptop must never offer before a showdown. Two must stay unchecked for "
        "the second and third cards. Timed - Pacify Suspects - Silent can be checked while the regular Never pick "
        "list above leaves a Silent Assassin or Timed objective for the first card. If the game turns "
        "down one you left unchecked, a card may show one you checked.",
        T::List, "126", 0, 0, 0, false, {}, "showdown_prestige_shuffle", {}, {}},

    // Kept after the shuffle switches on purpose (an exception to the A-Z checkbox order).
    SettingInfo {"arrange_meeting_fix", &groups::Prestige, "Fix Arrange Meeting",
        "Sometimes a burner phone meeting is confirmed but never starts, so Arrange Meeting fails. This fixes it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Objectives & money: Showdowns ---------------------------------------------------------------------------
    SettingInfo {"suspect_look_marks", &groups::Showdowns, "Mark suspects' looks in the camera",
        "Look at a showdown suspect through the camera, and each clue gets a check if it fits or an X if it doesn't. "
        "Works on one suspect at a time.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Objectives & money: Payouts ------------------------------------------------------------------------------
    SettingInfo {"payouts", &groups::Money, "Random objective payouts",
        "Each objective's payout gets its own random multiplier, the same on the board, in the mission and at the "
        "end. Now and then an objective hits a jackpot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"payout_same_base", &groups::Money, "One base payout per objective kind",
        "Every prestige objective starts from one base amount, and every common objective from another, lower "
        "one; then each gets its random multiplier. No objective pays more just because the game pays more for "
        "it. Off: each objective starts from the game's amount.",
        T::Bool, "true", 0, 0, 0, false, {}, "payouts", {}, {}},
    SettingInfo {"payout_sigma", &groups::Money, "Spread",
        "How far payouts can stray from the objective's base amount. Higher: bigger swings. 0: no random spread "
        "(Lean, the shared base and jackpots still apply).",
        T::Number, "0.5", 0, 1.5, 0.05, false, {}, "payouts", {}, {}},
    SettingInfo {"payout_lean", &groups::Money, "Lean",
        "Shifts payouts up (above 0) or down (below 0). 0: centered on the objective's base amount.",
        T::Number, "-0.1", -1, 1, 0.05, false, {}, "payouts", {}, {}},
    SettingInfo {"payout_min", &groups::Money, "Lowest multiplier",
        "The lowest a payout can go: 0.5 is half the objective's base amount. Keep it at or below the highest "
        "multiplier.",
        T::Number, "0.5", 0.05, 1, 0.05, false, {}, "payouts", {}, "x"},
    SettingInfo {"payout_max", &groups::Money, "Highest multiplier",
        "The highest a payout can go: 2 is twice the objective's base amount. A jackpot adds its bonus on top.",
        T::Number, "2.5", 1, 5, 0.1, false, {}, "payouts", {}, "x"},
    SettingInfo {"payout_jackpot_chance", &groups::Money, "Jackpot chance",
        "The percent chance that an objective hits a jackpot. Prestige objectives never do. 0: no jackpots.",
        T::Int, "8", 0, 50, 1, false, {}, "payouts", {}, "%"},
    SettingInfo {"payout_jackpot_bonus", &groups::Money, "Jackpot bonus",
        "Merces a jackpot adds to the objective's payout (in steps of 50).",
        T::Number, "5000", 0, 10000, 50, false, {}, "payouts", {}, {}},
    SettingInfo {"waive_death_penalty", &groups::Money, "Skip the penalty for deaths you didn't cause",
        "The game takes 50 merces when a bystander dies (1,000 for a suspect), even when you had nothing to do with "
        "it. On: a death the game itself says you didn't cause is free. Your kills, accidents, poison and explosives "
        "still cost merces, and so do deaths in a crowd.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Objectives & money: Loot money ---------------------------------------------------------------------------
    SettingInfo {"loot_amounts", &groups::Loot, "Random loot money",
        "Every safe, money mule and supply crate, and the server rack in New York's bank vault, pays a random amount of "
        "merces from the ranges below, usually toward the low end.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"loot_amount_vault_min", &groups::Loot, "Bank vault: least",
        "The least merces you get for pulling the server rack in New York's bank vault. The loose merces in the vault "
        "use the Safe range. If you set it above Bank vault: most, the two swap.",
        T::Int, "4000", 500, 100000, 500, true, {}, "loot_amounts", {}, {}},
    SettingInfo {"loot_amount_vault_max", &groups::Loot, "Bank vault: most",
        "The most merces you get for pulling the server rack in New York's bank vault. The loose merces in the vault use "
        "the Safe range.",
        T::Int, "25000", 500, 100000, 500, true, {}, "loot_amounts", {}, {}},
    SettingInfo {"loot_amount_safe_min", &groups::Loot, "Safe: least",
        "The least merces a safe can hold. If you set it above Safe: most, the two swap.",
        T::Int, "1500", 250, 50000, 250, true, {}, "loot_amounts", {}, {}},
    SettingInfo {"loot_amount_safe_max", &groups::Loot, "Safe: most",
        "The most merces a safe can hold.",
        T::Int, "10000", 250, 50000, 250, true, {}, "loot_amounts", {}, {}},
    SettingInfo {"loot_amount_crate_min", &groups::Loot, "Supply crate: least",
        "The least merces a supply crate can offer. If you set it above Supply crate: most, the two swap.",
        T::Int, "250", 50, 10000, 50, true, {}, "loot_amounts", {}, {}},
    SettingInfo {"loot_amount_crate_max", &groups::Loot, "Supply crate: most",
        "The most merces a supply crate can offer.",
        T::Int, "5000", 50, 10000, 50, true, {}, "loot_amounts", {}, {}},
    SettingInfo {"loot_amount_mule_min", &groups::Loot, "Money mule: least",
        "The least merces a money mule can carry. If you set it above Money mule: most, the two swap.",
        T::Int, "250", 50, 10000, 50, true, {}, "loot_amounts", {}, {}},
    SettingInfo {"loot_amount_mule_max", &groups::Loot, "Money mule: most",
        "The most merces a money mule can carry.",
        T::Int, "3500", 50, 10000, 50, true, {}, "loot_amounts", {}, {}},

    // --- Safehouse ------------------------------------------------------------------------------------------------
    SettingInfo {"safehouse_coin", &groups::Safehouse, "Bird's nest coin always spawns",
        "The bird's nest coin in the safehouse always appears, in one of its two nests.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"supply_crate_coin", &groups::Safehouse, "Fix supply crate's Outstanding Service coin",
        "The Outstanding Service coin can turn up in the safehouse's supply crate in any syndicate. Off: it turns up "
        "in only one, so in the others the crate opens empty once the coin is all you're missing.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"fishing_script", &groups::Safehouse, "Scripted fishing catches",
        "In the safehouse, your first catch is a fish, the second the fishing line, the third the pirate saber; "
        "later catches are random. The order starts over on every safehouse visit.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"put_gear_away", &groups::Safehouse, "Put gear away after missions",
        "Weapons go back on the wall and tools go in the tool case, new tools too. With \"Only gear you already own\", "
        "47 keeps weapons that aren't on your wall. If the tool case already has that tool, you keep the extra.",
        T::Choice, "owned", 0, 0, 0, false, "all|owned|off", {}, {}, {}},
    // Essentials only: the Randomizer has Random gear slots.
    SettingInfo {"gear_slots", &groups::Safehouse, "Gear slots",
        "How many gear slots the safehouse gives you. At 15, the mod changes nothing: you keep the number you've "
        "earned, even if it isn't 15. If you're over the number, the safehouse makes you drop gear before you leave.",
        T::Int, "15", kGearSlotsMin, kGearSlotsMax, 1, false, {}, {}, {}, {}},

    // --- Advanced: Logs -------------------------------------------------------------------------------------------
    // One switch per topic (LogTopics.h), each a "Log: " row, A-Z by label as every checkbox list in the menu is
    // (test_settings_table checks it). The probes, which are no topic, are under Testing tools below.
    SettingInfo {"log_ai_difficulty", &groups::Logs, "Log: AI difficulty rolls",
        "Logs the AI difficulty values, guard senses and footstep ranges the mod rolls for each mission, and where "
        "poisoned NPCs go to throw up.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, {}, {},
        "Log: emetic poison spots",
        "Logs where NPCs made sick by emetic poison go to throw up.",
        "Log: footsteps",
        "Logs how far away guards hear each of 47's movements, and any the mod couldn't set."},
    SettingInfo {"log_common_objectives", &groups::Logs, "Log: common objective picks",
        "Logs each syndicate's common objectives, the game's and the mod's.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_door_locks", &groups::Logs, "Log: door lock swaps",
        "Logs which doors the mod locks and unlocks, and why it left the doors alone when it did.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_missions", &groups::Logs, "Log: level loads and syndicate seeds",
        "Logs each level load (with the bricks the game loads for it), the syndicate seed and which of the mod's "
        "features run in it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, {}, {},
        "Log: level loads",
        "Logs each level load and which of the mod's features run in it."},
    SettingInfo {"log_loadout", &groups::Logs, "Log: loadout and free items",
        "Logs the random loadout's plan, the items 47 gets, the gear wall items the mission lends him, and the gear "
        "put away after missions.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, {}, {},
        "Log: pickup notices, NPC item labels, suspect marks and free items",
        "Logs each pickup notice, the NPC item labels, the showdown camera's suspect marks, the free items and "
        "lockpick 47 gets, and the gear put away after missions."},
    SettingInfo {"log_map_variants", &groups::Logs, "Log: map variant picks and loading",
        "Logs which map variant each mission gets, how it loads and what it changes (Diana's briefing, mission "
        "stories, closed areas).",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_money", &groups::Logs, "Log: payouts and loot amounts",
        "Logs the payout the mod sets for each objective, the merces it puts in each safe, crate, money mule and bank "
        "vault, what each one pays, every gain of merces in a mission, and whether each bystander's death costs merces.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, {}, {},
        "Log: death penalty",
        "Logs each death penalty the mod skips, and why."},
    SettingInfo {"log_prestige_cards", &groups::Logs, "Log: prestige card picks",
        "Logs the prestige cards the laptop offers and how they were drawn.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, {}, {},
        "Log: Arrange Meeting fix",
        "Logs what the Arrange Meeting fix sees and does."},
    SettingInfo {"log_safehouse", &groups::Logs, "Log: safehouse coin, crate, fishing and gear slots",
        "Logs where the bird's nest coin appears, whether the supply crate's coin was fixed, each fishing catch, the "
        "gear slots the mod sets and why any of them was left as the game made it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_supplier_crates", &groups::Logs, "Log: supplier and supply crates",
        "Logs how the mod changes the supplier's odds and picks, what each supply crate offers (its items and guns) "
        "and what you take, and why any of it was left as the game made it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, {}, {},
        "Log: supplier zone",
        "Logs each supplier zone the mod makes small."},
    SettingInfo {"log_targets", &groups::Logs, "Log: target, enforcer and guard weapon swaps",
        "Logs which NPCs become possible targets, which enforcers swap and which weapons guards get.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_weapons", &groups::Logs, "Log: weapon rarities, holstering, briefcases and sniper rifles",
        "Logs the shuffled weapon rarities, the long melee weapons and the mace 47 can now holster, the briefcases "
        "long melee weapons now fit in and the disguises where sniper rifles were made legal.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, {}, {},
        "Log: holstering, briefcases and sniper rifles",
        "Logs the long melee weapons and the mace 47 can now holster, the briefcases long melee weapons now fit in "
        "and the sniper rifles made legal."},
    SettingInfo {"log_safe_spots", &groups::Logs, "Log: where safes can appear",
        "Logs how many places each mission has for its safe, which one the game picked and where, and what a map "
        "variant placed near it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Advanced: Testing tools ----------------------------------------------------------------------------------
    // The probes: no log topics but switches of their own, off by default (two change where 47 starts, one labels
    // every item NPCs carry, the others write a large log or spawn entities in every mission). A-Z by label. The ini
    // keys keep their probe_* names.
    SettingInfo {"probe_npc_item_labels_all", &groups::Testing, "Label every item NPCs carry",
        "Labels every gun, tool and key the NPCs near 47 carry, including ones 47 already owns or carries, to check "
        "the NPC item labels. Shows the labels even with \"Label NPCs carrying items you don't own\" off (at its Label "
        "range). The \"npc labels:\" lines written to the log (Log: loadout and free items) mark the items only this "
        "shows. Off for normal play.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}, {}, {}, {},
        "Labels every gun, tool and key the NPCs near 47 carry, including ones 47 already owns or carries, to check "
        "the NPC item labels. Shows the labels even with \"Label NPCs carrying items you don't own\" off (at its Label "
        "range). The \"npc labels:\" lines written to the log (Log: pickup notices, NPC item labels, suspect marks and "
        "free items) mark the items only this shows. Off for normal play."},
    SettingInfo {"probe_roles", &groups::Testing, "Record NPC movement (for mapping new variants)",
        "Writes where every NPC is every 5 s for the whole mission, and who is knocked out or killed, to the log "
        "for scripts/gen-mover-table.py, which builds the target pool's table of NPCs that walk around. After a "
        "map variant loads, standing still for 8 s also logs the 8 NPCs nearest 47 (\"variant spot:\"), and "
        "opening a supply crate with supply crate items on logs what stands near it (\"crate spot:\"). A large "
        "log.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"probe_blend_start", &groups::Testing, "Start at each blend spot in turn",
        "Every Freelancer mission starts 47 blended in at the map's next blend spot; restart the mission to move "
        "on to the one after. Overrides Starting locations while on. Writes what happened at each spot to the log "
        "(\"blend probe:\" lines), so a bad spot can be reported. With a map variant, only the spots it allows, so "
        "none with the Reflection or a variant that replaces the map. Ambrose Island, Berlin, Chongqing, Colorado, "
        "Marrakesh and Paris have no spots to test.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"probe_hero_spawn", &groups::Testing, "Start at each spawn in turn",
        "Every Freelancer mission starts 47 at the map's next start; restart the mission to move on to the one after. "
        "Works with every map variant, and includes starts the mod normally avoids. Overrides Starting locations and "
        "Start at each blend spot in turn while on. Writes each start's name, position and place in the order to the "
        "log (\"spawn probe:\" lines), so a bad start can be reported.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"probe_effective_values", &groups::Testing, "Verify the AI uses the mod's difficulty",
        "In each Freelancer mission, asks the game's own difficulty readers for a few values (guards' attention "
        "gain, how far footsteps and a gunshot are heard) at the start of play, after 5 s and after 30 s, and "
        "writes them to the log beside what the mod set (\"effective value at\" lines). Guard senses are not "
        "covered.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Where it works (Places.h) --------------------------------------------------------------------------------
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

std::string_view Trim(std::string_view s) {
    constexpr std::string_view ws = " \t\r\n\f\v";
    const size_t first = s.find_first_not_of(ws);

    if (first == std::string_view::npos)
        return {};

    return s.substr(first, s.find_last_not_of(ws) - first + 1);
}

std::string Lower(std::string_view s) {
    std::string out(s);

    for (char& ch : out)
        ch = ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;

    return out;
}

// A list's entries, trimmed, empty ones dropped, numbers in canonical form.
std::set<std::string> ListEntries(std::string_view text) {
    std::set<std::string> out;

    while (true) {
        const size_t comma = text.find(',');
        const std::string_view entry = Trim(text.substr(0, comma));

        if (!entry.empty()) {
            const auto number = ParseSettingNumber(entry);
            out.insert(number ? FormatSettingNumber(*number) : std::string(entry));
        }

        if (comma == std::string_view::npos)
            break;

        text.remove_prefix(comma + 1);
    }

    return out;
}

} // namespace

std::span<const SettingInfo> AllSettings() {
    return kTable;
}

bool SettingIsCheckbox(const SettingInfo& info) {
    return info.type == SettingType::Bool || (info.type == SettingType::Choice && info.checkbox);
}

bool SettingChecked(const SettingInfo& info, std::string_view text) {
    if (info.type == SettingType::Choice)
        return ResolveChoice(info, text).value != "off";

    return SettingBoolOr(info, text);
}

std::string SettingCheckedValue(const SettingInfo& info, bool on) {
    if (info.type != SettingType::Choice)
        return on ? "true" : "false";

    if (!on)
        return "off";

    for (const std::string_view choice : SettingChoices(info)) {
        if (choice != "off")
            return std::string(choice);
    }

    return std::string(info.def);
}

SettingApplies SettingAppliesWhile(SettingApplies applies, bool live) {
    return live || applies == SettingApplies::Now ? applies : SettingApplies::Restart;
}

std::vector<std::string_view> SettingChoices(const SettingInfo& info) {
    std::vector<std::string_view> out;
    std::string_view rest = info.choices;

    if (info.type != SettingType::Choice)
        return out;

    while (true) {
        const size_t bar = rest.find('|');
        out.push_back(rest.substr(0, bar));

        if (bar == std::string_view::npos)
            break;

        rest.remove_prefix(bar + 1);
    }

    return out;
}

int SettingChoiceIndex(const SettingInfo& info, std::string_view text) {
    const std::string wanted = Lower(Trim(text));
    const std::vector<std::string_view> choices = SettingChoices(info);

    for (size_t i = 0; i < choices.size(); ++i) {
        if (Lower(choices[i]) == wanted)
            return static_cast<int>(i);
    }

    return -1;
}

ResolvedChoice ResolveChoice(const SettingInfo& info, std::string_view text) {
    const int index = SettingChoiceIndex(info, text);

    if (index < 0)
        return {std::string(info.def), true};

    return {std::string(SettingChoices(info)[static_cast<size_t>(index)]), false};
}

std::optional<bool> ParseSettingBool(std::string_view text) {
    const std::string word = Lower(Trim(text));

    if (word == "true" || word == "1" || word == "yes" || word == "on" || word == "y")
        return true;

    if (word == "false" || word == "0" || word == "no" || word == "off" || word == "n")
        return false;

    return std::nullopt;
}

std::optional<double> ParseSettingNumber(std::string_view text) {
    text = Trim(text);

    if (!text.empty() && text.front() == '+')
        text.remove_prefix(1);

    double value = 0.0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);

    if (text.empty() || error != std::errc() || end != text.data() + text.size() || !std::isfinite(value))
        return std::nullopt;

    return value;
}

std::optional<int32_t> ParseSettingInt(std::string_view text) {
    const auto value = ParseSettingNumber(text);

    if (!value)
        return std::nullopt;

    const double rounded = std::round(*value);

    if (rounded < static_cast<double>(INT32_MIN) || rounded > static_cast<double>(INT32_MAX))
        return std::nullopt;

    return static_cast<int32_t>(rounded);
}

std::string FormatSettingNumber(double value) {
    if (value == 0.0)
        return "0"; // never "-0"

    char buffer[64];
    const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), value);
    return error == std::errc() ? std::string(buffer, end) : std::to_string(value);
}

double PercentToFraction(double percent) {
    return percent / 100.0;
}

double FractionToPercent(double fraction) {
    return std::round(fraction * 100.0 * 1e6) / 1e6;
}

std::string PercentText(double fraction) {
    return FormatSettingNumber(FractionToPercent(fraction)) + "%";
}

std::string NormalizeSettingNumber(const SettingInfo& info, double value) {
    if (!std::isfinite(value))
        value = SettingNumberOr(info, info.def);

    if (info.max > info.min)
        value = std::clamp(value, info.min, info.max);

    if (info.step > 0.0) {
        value = std::round(value / info.step) * info.step;
        // Snapping can leave float noise (0.35000000000000003): round to the step's decimals.
        value = std::round(value * 1e6) / 1e6;

        if (info.max > info.min)
            value = std::clamp(value, info.min, info.max);
    }

    if (info.type == SettingType::Int)
        value = std::round(value);

    return FormatSettingNumber(value);
}

int SettingStepCount(const SettingInfo& info) {
    if (info.step <= 0.0 || info.max <= info.min)
        return 0;

    return static_cast<int>(std::floor((info.max - info.min) / info.step + 1e-6));
}

int SettingStepIndex(const SettingInfo& info, double value) {
    if (info.step <= 0.0 || !std::isfinite(value))
        return 0;

    return std::clamp(static_cast<int>(std::lround((value - info.min) / info.step)), 0, SettingStepCount(info));
}

double SettingStepValue(const SettingInfo& info, int index) {
    // Through the ini text, so the value has no float noise (0.35, not 0.35000000000000003).
    return SettingNumberOr(info, NormalizeSettingNumber(info, info.min + index * info.step));
}

double SettingNumberOr(const SettingInfo& info, std::string_view text) {
    if (const auto value = ParseSettingNumber(text))
        return *value;

    return ParseSettingNumber(info.def).value_or(0.0);
}

LoadedSettingNumber LoadSettingNumber(const SettingInfo& info, std::string_view text) {
    const auto parsed = ParseSettingNumber(text);

    if (!parsed)
        return {SettingNumberOr(info, info.def), SettingNumberFix::NotANumber};

    const double value = std::clamp(*parsed, info.min, info.max);
    return {value, value == *parsed ? SettingNumberFix::None : SettingNumberFix::Clamped};
}

bool SettingBoolOr(const SettingInfo& info, std::string_view text) {
    if (const auto value = ParseSettingBool(text))
        return *value;

    return ParseSettingBool(info.def).value_or(false);
}

bool SameSettingValue(const SettingInfo& info, std::string_view a, std::string_view b) {
    switch (info.type) {
        case SettingType::Bool: return ParseSettingBool(a) == ParseSettingBool(b) && ParseSettingBool(a).has_value();
        case SettingType::Int:
        case SettingType::Number: {
            const auto x = ParseSettingNumber(a);
            const auto y = ParseSettingNumber(b);

            if (!x || !y)
                return !x && !y && Trim(a) == Trim(b);

            return std::abs(*x - *y) <= 1e-9 * std::max({1.0, std::abs(*x), std::abs(*y)});
        }
        case SettingType::Choice: return Lower(Trim(a)) == Lower(Trim(b));
        case SettingType::List: return ListEntries(a) == ListEntries(b);
    }

    return false;
}

bool IsDefaultSetting(const SettingInfo& info, std::string_view text) {
    return SameSettingValue(info, text, info.def);
}

void SortSettingListOptions(std::vector<SettingListOption>& options) {
    std::sort(options.begin(), options.end(), [](const SettingListOption& a, const SettingListOption& b) {
        if (LessNoCase(a.name, b.name))
            return true;

        if (LessNoCase(b.name, a.name))
            return false;

        return a.id < b.id;
    });
}

std::string SettingText(bool value) {
    return value ? "true" : "false";
}

std::string SettingText(int32_t value) {
    return std::to_string(value);
}

std::string SettingText(double value) {
    return FormatSettingNumber(value);
}

} // namespace fr
