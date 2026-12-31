#include "RandomizerRows.h"

#include "BackupSettings.h"
#include "FootstepsSettings.h"
#include "GearSlots.h"
#include "QolSettings.h"
#include "TimersSettings.h"

#include <array>
#include <string_view>

namespace fr {

namespace {

using T = SettingType;
constexpr SettingApplies kRestart = SettingApplies::Restart;
constexpr SettingApplies kNextSyndicate = SettingApplies::NextSyndicate;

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

// Trailing fields a row leaves out keep their defaults.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
// clang-format off
constexpr std::array kRows = {
    // --- Weapons & gear: Loadout ---------------------------------------------------------------------------------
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

    // --- Weapons & gear: Briefcases ------------------------------------------------------------------------------
    // Not locked by Holsterable items only: the briefcase you pack yourself still gets its case.
    SettingInfo {"random_loadout_briefcase_chance", &groups::Briefcases, "Random briefcase chance",
        "How often your briefcase becomes another model, a flower bouquet or a leather bag. Melee weapons never go "
        "in a bouquet or bag.",
        T::Int, "95", 0, 100, 5, false, {}, "random_loadout", {}, "%"},
    SettingInfo {"random_loadout_briefcase_exclude", &groups::Briefcases, "Never pick",
        "Check what Random briefcase chance must never pick. It picks from the rest with the same odds. At least one "
        "must stay unchecked.",
        T::List, "", 0, 0, 0, false, {}, "random_loadout", {}, {}},

    // --- Weapons & gear: Gear slots ------------------------------------------------------------------------------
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

    // --- Weapons & gear: Supplier --------------------------------------------------------------------------------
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

    // --- Weapons & gear: Supply crates ---------------------------------------------------------------------------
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

    // --- Weapons & gear: Weapon rarity ---------------------------------------------------------------------------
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

    // --- Weapons & gear: Miscellaneous ---------------------------------------------------------------------------
    SettingInfo {"guard_weapons", &groups::WeaponsMisc, "Random guard weapons",
        "In Freelancer missions, guards carrying a pistol, SMG, assault rifle or shotgun get a random weapon from "
        "the ones their outfit allows. Assassins keep their own gun.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Maps: Map variants --------------------------------------------------------------------------------------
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
        "people take most of the targets' places, and many safes, stashes and couriers move to spots near those "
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

    // --- Maps: Doors & locks -------------------------------------------------------------------------------------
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

    // --- Maps: Possible targets ----------------------------------------------------------------------------------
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

    // --- Maps: Enforcers -----------------------------------------------------------------------------------------
    SettingInfo {"enforcers", &groups::Enforcers, "Shuffle enforcers",
        "In missions and showdowns, some enforcers hand their role to another NPC of the same kind (guard to "
        "guard, civilian to civilian), so different NPCs see through your disguises. The number of enforcers stays "
        "the same. Lookouts always keep theirs.",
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

    // --- Guards & AI: AI difficulty ------------------------------------------------------------------------------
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

    // --- Guards & AI: Guard senses -------------------------------------------------------------------------------
    SettingInfo {"sensor_dials", &groups::Senses, "Random guard senses",
        "With Random AI difficulty on: each mission also randomizes how guards see 47 (how far they see, how fast "
        "they react, how long they keep following).",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"sensor_dials_off", &groups::Senses, "Senses never changed",
        "Check the guard senses that always keep the game's value.",
        T::List, "", 0, 0, 0, false, {}, "sensor_dials", {}, {}},

    // --- Guards & AI: Footsteps ----------------------------------------------------------------------------------
    SettingInfo {"footsteps", &groups::Footsteps, "Guards hear footsteps",
        "Guards hear 47 make the movements checked below when he's trespassing or in a hostile area. How far away "
        "they hear him changes each mission.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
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

    // --- Guards & AI: Backup guards ------------------------------------------------------------------------------
    SettingInfo {"backup_guard", &groups::Backup, "Backup checks on a guard who never reported back",
        "When a guard radios in a noise and 47 takes him down before he's done checking, another guard may come "
        "looking.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Objectives & money: Common objectives -------------------------------------------------------------------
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

    // --- Objectives & money: Prestige objectives -----------------------------------------------------------------
    SettingInfo {"prestige_shuffle", &groups::Prestige, "Shuffle prestige cards",
        "The safehouse laptop offers three random prestige objectives.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"prestige_exclude", &groups::Prestige, "Never pick",
        "Check the objectives you never want offered. Leave enough for three cards: the first is always Silent "
        "Assassin or Timed, and you get at most one Silent Assassin, one Timed and one Collateral Kill. If the game "
        "rejects a card, one you checked may appear.",
        T::List, "115", 0, 0, 0, false, {}, "prestige_shuffle", {}, {}},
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
        T::List, "", 0, 0, 0, false, {}, "showdown_prestige_shuffle", {}, {}},

    // --- Objectives & money: Timed objectives --------------------------------------------------------------------
    // After the rows shared with Personalized Timers (TimedRows).
    SettingInfo {"timed_random", &groups::TimedObjectives, "Random time limits",
        "Each mission makes every timed objective's limit randomly longer or shorter, even one from your pace. "
        "Countdowns that reset go back to the changed time.",
        T::Bool, "true", 0, 0, 0, false, {}, "timed_objectives", {}, {}},
    SettingInfo {"timed_random_seconds", &groups::TimedObjectives, "Most time added or removed",
        "Each limit changes by up to this much, either way. Restarting the mission keeps the same change. No limit "
        "goes below 0:15.",
        T::Int, "30", 0, 120, 5, false, {}, "timed_random", {}, {}, {}, {}, false, true},

    // --- Objectives & money: Payouts -----------------------------------------------------------------------------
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

    // --- Objectives & money: Loot money --------------------------------------------------------------------------
    SettingInfo {"loot_amounts", &groups::Loot, "Random loot money",
        "Every safe, courier and supply crate, and the server rack in New York's bank vault, pays a random amount of "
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
    SettingInfo {"loot_amount_mule_min", &groups::Loot, "Courier: least",
        "The least merces a courier can carry. If you set it above Courier: most, the two swap.",
        T::Int, "250", 50, 10000, 50, true, {}, "loot_amounts", {}, {}},
    SettingInfo {"loot_amount_mule_max", &groups::Loot, "Courier: most",
        "The most merces a courier can carry.",
        T::Int, "3500", 50, 10000, 50, true, {}, "loot_amounts", {}, {}},

    // --- Advanced: Logs ------------------------------------------------------------------------------------------
    SettingInfo {"log_common_objectives", &groups::Logs, "Log: common objective picks",
        "Logs each syndicate's common objectives, the game's and the mod's.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_door_locks", &groups::Logs, "Log: door lock swaps",
        "Logs which doors the mod locks and unlocks, and why it left the doors alone when it did.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_map_variants", &groups::Logs, "Log: map variant picks and loading",
        "Logs which map variant each mission gets, how it loads and what it changes (Diana's briefing, mission "
        "stories, closed areas).",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_targets", &groups::Logs, "Log: target, enforcer and guard weapon swaps",
        "Logs which NPCs become possible targets, which enforcers swap and which weapons guards get.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_safe_spots", &groups::Logs, "Log: where safes can appear",
        "Logs how many places each mission has for its safe, which one the game picked and where, and what a map "
        "variant placed near it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Advanced: Testing tools ---------------------------------------------------------------------------------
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
};
// clang-format on
#pragma GCC diagnostic pop

} // namespace

std::span<const SettingInfo> RandomizerRows() {
    return kRows;
}

} // namespace fr
