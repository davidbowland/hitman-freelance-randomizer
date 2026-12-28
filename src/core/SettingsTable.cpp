#include "SettingsTable.h"

#include "Config.h"
#include "Edition.h"
#include "GearSlots.h"
#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <set>

namespace fr {

namespace {

std::string Text(bool value) {
    return value ? "true" : "false";
}

std::string Text(double value) {
    return FormatSettingNumber(value);
}

std::string Text(int32_t value) {
    return std::to_string(value);
}

std::string Text(const std::string& value) {
    return value;
}

using G = SettingGroup;
using T = SettingType;
constexpr SettingApplies kRestart = SettingApplies::Restart;
constexpr SettingApplies kNextSyndicate = SettingApplies::NextSyndicate;
constexpr SettingApplies kNow = SettingApplies::Now;

// The accessor of a Config field as ini text. A row whose field is in RandomizerConfig has none (nullptr): its
// accessor is the settings extension's (RandomizerSettings.cpp).
#define FR_GET(expr) +[](const Config& c) { return Text(expr); }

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
const std::array kTable = {
    // --- General --------------------------------------------------------------------------------------------------
    SettingInfo {"enabled", G::General, "Mod enabled",
        "Turns the whole mod on or off. Off: the mod changes nothing in the game.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kRestart, {}, FR_GET(c.enabled)},
    SettingInfo {"check_for_updates", G::General, "Check for updates",
        "At each game start, the mod asks GitHub whether a newer version is out and, if so, tells you in the "
        "safehouse and in this window. Nothing is downloaded unless you choose to update.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kNow, {}, FR_GET(c.checkForUpdates), {}, {}, {}, {}, {},
        // The small editions' players may never visit the safehouse.
        "At each game start, the mod asks GitHub whether a newer version is out and, if so, tells you at the main "
        "menu, in the safehouse and in this window. Nothing is downloaded unless you choose to update."},
    SettingInfo {"update_channel", G::General, "Update channel",
        "Stable: only stable releases. Beta: every change as soon as it's released, for fixes and features sooner, "
        "with a little more risk. Switching from Beta to Stable downloads and installs the newest stable release at "
        "once if your version is newer, and it runs from the next game start.",
        T::Choice, "stable", 0, 0, 0, false, "stable|beta", "check_for_updates", kNow, {},
        +[](const Config& c) { return std::string(UpdateChannelName(c.updateChannel)); }},
    SettingInfo {"auto_update", G::General, "Install updates automatically",
        "Downloads and installs a new version when one is found; it runs from the next game start.",
        T::Bool, "false", 0, 0, 0, false, {}, "check_for_updates", kNow, {}, FR_GET(c.autoUpdate)},

    // --- Weapons & gear: Loadout ----------------------------------------------------------------------------------
    SettingInfo {"random_loadout", G::Loadout, "Random loadout",
        "Fills your empty gear slots with items you own: a lockpick, then what your prestige and common objectives "
        "need, then random items that fit. Gear wall items are on loan, so they return to the wall even if 47 drops "
        "them or fails the mission. Freelancer tools aren't: lose one or use it up, and it's gone.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"random_loadout_holsterable_only", G::Loadout, "Holsterable items only",
        "The loadout never packs an item that comes in a briefcase, such as a rifle or a long melee weapon. Off: it "
        "may pack one.",
        T::Bool, "false", 0, 0, 0, false, {}, "random_loadout", {}, {}, nullptr},
    SettingInfo {"random_loadout_objective_items", G::Loadout, "Items for objectives",
        "The loadout packs what the chosen prestige objective needs, then what the common objectives need (the "
        "one that pays most in that mission first), right after the lockpick. Off: it skips these, and random "
        "items fill the slots left (a no-firearms objective still keeps guns out).",
        T::Bool, "true", 0, 0, 0, false, {}, "random_loadout", {}, {}, nullptr},
    SettingInfo {"random_loadout_lockpick_first", G::Loadout, "Lockpick first",
        "The loadout's first pick is your own lockpick from the gear wall: the Lockpick Mk III, or else the "
        "Collector's Lockpick. It skips this if you packed a lockpick. Off: you get a lockpick only if the random "
        "fill picks one.",
        T::Bool, "true", 0, 0, 0, false, {}, "random_loadout", {}, {}, nullptr},
    SettingInfo {"npc_item_labels", G::Loadout, "Label NPCs carrying items you don't own",
        "Shows a label over any nearby NPC carrying a weapon or tool you could keep but don't own yet.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.npcItemLabels)},
    SettingInfo {"npc_item_labels_range", G::Loadout, "Label range",
        "How far from 47 an NPC can be and still get a label, in steps of 5 m.", T::Number, "20", 5, 50, 5, false, {},
        "npc_item_labels", {}, "m", FR_GET(c.npcItemLabelsRange)},
    SettingInfo {"npc_item_labels_keys", G::Loadout, "Also label keys you don't have",
        "The labels also name the keys and keycards NPCs carry, except any that 47 carries now.",
        T::Bool, "true", 0, 0, 0, false, {}, "npc_item_labels", {}, {}, FR_GET(c.npcItemLabelsKeys)},
    SettingInfo {"pickup_notice", G::Loadout, "Show notification when picking up an unowned weapon or tool",
        "When 47 picks up a weapon or tool you could keep but don't own, \"UNOWNED WEAPON\" or \"UNOWNED TOOL\" "
        "appears above its name for 3 seconds. The same item won't trigger it again for 5 minutes.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.pickupNotice)},

    // --- Weapons & gear: Briefcases -------------------------------------------------------------------------------
    // Not locked by Holsterable items only: the briefcase you pack yourself still gets its case.
    SettingInfo {"random_loadout_briefcase_chance", G::Briefcases, "Random briefcase chance",
        "How often your briefcase becomes another model, a flower bouquet or a leather bag. Melee weapons never go "
        "in a bouquet or bag.",
        T::Int, "95", 0, 100, 5, false, {}, "random_loadout", {}, "%", nullptr},
    SettingInfo {"random_loadout_briefcase_exclude", G::Briefcases, "Never pick",
        "Check what Random briefcase chance must never pick. It picks from the rest with the same odds. At least one "
        "must stay unchecked.",
        T::List, "", 0, 0, 0, false, {}, "random_loadout", {}, {}, nullptr},
    SettingInfo {"long_melee_briefcase", G::Briefcases, "Long melee weapons fit in a briefcase",
        "47 can put long melee weapons in a briefcase, such as the croquet mallet, katana, baseball bat, shovel and "
        "golf club. Other cases, remote detonators, cameras and radios still don't fit.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.longMeleeBriefcase)},

    // --- Weapons & gear: Gear slots -------------------------------------------------------------------------------
    SettingInfo {"random_gear_slots", G::GearSlots, "Random gear slots",
        "Each syndicate gives you a random number of gear slots, between Fewest and Most gear slots, instead of the "
        "number you've earned. If you're over the number, the safehouse makes you drop gear before you leave. Off: "
        "the game's own number.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"random_gear_slots_min", G::GearSlots, "Fewest gear slots",
        "The fewest gear slots a syndicate can give you. Changing it can change the number for the syndicate you're "
        "playing. Set both to the same number to get it every time.",
        T::Int, "12", kGearSlotsMin, kGearSlotsMax, 1, false, {}, "random_gear_slots", {}, {}, nullptr},
    SettingInfo {"random_gear_slots_max", G::GearSlots, "Most gear slots",
        "The most gear slots a syndicate can give you. Below Fewest gear slots, it counts as Fewest gear slots. "
        "Changing it can change the number for the syndicate you're playing.",
        T::Int, "18", kGearSlotsMin, kGearSlotsMax, 1, false, {}, "random_gear_slots", {}, {}, nullptr},

    // --- Weapons & gear: Free items -------------------------------------------------------------------------------
    SettingInfo {"grant_coin", G::FreeItems, "Free coin (bird's nest)",
        "Saves you a trip to the bird's nest: 47 starts with a Classic Coin if he has no coin. It lasts one mission "
        "and takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.grantCoin)},
    SettingInfo {"grant_fish", G::FreeItems, "Free fish (fishing)",
        "Saves you a fishing trip: 47 starts with a Fish if he has none. It lasts one mission and takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.grantFish)},
    SettingInfo {"grant_lethal_poison", G::FreeItems, "Free lethal poison (shack distilled mushroom)",
        "Saves you distilling mushrooms in the shack: 47 starts with a Lethal Poison Vial if he has no lethal "
        "poison. It lasts one mission and takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.grantLethalPoison)},
    SettingInfo {"grant_makeshift_explosive", G::FreeItems, "Free makeshift explosive (garage explosive bench)",
        "Saves you a trip to the garage's explosive bench: 47 starts with a makeshift explosive if he has none. It "
        "lasts one mission and takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.grantMakeshiftExplosive)},
    // A checkbox: checked writes "nails", unchecked "off". The nail count hangs under it.
    SettingInfo {"lockpick_grant", G::FreeItems, "Rusty nails when you bring no lockpick",
        "If 47 has no lockpick, he starts with a few Rusty Old Nails, good for one lock each.",
        T::Choice, "nails", 0, 0, 0, false, "off|nails", {}, {}, {}, FR_GET(c.lockpickGrant), {}, {}, {}, {}, {}, {}, {}, true},
    SettingInfo {"lockpick_nails", G::FreeItems, "Rusty nails given",
        "How many Rusty Old Nails 47 gets.",
        T::Int, "5", 1, 20, 1, false, {}, "lockpick_grant", {}, {}, FR_GET(c.lockpickNails)},

    // --- Weapons & gear: Supplier ---------------------------------------------------------------------------------
    SettingInfo {"supplier_steer", G::Supplier, "Even odds on new guns",
        "Each of the supplier's gun slots offers only guns you don't own, each equally likely.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"supplier_steer_gear", G::Supplier, "Even odds on new gear",
        "Each of the supplier's other slots (tools, explosives, poisons, distractions, melee) offers only items "
        "you don't own, each equally likely.",
        T::Bool, "true", 0, 0, 0, false, {}, "supplier_steer", {}, {}, nullptr},
    SettingInfo {"supplier_force_pick", G::Supplier, "Fill empty gun slots",
        "When a supplier's gun slot would come up empty, it offers a gun you don't own, if he has one.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"supplier_small_zone", G::Supplier, "Small supplier busy zones",
        "A supplier won't deal while someone stands in the area around him. This shrinks every supplier's area to "
        "the size of the smallest one in the game, so passers-by bother him less. Off: each supplier keeps his own "
        "area.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.supplierSmallZone)},

    // --- Weapons & gear: Supply crates ----------------------------------------------------------------------------
    // Gun crates.
    SettingInfo {"crate_guns", G::Crates, "Guns in supply crates",
        "Crates can offer a gun you don't own, alone in its crate. With New items in supply crates off, only the 13 "
        "guns the game already puts in crates can appear.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"crate_gun_chance", G::Crates, "Gun crate chance",
        "The percent chance that an opened crate offers a gun you don't own, alone.",
        T::Int, "5", 0, 100, 5, false, {}, "crate_guns", {}, "%", nullptr},
    SettingInfo {"crate_guns_share", G::Crates, "Gun odds in a gun crate",
        "How often a gun crate offers a gun rather than merces. Does nothing while New items in supply crates is on.",
        T::Int, "80", 0, 100, 5, false, {}, "crate_guns", {}, "%", nullptr},
    SettingInfo {"crate_guns_mult_common", G::Crates, "Common gun odds",
        "Multiplies how often a gun crate offers a common gun (the game's weight: 70).", T::Number, "1", 0, 50, 0.5,
        true, {}, "crate_guns", {}, "x", nullptr},
    SettingInfo {"crate_guns_mult_rare", G::Crates, "Rare gun odds",
        "Multiplies how often a gun crate offers a rare gun (the game's weight: 20).", T::Number, "2", 0, 50, 0.5,
        true, {}, "crate_guns", {}, "x", nullptr},
    SettingInfo {"crate_guns_mult_epic", G::Crates, "Epic gun odds",
        "Multiplies how often a gun crate offers an epic gun (the game's weight: 9).", T::Number, "5", 0, 50, 0.5,
        true, {}, "crate_guns", {}, "x", nullptr},
    SettingInfo {"crate_guns_mult_legendary", G::Crates, "Legendary gun odds",
        "Multiplies how often a gun crate offers a legendary gun (the game's weight: 1).", T::Number, "25", 0, 50,
        0.5, true, {}, "crate_guns", {}, "x", nullptr},

    // Item crates.
    SettingInfo {"crate_items", G::Crates, "New items in supply crates",
        "Most crates offer three random items from the crates, the supplier and the map. Others offer a gun, "
        "Freelancer tools or only merces, at the odds below. A staff or other large item comes alone. No crate "
        "offers something you already own.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"crate_all_tools_chance", G::Crates, "Tool crate chance",
        "The percent chance that a crate offers up to three Freelancer tools you don't own. If fewer are left, "
        "other items fill the rest. If the gun, tool and merces chances add up to more than 100, all three are "
        "scaled down to fit.",
        T::Int, "10", 0, 100, 5, false, {}, "crate_items", {}, "%", nullptr},
    SettingInfo {"crate_merces_chance", G::Crates, "Merces crate chance",
        "The percent chance that a crate holds only merces. With Random loot money on, the amount follows its "
        "supply crate range.",
        T::Int, "5", 0, 100, 5, false, {}, "crate_items", {}, "%", nullptr},
    SettingInfo {"crate_level_items", G::Crates, "Items found around the level",
        "Crates can also offer things lying around the map, such as keys, keycards and tools. Guns, money, "
        "briefcases and story items never come this way. Needs New items in supply crates.",
        T::Bool, "true", 0, 0, 0, false, {}, "crate_items", {}, {}, nullptr},
    SettingInfo {"crate_items_unloaded", G::Crates, "Items from beyond the map",
        "Gun and tool crates can offer any gun or Freelancer tool you don't own, even one that isn't on this map. "
        "Needs New items in supply crates.",
        T::Bool, "true", 0, 0, 0, false, {}, "crate_items", {}, {}, nullptr},
    SettingInfo {"crate_even_boxes", G::Crates, "Same-size selection boxes",
        "With New items in supply crates on: the box that marks the crate item you are looking at is the same "
        "size for every item and sits on the item, instead of keeping the size of whatever the crate held there "
        "before. Off: each box keeps the size the game gives it.",
        T::Bool, "true", 0, 0, 0, false, {}, "crate_items", {}, {}, nullptr},

    // --- Weapons & gear: Weapon rarity ----------------------------------------------------------------------------
    SettingInfo {"weapon_rarity", G::Rarity, "Shuffle weapon rarities",
        "Each syndicate shuffles the firearms' rarities. Each rarity keeps its number of guns, except that one more "
        "gun can become epic so that at least one unsilenced pistol is epic. The safehouse gear wall shows the new "
        "rarities.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"weapon_rarity_keep_min", G::Rarity, "Smallest share unchanged",
        "The smallest percent of firearms that keep their rarity. Each syndicate draws a percent between this and "
        "Largest share unchanged.",
        T::Int, "5", 0, 100, 5, false, {}, "weapon_rarity", {}, "%", nullptr},
    SettingInfo {"weapon_rarity_keep_max", G::Rarity, "Largest share unchanged",
        "The largest percent of firearms that keep their rarity.",
        T::Int, "15", 0, 100, 5, false, {}, "weapon_rarity", {}, "%", nullptr},
    SettingInfo {"weapon_rarity_capacity", G::Rarity, "Slot cost follows rarity",
        "A gun costs one gear slot less for each step its rarity goes up, and one more for each step down.",
        T::Bool, "true", 0, 0, 0, false, {}, "weapon_rarity", {}, {}, nullptr},

    // --- Weapons & gear: Miscellaneous ----------------------------------------------------------------------------
    SettingInfo {"holster_long_melee", G::WeaponsMisc, "Holster long melee weapons",
        "47 can carry long melee weapons on his back, such as the croquet mallet, a baseball bat, an axe, a shovel or "
        "a cane. Ones that are legal to carry may start there instead of in a briefcase.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.holsterLongMelee)},
    SettingInfo {"concealable_mace", G::WeaponsMisc, "Holsterable mace",
        "47 can holster the mace, so it no longer comes in a briefcase.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.concealableMace)},
    SettingInfo {"guard_weapons", G::WeaponsMisc, "Random guard weapons",
        "In Freelancer missions, guards carrying a pistol, SMG, assault rifle or shotgun get a random weapon from "
        "the ones their outfit allows. Assassins keep their own gun.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"legal_sniper_rifles", G::WeaponsMisc, "Sniper rifles legal where guns are",
        "In a disguise that lets 47 carry a gun openly, such as most guards', a sniper rifle in his hands is legal "
        "too, not only in the few disguises that already allow one.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.legalSniperRifles)},

    // --- Maps: Map variants ---------------------------------------------------------------------------------------
    SettingInfo {"variants", G::Variants, "Map variants",
        "Missions on 18 maps, from Paris to Ambrose Island, can take on the look of a bonus mission, special "
        "assignment, escalation or elusive target. Set the odds below; the normal map gets the rest. "
        "Raising one chance lowers the others for that map once they would pass 100%.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"variant_force", G::Variants, "Force a variant",
        "Every mission on the chosen variant's map gets that variant, whatever the chances say (a variant marked * "
        "is used only in regular missions, never in showdowns). \"Every map stays normal\" turns all variants off; \"Off: the chances decide\" "
        "uses the chances again.",
        T::Choice, "", 0, 0, 0, false, kVariantForces, "variants", {}, {}, nullptr},
    SettingInfo {"full_map_variants", G::Variants, "Full map variants",
        "Some variants, such as Sapienza: Landslide, need map files the mod builds from your game's own files when "
        "the game starts (the first time, and again after a game or mod update, it takes a few seconds). Off: the mod "
        "removes those files at the next start and those variants never come up. To uninstall the mod, turn this "
        "off and restart the game once first.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kRestart, {}, nullptr},
    SettingInfo {"variant_chance_the_mutiny", G::Variants, "Ambrose Island: The Mutiny",
        "Percent of Ambrose Island missions played in The Mutiny's flashback: the island in its pirate days, with "
        "its people and its starting points. It changes who is on the map and where NPCs can walk. The flashback's "
        "people take most of the targets' places, and many safes, stashes and money mules move to spots near those "
        "people. The one exit is the boat at the dock. The Mutiny's story is off: no Diana lines, objectives or "
        "treasure hunt. Not in showdowns.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_ex_dictator", G::Variants, "Bangkok: The Ex-Dictator",
        "Percent of Bangkok missions with the cast of the elusive target The Ex-Dictator.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_food_critic", G::Variants, "Bangkok: The Food Critic",
        "Percent of Bangkok missions with the cast of the elusive target The Food Critic.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_infiltrator", G::Variants, "Bangkok: The Infiltrator",
        "Percent of Bangkok missions with the cast, layout and story of the elusive target The Infiltrator.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_source", G::Variants, "Bangkok: The Source",
        "Percent of Bangkok missions that load all of The Source: night, the Zika outbreak and its NPCs.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_veteran", G::Variants, "Bangkok: The Veteran",
        "Percent of Bangkok missions with the cast of The Veteran, a Sarajevo Six bonus mission.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_warlord", G::Variants, "Bangkok: The Warlord",
        "Percent of Bangkok missions with the cast of the elusive target The Warlord.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_lust", G::Variants, "Berlin: Lust",
        "Percent of Berlin missions with the cast and layout of the Seven Deadly Sins escalation Lust.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_drop", G::Variants, "Berlin: The Drop",
        "Percent of Berlin missions during the rave of The Drop: club lights, a DJ, ravers, a bouncer and more "
        "guards.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_liability", G::Variants, "Berlin: The Liability",
        "Percent of Berlin missions with the cast of the elusive target The Liability.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_gluttony", G::Variants, "Chongqing: Gluttony",
        "Percent of Chongqing missions with the cast and layout of the Seven Deadly Sins escalation Gluttony.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_rage", G::Variants, "Chongqing: The Rage",
        "Percent of Chongqing missions with the streets of The Rage: Sully Bowden, his guards, and fences and "
        "barriers around the block.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_splitter", G::Variants, "Chongqing: The Splitter",
        "Percent of Chongqing missions with the training camp, cast and story of the elusive target The Splitter.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_bookkeeper", G::Variants, "Colorado: The Bookkeeper",
        "Percent of Colorado missions with the cast of the elusive target The Bookkeeper.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_chameleon", G::Variants, "Colorado: The Chameleon",
        "Percent of Colorado missions with the cast of the elusive target The Chameleon.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_mercenary", G::Variants, "Colorado: The Mercenary",
        "Percent of Colorado missions with the cast of The Mercenary, a Sarajevo Six bonus mission.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_garden_show", G::Variants, "Dartmoor: Garden Show",
        "Percent of Dartmoor missions during the Dartmoor Garden Show: themed gardens, a crowd of visitors and four "
        "garden contestants, under the show's own sky. A garden may cover a safe, a stash or the supplier. Not "
        "in showdowns: the show closes the mansion where the suspects stand.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_sloth", G::Variants, "Dartmoor: Sloth",
        "Percent of Dartmoor missions with the cast and layout of the Seven Deadly Sins escalation Sloth. Not in "
        "showdowns: it removes the showdown's start and most of its people.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_collector", G::Variants, "Dartmoor: The Collector",
        "Percent of Dartmoor missions with the cast of the elusive target The Collector.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_harbinger", G::Variants, "Dartmoor: The Harbinger",
        "Percent of Dartmoor missions with the lab, party, guests and story of the elusive target The Harbinger. Lab "
        "doors, door sensors and an airlock may block a route, an exit or the supplier.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_procurers", G::Variants, "Dartmoor: The Procurers",
        "Percent of Dartmoor missions with the cast and layout of the elusive target The Procurers.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_ascensionist", G::Variants, "Dubai: The Ascensionist",
        "Percent of Dubai missions with the cast, layout and story of the elusive target The Ascensionist.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_herbalist_party", G::Variants, "Haven: The Herbalist",
        "Percent of Haven missions with the party, guests, staff and story of the elusive target The Herbalist.",
        T::Int, "45", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_patient_zero", G::Variants, "Hokkaido: Patient Zero",
        "Percent of Hokkaido missions played in Patient Zero's outbreak: the quarantined hospital with its biosuit "
        "staff, doctors and quarantine guards, and the outbreak's lighting. Nobody gets infected. Some hospital "
        "doors become keycard doors, which may block a route. Not in showdowns.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_snow_festival", G::Variants, "Hokkaido: Snow Festival",
        "Percent of Hokkaido missions during the snow festival: garden lamps, light strings, snow sculptures and "
        "food stalls.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_controller", G::Variants, "Hokkaido: The Controller",
        "Percent of Hokkaido missions with the cast of The Controller, a Sarajevo Six bonus mission.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_fugitive", G::Variants, "Hokkaido: The Fugitive",
        "Percent of Hokkaido missions with the cast of the elusive target The Fugitive.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_reflection", G::Variants, "Hokkaido: The Reflection",
        "Percent of Hokkaido missions with the diner, stage, guests and story of the elusive target The Reflection.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_surgeons", G::Variants, "Hokkaido: The Surgeons",
        "Percent of Hokkaido missions with the cast of the elusive target The Surgeons.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_appraiser", G::Variants, "Isle of Sgail: The Appraiser",
        "Percent of Isle of Sgail missions with the cast of the elusive target The Appraiser.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_stowaway", G::Variants, "Isle of Sgail: The Stowaway",
        "Percent of Isle of Sgail missions with the cast of the elusive target The Stowaway.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_wizard", G::Variants, "Isle of Sgail: The Wizard",
        "Percent of Isle of Sgail missions with the cast, layout and story of the elusive target The Wizard.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_angel_of_death", G::Variants, "Marrakesh: The Angel of Death",
        "Percent of Marrakesh missions with the cast of the elusive target The Angel of Death.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_entertainer", G::Variants, "Marrakesh: The Entertainer",
        "Percent of Marrakesh missions played on the night level, as in the elusive target mission The "
        "Entertainer: the night bazaar and shisha café with their people, plus the target and his bodyguards. The "
        "consulate and the school are closed. Not in showdowns.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_extractor", G::Variants, "Marrakesh: The Extractor",
        "Percent of Marrakesh missions with the cast of The Extractor, a Sarajevo Six bonus mission.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_fixer", G::Variants, "Marrakesh: The Fixer",
        "Percent of Marrakesh missions with the cast of the elusive target The Fixer.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_gunrunner", G::Variants, "Marrakesh: The Gunrunner",
        "Percent of Marrakesh missions with the cast of the elusive target The Gunrunner.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_envy", G::Variants, "Mendoza: Envy",
        "Percent of Mendoza missions with the cast and layout of the Seven Deadly Sins escalation Envy.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_heartbreaker", G::Variants, "Mendoza: The Heartbreaker",
        "Percent of Mendoza missions with the cast and layout of the elusive target The Heartbreaker.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_iconoclast", G::Variants, "Mendoza: The Iconoclast",
        "Percent of Mendoza missions with the cast of the elusive target The Iconoclast.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_a_silver_tongue", G::Variants, "Miami: A Silver Tongue",
        "Percent of Miami missions with the cast and layout of the special assignment A Silver Tongue.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_undying", G::Variants, "Miami: The Undying",
        "Percent of Miami missions with the cast, layout and story of the elusive target The Undying.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_undying_returns", G::Variants, "Miami: The Undying Returns",
        "Percent of Miami missions with the cast, layout and story of the elusive target The Undying Returns.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_illusions_of_grandeur", G::Variants, "Mumbai: Illusions of Grandeur",
        "Percent of Mumbai missions with the cast and layout of the special assignment Illusions of Grandeur. One "
        "area is closed off.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_holiday_hoarders", G::Variants, "Paris: Holiday Hoarders",
        "Percent of Paris missions at Christmas, as in Holiday Hoarders.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_banker", G::Variants, "Paris: The Banker",
        "Percent of Paris missions with the cast, layout and story of the elusive target The Banker.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_black_hat", G::Variants, "Paris: The Black Hat",
        "Percent of Paris missions with the cast of the elusive target The Black Hat.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_blackmailer", G::Variants, "Paris: The Blackmailer",
        "Percent of Paris missions with the cast of the elusive target The Blackmailer.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_broker", G::Variants, "Paris: The Broker",
        "Percent of Paris missions with the cast of the elusive target The Broker.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_chef", G::Variants, "Paris: The Chef",
        "Percent of Paris missions with the cast of the elusive target The Chef.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_director", G::Variants, "Paris: The Director",
        "Percent of Paris missions with the cast of The Director, a Sarajevo Six bonus mission.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_forger", G::Variants, "Paris: The Forger",
        "Percent of Paris missions with the cast of the elusive target The Forger.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_identity_thief", G::Variants, "Paris: The Identity Thief",
        "Percent of Paris missions with the cast of the elusive target The Identity Thief.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_paparazzo", G::Variants, "Paris: The Paparazzo",
        "Percent of Paris missions with the cast of the elusive target The Paparazzo.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_pharmacist", G::Variants, "Paris: The Pharmacist",
        "Percent of Paris missions with the cast of the elusive target The Pharmacist.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_sensation", G::Variants, "Paris: The Sensation",
        "Percent of Paris missions with the cast of the elusive target The Sensation.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_embrace_of_the_serpent", G::Variants, "Santa Fortuna: Embrace of the Serpent",
        "Percent of Santa Fortuna missions with the cast and layout of the special assignment Embrace of the Serpent.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_revolutionary", G::Variants, "Santa Fortuna: The Revolutionary",
        "Percent of Santa Fortuna missions with the cast of the elusive target The Revolutionary.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_landslide", G::Variants, "Sapienza: Landslide",
        "Percent of Sapienza missions played on Landslide's level: the evening concert with its stage, crowd and "
        "lamps. Villa Caruso is closed. Not in showdowns.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_tod_ebola_night", G::Variants, "Sapienza: The Author",
        "Percent of Sapienza missions played on The Author's level: Craig Black's night-time book signing by the "
        "church, with its people. Villa Caruso is closed. Not in showdowns.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_bad_boy", G::Variants, "Sapienza: The Bad Boy",
        "Percent of Sapienza missions played on The Icon's movie set at night with Bartholomew Argus and his "
        "people, as in the elusive target mission The Bad Boy. Not in showdowns.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_congressman", G::Variants, "Sapienza: The Congressman",
        "Percent of Sapienza missions with the cast of the elusive target The Congressman.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_deceivers", G::Variants, "Sapienza: The Deceivers",
        "Percent of Sapienza missions with the cast of the elusive target The Deceivers, which brings The "
        "Congressman and The Guru together.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_enforcer", G::Variants, "Sapienza: The Enforcer",
        "Percent of Sapienza missions with the cast of The Enforcer, a Sarajevo Six bonus mission.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_guru", G::Variants, "Sapienza: The Guru",
        "Percent of Sapienza missions with the cast of the elusive target The Guru.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_lighting_copperhead", G::Variants, "Sapienza: The Icon",
        "Percent of Sapienza missions played on The Icon's level: Dino Bosco's night-time film shoot on the movie "
        "set. Only the set is open, so most places move onto it. Not in showdowns.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_prince", G::Variants, "Sapienza: The Prince",
        "Percent of Sapienza missions with the cast of the elusive target The Prince.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_twin", G::Variants, "Sapienza: The Twin",
        "Percent of Sapienza missions with the cast of the elusive target The Twin.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_wildcard", G::Variants, "Sapienza: The Wildcard",
        "Percent of Sapienza missions with the cast of the elusive target The Wildcard.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_a_bitter_pill", G::Variants, "Whittleton Creek: A Bitter Pill",
        "Percent of Whittleton Creek missions with the cast and layout of the special assignment A Bitter Pill.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_serial_killer", G::Variants, "Whittleton Creek: The Serial Killer",
        "Percent of Whittleton Creek missions with the cast of the elusive target The Serial Killer, in daylight.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},

    // --- Maps: Starting locations --------------------------------------------------------------------------------
    SettingInfo {"even_starting_locations", G::Starts, "Even starting locations",
        "Gives every starting location on the map about the same chance. With Start blended in on, each bench, "
        "railing and bar table spot counts too: with 4 starting locations and 4 blend spots, 47 starts blended in "
        "half the time. Showdowns never use the blend spots.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"blend_starts", G::Starts, "Start blended in",
        "Some missions start with 47 already blended in at a bench, railing or bar table, in his suit. Not in "
        "showdowns or on some map variants.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"blend_start_chance", G::Starts, "Blend start chance",
        "Percent of missions that start 47 blended in, on maps that have such spots. Ignored while Even starting "
        "locations is on.",
        T::Int, "35", 0, 100, 5, false, {}, "blend_starts", {}, "%", nullptr,
        "even_starting_locations", "Set by Even starting locations"},

    // --- Maps: Doors & locks --------------------------------------------------------------------------------------
    SettingInfo {"door_locks", G::Doors, "Shuffle door locks",
        "In missions and showdowns, the mod unlocks some locked doors you could pick open and locks as many "
        "unlocked ones. It leaves keycard and keypad doors alone, and keys still open the same doors.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"door_locks_share_min", G::Doors, "Fewest swapped",
        "Each mission swaps a random share of its locked doors, between this percent and Most swapped.",
        T::Int, "50", 0, 100, 5, false, {}, "door_locks", {}, "%", nullptr},
    SettingInfo {"door_locks_share_max", G::Doors, "Most swapped",
        "The most a mission swaps, in percent of its locked doors. Below Fewest swapped, it counts as Fewest "
        "swapped. 100: up to all of them.",
        T::Int, "100", 0, 100, 5, false, {}, "door_locks", {}, "%", nullptr},

    // --- Maps: Possible targets -----------------------------------------------------------------------------------
    SettingInfo {"target_pool", G::Targets, "Shuffle possible targets",
        "Swaps some of the NPCs who can become targets for others, mostly people who walk around, plus some guards. "
        "A new target may be hard or impossible to reach. Not in showdowns.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"target_pool_swap_min", G::Targets, "Fewest swapped",
        "Each mission swaps a random share of its possible targets, between this percent and Most swapped.",
        T::Int, "35", 0, 100, 5, false, {}, "target_pool", {}, "%", nullptr},
    SettingInfo {"target_pool_swap_max", G::Targets, "Most swapped",
        "The most a mission swaps, in percent of its possible targets. Below Fewest swapped, it counts as Fewest "
        "swapped. 100: up to all of them.",
        T::Int, "100", 0, 100, 5, false, {}, "target_pool", {}, "%", nullptr},
    SettingInfo {"target_pool_any_guard", G::Targets, "Any guard may become a target",
        "On every map, any guard can join the possible targets. Off: only NPCs known to walk around that map can.",
        T::Bool, "true", 0, 0, 0, false, {}, "target_pool", {}, {}, nullptr},

    // --- Maps: Enforcers ------------------------------------------------------------------------------------------
    SettingInfo {"enforcers", G::Enforcers, "Shuffle enforcers",
        "In missions and showdowns, some enforcers hand their role to another NPC of the same kind (guard to "
        "guard, civilian to civilian), so different NPCs see through your disguises. The number of enforcers stays "
        "the same.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"enforcers_share_min", G::Enforcers, "Fewest moved",
        "Each mission moves a random share of its enforcers, between this percent and Most moved.",
        T::Int, "55", 0, 100, 5, false, {}, "enforcers", {}, "%", nullptr},
    SettingInfo {"enforcers_share_max", G::Enforcers, "Most moved",
        "The most a mission moves, in percent of its enforcers. Below Fewest moved, it counts as Fewest moved. "
        "100: up to all of them.",
        T::Int, "90", 0, 100, 5, false, {}, "enforcers", {}, "%", nullptr},
    SettingInfo {"enforcers_include_late", G::Enforcers, "Include NPCs who arrive later",
        "NPCs who arrive after the mission starts take part, but swap only with each other.",
        T::Bool, "true", 0, 0, 0, false, {}, "enforcers", {}, {}, nullptr},
    SettingInfo {"enforcers_include_targets", G::Enforcers, "Include possible targets",
        "Possible targets may lose or gain the enforcer role.",
        T::Bool, "true", 0, 0, 0, false, {}, "enforcers", {}, {}, nullptr},
    SettingInfo {"enforcers_include_sentries", G::Enforcers, "Include sentries",
        "Checkpoint guards (who frisk you or check invitations) take part.",
        T::Bool, "true", 0, 0, 0, false, {}, "enforcers", {}, {}, nullptr},
    SettingInfo {"enforcers_any_brick", G::Enforcers, "Move across NPC groups",
        "An enforcer with no one to swap with in its own group of NPCs may hand its role to an NPC from another "
        "group.",
        T::Bool, "true", 0, 0, 0, false, {}, "enforcers", {}, {}, nullptr},

    // --- Guards & AI: AI difficulty -------------------------------------------------------------------------------
    SettingInfo {"dials", G::Dials, "Random AI difficulty",
        "Every mission rolls its own hearing, attention, search times, damage and more, usually harder than the "
        "game's. The Status tab shows the results.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"dials_sigma", G::Dials, "Spread",
        "How far the random values can stray from the game's values. Higher: bigger swings. 0: no change.",
        T::Number, "0.7", 0, 1.5, 0.05, false, {}, "dials", {}, {}, nullptr},
    SettingInfo {"dials_lean", G::Dials, "Lean toward harder",
        "How much the random values lean toward harder. 0: easier and harder are equally likely. Below 0: they lean "
        "toward easier.",
        T::Number, "0.5", -2, 2, 0.1, false, {}, "dials", {}, {}, nullptr},
    SettingInfo {"dials_min", G::Dials, "Lowest multiplier",
        "The lowest a value can go: 0.5 is half the game's value. Keep it at or below the highest multiplier.",
        T::Number, "0.4", 0.05, 1, 0.05, false, {}, "dials", {}, "x", nullptr},
    SettingInfo {"dials_max", G::Dials, "Highest multiplier",
        "The highest a value can go: 2 is twice the game's value.",
        T::Number, "3", 1, 5, 0.1, false, {}, "dials", {}, "x", nullptr},
    SettingInfo {"dials_off", G::Dials, "Values never changed",
        "Check the AI difficulty values that always keep the game's value. The Status tab shows what each one "
        "does.",
        T::List, "", 0, 0, 0, false, {}, "dials", {}, {}, nullptr},

    // --- Guards & AI: Guard senses --------------------------------------------------------------------------------
    SettingInfo {"sensor_dials", G::Senses, "Random guard senses",
        "With Random AI difficulty on: each mission also randomizes how guards see 47 (how far they see, how fast "
        "they react, how long they keep following).",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"sensor_dials_off", G::Senses, "Senses never changed",
        "Check the guard senses that always keep the game's value.",
        T::List, "", 0, 0, 0, false, {}, "sensor_dials", {}, {}, nullptr},

    // --- Guards & AI: Footsteps -----------------------------------------------------------------------------------
    SettingInfo {"footsteps", G::Footsteps, "Guards hear footsteps",
        "Guards hear 47 make the movements checked below when he's trespassing or in a hostile area. How far away "
        "they hear him changes each mission.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},

    // --- Footsteps: a heard footstep is investigated (Investigations.h); listed before the movements ---
    SettingInfo {"footsteps_investigate", G::Footsteps, "Guards investigate footsteps",
        "A guard who hears 47 trespassing can come over to check instead of only turning to look. At most one check "
        "every 8 seconds, and one every 20 seconds per guard.",
        T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}, nullptr},
    SettingInfo {"footsteps_investigate_chance", G::Footsteps, "Investigate chance",
        "How often a guard who hears 47's footsteps comes over to check, instead of only turning to look.",
        T::Int, "70", 0, 100, 5, false, {}, "footsteps_investigate", {}, "%", nullptr},
    SettingInfo {"footsteps_crouch_run", G::Footsteps, "Crouch running heard",
        "Guards hear 47 crouch running.", T::Bool, "false", 0, 0, 0, false, {}, "footsteps", {}, {}, nullptr},
    SettingInfo {"footsteps_crouch_walk", G::Footsteps, "Crouch walking heard",
        "Guards hear 47 crouch walking. Off by default: crouching is how you sneak.",
        T::Bool, "false", 0, 0, 0, false, {}, "footsteps", {}, {}, nullptr},
    SettingInfo {"footsteps_run", G::Footsteps, "Running heard",
        "Guards hear 47 running.", T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}, nullptr},
    SettingInfo {"footsteps_crouch_walk_slow", G::Footsteps, "Slow crouch walking heard",
        "Guards hear 47 crouch walking slowly.", T::Bool, "false", 0, 0, 0, false, {}, "footsteps", {}, {}, nullptr},
    SettingInfo {"footsteps_walk_slow", G::Footsteps, "Slow walking heard",
        "Guards hear 47 walking slowly.", T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}, nullptr},
    SettingInfo {"footsteps_walk", G::Footsteps, "Walking heard",
        "Guards hear 47 walking.", T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}, nullptr},

    // Footstep ranges.
    SettingInfo {"footsteps_walk_range", G::Footsteps, "Walk range",
        "How far away guards hear 47 walking, before each mission's random change.", T::Number, "10", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", nullptr, {}, {}, {}, "How far away guards hear 47 walking.",
        {}, {}, "footsteps_walk"},
    SettingInfo {"footsteps_walk_slow_range", G::Footsteps, "Slow walk range",
        "How far away guards hear 47 walking slowly, before each mission's random change.", T::Number, "6", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", nullptr, {}, {}, {}, "How far away guards hear 47 walking slowly.",
        {}, {}, "footsteps_walk_slow"},
    SettingInfo {"footsteps_run_range", G::Footsteps, "Run range",
        "How far away guards hear 47 running, before each mission's random change.", T::Number, "18", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", nullptr, {}, {}, {}, "How far away guards hear 47 running.",
        {}, {}, "footsteps_run"},
    SettingInfo {"footsteps_crouch_walk_range", G::Footsteps, "Crouch walk range",
        "How far away guards hear 47 crouch walking, before each mission's random change.", T::Number, "4", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", nullptr, {}, {}, {}, "How far away guards hear 47 crouch walking.",
        {}, {}, "footsteps_crouch_walk"},
    SettingInfo {"footsteps_crouch_walk_slow_range", G::Footsteps, "Slow crouch walk range",
        "How far away guards hear 47 crouch walking slowly, before each mission's random change.", T::Number, "2",
        0.5, 30, 0.5, false, {}, "footsteps", {}, "m", nullptr, {}, {}, {}, "How far away guards hear 47 crouch walking slowly.",
        {}, {}, "footsteps_crouch_walk_slow"},
    SettingInfo {"footsteps_crouch_run_range", G::Footsteps, "Crouch run range",
        "How far away guards hear 47 crouch running, before each mission's random change.", T::Number, "8", 0.5, 30, 0.5,
        false, {}, "footsteps", {}, "m", nullptr, {}, {}, {}, "How far away guards hear 47 crouch running.",
        {}, {}, "footsteps_crouch_run"},
    SettingInfo {"footsteps_sigma", G::Footsteps, "Footstep spread",
        "How far each mission's footstep ranges can stray from the ranges above. Separate from the AI difficulty "
        "spread.",
        T::Number, "0.15", 0, 1, 0.05, false, {}, "footsteps", {}, {}, nullptr},
    SettingInfo {"footsteps_lean", G::Footsteps, "Footstep lean",
        "How much footstep ranges lean toward longer. 0: shorter and longer are equally likely.",
        T::Number, "0", -2, 2, 0.1, false, {}, "footsteps", {}, {}, nullptr},
    SettingInfo {"footsteps_min", G::Footsteps, "Footstep lowest multiplier",
        "The shortest a footstep range can get: 0.5 is half the range set above.",
        T::Number, "0.7", 0.1, 1, 0.05, false, {}, "footsteps", {}, "x", nullptr},
    SettingInfo {"footsteps_max", G::Footsteps, "Footstep highest multiplier",
        "The longest a footstep range can get: 2 is twice the range set above.",
        T::Number, "1.4", 1, 3, 0.1, false, {}, "footsteps", {}, "x", nullptr},

    // --- Guards & AI: Backup guards (Investigations.h) --------------------------------------------------------------
    SettingInfo {"backup_guard", G::Backup, "Backup checks on a guard who never reported back",
        "When a guard radios in a noise and 47 takes him down before he's done checking, another guard may come "
        "looking.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"backup_guard_chance", G::Backup, "Backup chance",
        "How often a guard taken down after radioing in a noise brings a backup. Each backup rolls this once, "
        "when 47 takes the guard down.",
        T::Int, "85", 0, 100, 5, false, {}, "backup_guard", {}, "%", nullptr},
    SettingInfo {"backup_guard_delay_min", G::Backup, "Backup arrives after at least",
        "The shortest time after 47 takes the guard down before the backup sets off.",
        T::Int, "15", 0, 120, 5, false, {}, "backup_guard", {}, "s", nullptr},
    SettingInfo {"backup_guard_delay_max", G::Backup, "Backup arrives after at most",
        "The longest time after 47 takes the guard down before the backup sets off. Each backup picks a time "
        "between the two.",
        T::Int, "35", 0, 120, 5, false, {}, "backup_guard", {}, "s", nullptr},
    SettingInfo {"backup_guard_notice", G::Backup, "Show backup notices",
        "Short messages above the minimap: \"Backup has been called\" when the backup sets off, then \"Backup is on the "
        "way\" when a guard answers and comes to check (\"Someone is coming to investigate\" when a civilian gets there "
        "first). No second message when nobody comes.",
        T::Bool, "true", 0, 0, 0, false, {}, "backup_guard", {}, {}, nullptr},

    // --- Guards & AI: Sick NPCs -----------------------------------------------------------------------------------
    SettingInfo {"new_york_toilet_fix", G::SickNpcs, "Fix applicant not occupying toilet in New York",
        "In New York, an NPC made sick by emetic poison can use the toilet by the second-floor waiting lounge, except "
        "while the job applicant is in that bathroom. Off: as in the normal game, they can use it only while he's in "
        "there.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.newYorkToiletFix)},
    SettingInfo {"sick_spot_kills", G::SickNpcs, "Sick NPCs prefer going where you can kill them",
        "An NPC made sick by emetic poison prefers to throw up where 47 can kill them: a toilet or other water to "
        "drown them in, or a ledge or railing to push them off. Off: they pick a place as in the normal game.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.sickSpotKills)},
    SettingInfo {"sick_spot_kill_boost", G::SickNpcs, "How strongly they prefer those places",
        "How much more those places attract a sick NPC than a bin, a bush or a corner. Higher: they walk farther "
        "to reach one. 0: no preference.",
        T::Int, "1000", 0, 1500, 50, false, {}, "sick_spot_kills", {}, {}, FR_GET(c.sickSpotKillBoost)},

    // --- Objectives & money: Common objectives --------------------------------------------------------------------
    SettingInfo {"client_reqs", G::ClientReqs, "Shuffle common objectives",
        "When you choose a syndicate, its missions get random common objectives in place of the game's. As in the "
        "game, the showdown gets the objectives of the syndicate's mission on the same map. The Status tab shows "
        "each syndicate's objectives before you choose.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, kNextSyndicate, {}, nullptr},
    SettingInfo {"client_reqs_mode", G::ClientReqs, "Pick from",
        "A list per syndicate: each syndicate draws its own list of 8 common objectives, and its missions pick from "
        "it. Its book in the safehouse shows the list. Sick Games' book doesn't, but the Status tab does. Every "
        "allowed objective: each mission picks from all the common objectives you allow.",
        T::Choice, "campaign", 0, 0, 0, false, "campaign|mission", "client_reqs", kNextSyndicate, {}, nullptr},
    SettingInfo {"client_reqs_exclude", G::ClientReqs, "Never pick",
        "Check the common objectives the shuffle must never pick. At least eight must stay unchecked; Kill Only "
        "Targets and Do Not Pacify count as one, since a syndicate never gets both.",
        T::List, "3,4,18,72", 0, 0, 0, false, {}, "client_reqs", kNextSyndicate, {}, nullptr},

    // --- Objectives & money: Prestige objectives ------------------------------------------------------------------
    SettingInfo {"prestige_shuffle", G::Prestige, "Shuffle prestige cards",
        "The safehouse laptop offers three random prestige objectives.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"prestige_exclude", G::Prestige, "Never pick",
        "Check the objectives you never want offered. Leave enough for three cards: the first is always Silent "
        "Assassin or Timed, and you get at most one Silent Assassin, one Timed and one Collateral Kill. If the game "
        "rejects a card, one you checked may appear.",
        T::List, "115,117,118,119,120", 0, 0, 0, false, {}, "prestige_shuffle", {}, {}, nullptr},

    // Showdowns: their own switch and list, after the regular ones.
    SettingInfo {"showdown_prestige_shuffle", G::Prestige, "Shuffle showdown prestige cards",
        "Before a showdown, the laptop offers three random showdown objectives, such as Eliminate Leader - During "
        "Tell or Neutralize an Assassin. The first is always a Silent Assassin or Timed one.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"showdown_prestige_exclude", G::Prestige, "Never pick",
        "Check the showdown objectives the laptop must never offer before a showdown. Two must stay unchecked for "
        "the second and third cards. Timed - Pacify Suspects - Silent can be checked while the regular Never pick "
        "list above leaves a Silent Assassin or Timed objective for the first card. If the game turns "
        "down one you left unchecked, a card may show one you checked.",
        T::List, "126", 0, 0, 0, false, {}, "showdown_prestige_shuffle", {}, {}, nullptr},

    // Kept after the shuffle switches on purpose (an exception to the A-Z checkbox order).
    SettingInfo {"arrange_meeting_fix", G::Prestige, "Fix Arrange Meeting",
        "Sometimes a burner phone meeting is confirmed but never starts, so Arrange Meeting fails. This fixes it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.arrangeMeetingFix)},

    // --- Objectives & money: Showdowns ---------------------------------------------------------------------------
    SettingInfo {"suspect_look_marks", G::Showdowns, "Mark suspects' looks in the camera",
        "Look at a showdown suspect through the camera, and each clue gets a check if it fits or an X if it doesn't. "
        "Works on one suspect at a time.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.suspectLookMarks)},

    // --- Objectives & money: Payouts ------------------------------------------------------------------------------
    SettingInfo {"payouts", G::Money, "Random objective payouts",
        "Each objective's payout gets its own random multiplier, the same on the board, in the mission and at the "
        "end. Now and then an objective hits a jackpot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"payout_same_base", G::Money, "One base payout per objective kind",
        "Every prestige objective starts from one base amount, and every common objective from another, lower "
        "one; then each gets its random multiplier. No objective pays more just because the game pays more for "
        "it. Off: each objective starts from the game's amount.",
        T::Bool, "true", 0, 0, 0, false, {}, "payouts", {}, {}, nullptr},
    SettingInfo {"payout_sigma", G::Money, "Spread",
        "How far payouts can stray from the objective's base amount. Higher: bigger swings. 0: no random spread "
        "(Lean, the shared base and jackpots still apply).",
        T::Number, "0.5", 0, 1.5, 0.05, false, {}, "payouts", {}, {}, nullptr},
    SettingInfo {"payout_lean", G::Money, "Lean",
        "Shifts payouts up (above 0) or down (below 0). 0: centered on the objective's base amount.",
        T::Number, "-0.1", -1, 1, 0.05, false, {}, "payouts", {}, {}, nullptr},
    SettingInfo {"payout_min", G::Money, "Lowest multiplier",
        "The lowest a payout can go: 0.5 is half the objective's base amount. Keep it at or below the highest "
        "multiplier.",
        T::Number, "0.5", 0.05, 1, 0.05, false, {}, "payouts", {}, "x", nullptr},
    SettingInfo {"payout_max", G::Money, "Highest multiplier",
        "The highest a payout can go: 2 is twice the objective's base amount. A jackpot adds its bonus on top.",
        T::Number, "2.5", 1, 5, 0.1, false, {}, "payouts", {}, "x", nullptr},
    SettingInfo {"payout_jackpot_chance", G::Money, "Jackpot chance",
        "The percent chance that an objective hits a jackpot. Prestige objectives never do. 0: no jackpots.",
        T::Int, "8", 0, 50, 1, false, {}, "payouts", {}, "%", nullptr},
    SettingInfo {"payout_jackpot_bonus", G::Money, "Jackpot bonus",
        "Merces a jackpot adds to the objective's payout (in steps of 50).",
        T::Number, "5000", 0, 10000, 50, false, {}, "payouts", {}, {}, nullptr},
    SettingInfo {"waive_death_penalty", G::Money, "Skip the penalty for deaths you didn't cause",
        "The game takes 50 merces when a bystander dies (1,000 for a suspect), even when you had nothing to do with "
        "it. On: a death the game itself says you didn't cause is free. Your kills, accidents, poison and explosives "
        "still cost merces, and so do deaths in a crowd.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.waiveDeathPenalty)},

    // --- Objectives & money: Loot money ---------------------------------------------------------------------------
    SettingInfo {"loot_amounts", G::Loot, "Random loot money",
        "Every safe, money mule and supply crate, and the server rack in New York's bank vault, pays a random amount of "
        "merces from the ranges below, usually toward the low end.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"loot_amount_vault_min", G::Loot, "Bank vault: least",
        "The least merces you get for pulling the server rack in New York's bank vault. The loose merces in the vault "
        "use the Safe range. If you set it above Bank vault: most, the two swap.",
        T::Int, "4000", 500, 100000, 500, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_vault_max", G::Loot, "Bank vault: most",
        "The most merces you get for pulling the server rack in New York's bank vault. The loose merces in the vault use "
        "the Safe range.",
        T::Int, "25000", 500, 100000, 500, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_safe_min", G::Loot, "Safe: least",
        "The least merces a safe can hold. If you set it above Safe: most, the two swap.",
        T::Int, "1500", 250, 50000, 250, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_safe_max", G::Loot, "Safe: most",
        "The most merces a safe can hold.",
        T::Int, "10000", 250, 50000, 250, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_crate_min", G::Loot, "Supply crate: least",
        "The least merces a supply crate can offer. If you set it above Supply crate: most, the two swap.",
        T::Int, "250", 50, 10000, 50, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_crate_max", G::Loot, "Supply crate: most",
        "The most merces a supply crate can offer.",
        T::Int, "5000", 50, 10000, 50, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_mule_min", G::Loot, "Money mule: least",
        "The least merces a money mule can carry. If you set it above Money mule: most, the two swap.",
        T::Int, "250", 50, 10000, 50, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_mule_max", G::Loot, "Money mule: most",
        "The most merces a money mule can carry.",
        T::Int, "3500", 50, 10000, 50, true, {}, "loot_amounts", {}, {}, nullptr},

    // --- Safehouse ------------------------------------------------------------------------------------------------
    SettingInfo {"safehouse_coin", G::Safehouse, "Bird's nest coin always spawns",
        "The bird's nest coin in the safehouse always appears, in one of its two nests.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.safehouseCoin)},
    SettingInfo {"supply_crate_coin", G::Safehouse, "Fix supply crate's Outstanding Service coin",
        "The Outstanding Service coin can turn up in the safehouse's supply crate in any syndicate. Off: it turns up "
        "in only one, so in the others the crate opens empty once the coin is all you're missing.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.supplyCrateCoin)},
    SettingInfo {"fishing_script", G::Safehouse, "Scripted fishing catches",
        "In the safehouse, your first catch is a fish, the second the fishing line, the third the pirate saber; "
        "later catches are random. The order starts over on every safehouse visit.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.fishingScript)},
    SettingInfo {"put_gear_away", G::Safehouse, "Put gear away after missions",
        "Weapons go back on the wall and tools go in the tool case, new tools too. With \"Only gear you already own\", "
        "47 keeps weapons that aren't on your wall. If the tool case already has that tool, you keep the extra.",
        T::Choice, "owned", 0, 0, 0, false, "all|owned|off", {}, {}, {}, FR_GET(c.putGearAway)},
    // Essentials only: the Randomizer has Random gear slots.
    SettingInfo {"gear_slots", G::Safehouse, "Gear slots",
        "How many gear slots the safehouse gives you. At 15, the mod changes nothing: you keep the number you've "
        "earned, even if it isn't 15. If you're over the number, the safehouse makes you drop gear before you leave.",
        T::Int, "15", kGearSlotsMin, kGearSlotsMax, 1, false, {}, {}, {}, {}, FR_GET(c.gearSlots)},

    // --- Advanced: Logs -------------------------------------------------------------------------------------------
    // One switch per topic (LogTopics.h), each a "Log: " row, A-Z by label as every checkbox list in the menu is
    // (test_settings_table checks it). The probes, which are no topic, are under Testing tools below.
    SettingInfo {"log_ai_difficulty", G::Logs, "Log: AI difficulty rolls",
        "Logs the AI difficulty values, guard senses and footstep ranges the mod rolls for each mission, and where "
        "poisoned NPCs go to throw up.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logAiDifficulty), {}, {},
        "Log: emetic poison spots",
        "Logs where NPCs made sick by emetic poison go to throw up.",
        "Log: footsteps",
        "Logs how far away guards hear each of 47's movements, and any the mod couldn't set."},
    SettingInfo {"log_common_objectives", G::Logs, "Log: common objective picks",
        "Logs each syndicate's common objectives, the game's and the mod's.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logCommonObjectives)},
    SettingInfo {"log_door_locks", G::Logs, "Log: door lock swaps",
        "Logs which doors the mod locks and unlocks, and why it left the doors alone when it did.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logDoorLocks)},
    SettingInfo {"log_missions", G::Logs, "Log: level loads and syndicate seeds",
        "Logs each level load (with the bricks the game loads for it), the syndicate seed and which of the mod's "
        "features run in it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logMissions), {}, {},
        "Log: level loads",
        "Logs each level load and which of the mod's features run in it."},
    SettingInfo {"log_loadout", G::Logs, "Log: loadout and free items",
        "Logs the random loadout's plan, the items 47 gets, the gear wall items the mission lends him, and the gear "
        "put away after missions.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logLoadout), {}, {},
        "Log: pickup notices, NPC item labels, suspect marks and free items",
        "Logs each pickup notice, the NPC item labels, the showdown camera's suspect marks, the free items and "
        "lockpick 47 gets, and the gear put away after missions."},
    SettingInfo {"log_map_variants", G::Logs, "Log: map variant picks and loading",
        "Logs which map variant each mission gets, how it loads and what it changes (Diana's briefing, mission "
        "stories, closed areas).",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logMapVariants)},
    SettingInfo {"log_money", G::Logs, "Log: payouts and loot amounts",
        "Logs the payout the mod sets for each objective, the merces it puts in each safe, crate, money mule and bank "
        "vault, what each one pays, every gain of merces in a mission, and whether each bystander's death costs merces.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logMoney), {}, {},
        "Log: death penalty",
        "Logs each death penalty the mod skips, and why."},
    SettingInfo {"log_prestige_cards", G::Logs, "Log: prestige card picks",
        "Logs the prestige cards the laptop offers and how they were drawn.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logPrestigeCards), {}, {},
        "Log: Arrange Meeting fix",
        "Logs what the Arrange Meeting fix sees and does."},
    SettingInfo {"log_safehouse", G::Logs, "Log: safehouse coin, crate, fishing and gear slots",
        "Logs where the bird's nest coin appears, whether the supply crate's coin was fixed, each fishing catch, the "
        "gear slots the mod sets and why any of them was left as the game made it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logSafehouse)},
    SettingInfo {"log_supplier_crates", G::Logs, "Log: supplier and supply crates",
        "Logs how the mod changes the supplier's odds and picks, what each supply crate offers (its items and guns) "
        "and what you take, and why any of it was left as the game made it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logSupplierCrates), {}, {},
        "Log: supplier zone",
        "Logs each supplier zone the mod makes small."},
    SettingInfo {"log_targets", G::Logs, "Log: target, enforcer and guard weapon swaps",
        "Logs which NPCs become possible targets, which enforcers swap and which weapons guards get.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logTargets)},
    SettingInfo {"log_weapons", G::Logs, "Log: weapon rarities, holstering, briefcases and sniper rifles",
        "Logs the shuffled weapon rarities, the long melee weapons and the mace 47 can now holster, the briefcases "
        "long melee weapons now fit in and the disguises where sniper rifles were made legal.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logWeapons), {}, {},
        "Log: holstering, briefcases and sniper rifles",
        "Logs the long melee weapons and the mace 47 can now holster, the briefcases long melee weapons now fit in "
        "and the sniper rifles made legal."},
    SettingInfo {"log_safe_spots", G::Logs, "Log: where safes can appear",
        "Logs how many places each mission has for its safe, which one the game picked and where, and what a map "
        "variant placed near it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logSafeSpots)},

    // --- Advanced: Testing tools ----------------------------------------------------------------------------------
    // The probes: no log topics but switches of their own, off by default (two change where 47 starts, one labels
    // every item NPCs carry, the others write a large log or spawn entities in every mission). A-Z by label. The ini
    // keys keep their probe_* names.
    SettingInfo {"probe_npc_item_labels_all", G::Testing, "Label every item NPCs carry",
        "Labels every gun, tool and key the NPCs near 47 carry, including ones 47 already owns or carries, to check "
        "the NPC item labels. Shows the labels even with \"Label NPCs carrying items you don't own\" off (at its Label "
        "range). The \"npc labels:\" lines written to the log (Log: loadout and free items) mark the items only this "
        "shows. Off for normal play.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.probeNpcItemLabelsAll), {}, {}, {},
        "Labels every gun, tool and key the NPCs near 47 carry, including ones 47 already owns or carries, to check "
        "the NPC item labels. Shows the labels even with \"Label NPCs carrying items you don't own\" off (at its Label "
        "range). The \"npc labels:\" lines written to the log (Log: pickup notices, NPC item labels, suspect marks and "
        "free items) mark the items only this shows. Off for normal play."},
    SettingInfo {"probe_roles", G::Testing, "Record NPC movement (for mapping new variants)",
        "Writes where every NPC is every 5 s for the whole mission, and who is knocked out or killed, to the log "
        "for scripts/gen-mover-table.py, which builds the target pool's table of NPCs that walk around. After a "
        "map variant loads, standing still for 8 s also logs the 8 NPCs nearest 47 (\"variant spot:\"), and "
        "opening a supply crate with supply crate items on logs what stands near it (\"crate spot:\"). A large "
        "log.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"probe_blend_start", G::Testing, "Start at each blend spot in turn",
        "Every Freelancer mission starts 47 blended in at the map's next blend spot; restart the mission to move "
        "on to the one after. Overrides Starting locations while on. Writes what happened at each spot to the log "
        "(\"blend probe:\" lines), so a bad spot can be reported. With a map variant, only the spots it allows, so "
        "none with the Reflection or a variant that replaces the map. Ambrose Island, Berlin, Chongqing, Colorado, "
        "Marrakesh and Paris have no spots to test.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"probe_hero_spawn", G::Testing, "Start at each spawn in turn",
        "Every Freelancer mission starts 47 at the map's next start; restart the mission to move on to the one after. "
        "Works with every map variant, and includes starts the mod normally avoids. Overrides Starting locations and "
        "Start at each blend spot in turn while on. Writes each start's name, position and place in the order to the "
        "log (\"spawn probe:\" lines), so a bad start can be reported.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"probe_effective_values", G::Testing, "Verify the AI uses the mod's difficulty",
        "In each Freelancer mission, asks the game's own difficulty readers for a few values (guards' attention "
        "gain, how far footsteps and a gunshot are heard) at the start of play, after 5 s and after 30 s, and "
        "writes them to the log beside what the mod set (\"effective value at\" lines). Guard senses are not "
        "covered.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}, nullptr},

    // --- Where it works (Places.h) --------------------------------------------------------------------------------
    // Backup Investigations and Loud Footsteps only.
    SettingInfo {"where_campaign", G::Places, "Campaign",
        "Main story missions and special assignments.", T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.whereCampaign)},
    SettingInfo {"where_escalations", G::Places, "Escalations",
        "Escalation contracts.", T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.whereEscalations)},
    SettingInfo {"where_freelancer", G::Places, "Freelancer",
        "Freelancer missions.", T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.whereFreelancer)},
};
// clang-format on
#pragma GCC diagnostic pop

#undef FR_GET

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

namespace {

// The edition's rows, section by section in its order, each section's groups in enum order. The Randomizer's keep the
// table's order. In the others, General keeps table order (Mod enabled, then the updater rows); every other group goes
// A-Z by label (its checkboxes; any other row keeps its place), each row followed by its refinements (rows whose switch
// is in the same group).
std::vector<const SettingInfo*> BuildTable(Edition edition) {
    std::vector<const SettingInfo*> held;

    for (const SettingInfo& info : kTable) {
        if (EditionHas(edition, FeatureOfSetting(info)))
            held.push_back(&info);
    }

    if (edition == Edition::Randomizer)
        return held;

    std::vector<const SettingInfo*> out;

    for (const SettingSection section : SettingSectionsFor(edition)) {
        for (size_t g = 0; g < static_cast<size_t>(SettingGroup::Count); ++g) {
            const SettingGroup group = static_cast<SettingGroup>(g);

            if (SettingSectionOf(edition, group) != section)
                continue;

            std::vector<const SettingInfo*> rows;

            for (const SettingInfo* info : held) {
                if (DisplayGroup(edition, *info) == group)
                    rows.push_back(info);
            }

            if (group == SettingGroup::General) {
                out.insert(out.end(), rows.begin(), rows.end());
                continue;
            }

            const auto inGroup = [&rows](std::string_view key) {
                return std::any_of(rows.begin(), rows.end(), [key](const SettingInfo* row) { return row->key == key; });
            };
            std::vector<const SettingInfo*> tops;

            for (const SettingInfo* row : rows) {
                const std::string_view parent = SettingParent(edition, *row);

                if (parent.empty() || !inGroup(parent))
                    tops.push_back(row);
            }

            // The rows that are no checkbox keep their places, and the checkboxes are sorted among theirs, except
            // Guards investigate footsteps, which stays ahead of the movement checkboxes.
            std::vector<size_t> places;
            std::vector<const SettingInfo*> sorted;

            for (size_t i = 0; i < tops.size(); ++i) {
                if (SettingIsCheckbox(*tops[i])) {
                    places.push_back(i);
                    sorted.push_back(tops[i]);
                }
            }

            std::stable_sort(sorted.begin(), sorted.end(), [edition](const SettingInfo* a, const SettingInfo* b) {
                const bool aFirst = a->key == "footsteps_investigate";
                const bool bFirst = b->key == "footsteps_investigate";

                if (aFirst || bFirst)
                    return aFirst && !bFirst;

                return LessNoCase(SettingLabel(edition, *a), SettingLabel(edition, *b));
            });

            for (size_t i = 0; i < places.size(); ++i)
                tops[places[i]] = sorted[i];

            // A row, then its refinements in table order (each followed by its own).
            const auto append = [&](const auto& self, const SettingInfo* row) -> void {
                out.push_back(row);

                for (const SettingInfo* child : rows) {
                    if (SettingParent(edition, *child) == row->key)
                        self(self, child);
                }
            };

            for (const SettingInfo* top : tops)
                append(append, top);
        }
    }

    return out;
}

// One value per edition, by its place in the enum.
template <typename Make>
auto PerEdition(Make make) {
    std::array<decltype(make(Edition::Randomizer)), kEditionCount> out;

    for (size_t i = 0; i < kEditionCount; ++i)
        out[i] = make(static_cast<Edition>(i));

    return out;
}

std::string LogsIntro(Edition edition) {
    const std::string file = std::string(EditionOf(edition).modName) + ".log";

    // A small edition may have a single switch, and its log names no items.
    if (IsSmallEdition(edition))
        return "What the mod did, and why it did nothing when it didn't, goes into the log file, " + file +
               ", next to the mod. Turn a log setting off to leave its lines out; nothing in the game changes. Some "
               "lines are always written: the mod loading, the settings it read, the guards it sends to check, and "
               "errors. The log holds file paths on your PC: check it before you share it.";

    // Essentials has no loadouts or syndicate seeds, so its log holds less.
    const std::string_view holds = edition == Edition::Essentials
                                       ? "items and file paths on your PC"
                                       : "items, loadouts, objectives and syndicate seeds and file paths on your PC";
    return "These switches decide what goes into the log file, " + file +
           ", next to the mod; they change nothing in the game. A few essential lines are always written: the "
           "mod loading, the settings it read, and errors. The switches are on by default and write what each "
           "feature did and why it did nothing when it didn't, enough to look into a problem. The log holds your " +
           std::string(holds) + ": check it before you share it.";
}

} // namespace

std::span<const SettingInfo* const> SettingsTableFor(Edition edition) {
    static const auto s_Tables = PerEdition(BuildTable);
    return s_Tables[static_cast<size_t>(edition)];
}

std::span<const SettingInfo* const> SettingsTable() {
    return SettingsTableFor(BuiltEdition());
}

const SettingInfo* FindSetting(std::string_view key) {
    return FindSettingIn(BuiltEdition(), key);
}

const SettingInfo* FindSettingIn(Edition edition, std::string_view key) {
    for (const SettingInfo* info : SettingsTableFor(edition)) {
        if (info->key == key)
            return info;
    }

    return nullptr;
}

SettingGroup DisplayGroup(Edition edition, const SettingInfo& info) {
    switch (edition) {
        case Edition::Randomizer:
        case Edition::Backup:
        case Edition::Footsteps: return info.group;
        case Edition::Essentials: break;
    }

    if (info.group == SettingGroup::General || info.group == SettingGroup::Logs || info.group == SettingGroup::Testing)
        return info.group;

    return FeatureGroupOf(FeatureOfSetting(info)).essentialsGroup;
}

std::string_view SettingParent(Edition edition, const SettingInfo& info) {
    return IsSmallEdition(edition) && !info.smallParent.empty() ? info.smallParent : info.parent;
}

std::string_view SettingLabel(Edition edition, const SettingInfo& info) {
    if (IsSmallEdition(edition) && !info.smallLabel.empty())
        return info.smallLabel;

    return edition != Edition::Randomizer && !info.soloLabel.empty() ? info.soloLabel : info.label;
}

std::string_view SettingHelp(Edition edition, const SettingInfo& info) {
    if (IsSmallEdition(edition) && !info.smallHelp.empty())
        return info.smallHelp;

    return edition != Edition::Randomizer && !info.soloHelp.empty() ? info.soloHelp : info.help;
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

std::span<const SettingSection> SettingSectionsFor(Edition edition) {
    using S = SettingSection;
    static constexpr std::array s_Randomizer {S::General,         S::WeaponsGear, S::Maps,    S::Guards,
                                              S::ObjectivesMoney, S::Safehouse,   S::Advanced};
    static constexpr std::array s_Essentials {
        S::General, S::FreeItems, S::UnownedItems, S::Weapons, S::MissionsObjectives, S::Safehouse, S::Advanced};

    static constexpr std::array s_Backup {S::General, S::Places, S::Backup, S::Advanced};
    static constexpr std::array s_Footsteps {S::General, S::Places, S::Footsteps, S::Advanced};

    switch (edition) {
        case Edition::Randomizer: break;
        case Edition::Essentials: return s_Essentials;
        case Edition::Backup: return s_Backup;
        case Edition::Footsteps: return s_Footsteps;
    }

    return s_Randomizer;
}

std::string_view SettingGroupName(SettingGroup group) {
    switch (group) {
        case SettingGroup::General: return "General";
        case SettingGroup::Loadout: return "Loadout";
        case SettingGroup::Briefcases: return "Briefcases";
        case SettingGroup::GearSlots: return "Gear slots";
        case SettingGroup::FreeItems: return "Free items";
        case SettingGroup::Supplier: return "Supplier";
        case SettingGroup::Crates: return "Supply crates";
        case SettingGroup::Rarity: return "Weapon rarity";
        case SettingGroup::WeaponsMisc: return "Miscellaneous";
        case SettingGroup::Variants: return "Map variants";
        case SettingGroup::Starts: return "Starting locations";
        case SettingGroup::Doors: return "Doors & locks";
        case SettingGroup::Targets: return "Possible targets";
        case SettingGroup::Enforcers: return "Enforcers";
        case SettingGroup::Dials: return "AI difficulty";
        case SettingGroup::Senses: return "Guard senses";
        case SettingGroup::Footsteps: return "Footsteps";
        case SettingGroup::Backup: return "Backup guards";
        case SettingGroup::SickNpcs: return "Sick NPCs";
        case SettingGroup::ClientReqs: return "Common objectives";
        case SettingGroup::Prestige: return "Prestige objectives";
        case SettingGroup::Showdowns: return "Showdowns";
        case SettingGroup::Money: return "Payouts";
        case SettingGroup::Loot: return "Loot money";
        case SettingGroup::Safehouse: return "Coin, crate, fishing and gear";
        case SettingGroup::Logs: return "Logs";
        case SettingGroup::Testing: return "Testing tools";
        case SettingGroup::EssentialsUnowned: return "Items you don't own";
        case SettingGroup::EssentialsWeapons: return "Weapons";
        case SettingGroup::EssentialsMissions: return "Missions & Objectives";
        case SettingGroup::Places: return "Where it works";
        case SettingGroup::Count: break;
    }

    return "?";
}

std::string_view SettingGroupIntro(Edition edition, SettingGroup group) {
    if (group == SettingGroup::FreeItems)
        return "Start each mission with items you'd otherwise fetch from the safehouse.";

    if (group == SettingGroup::Starts)
        return "Where 47 starts each mission. Freelancer picks a starting location; these settings can start him "
               "blended in at a bench, railing or table instead, or spread his starts evenly. With both off, "
               "47 always starts where Freelancer puts him.";

    // It names the edition's log file.
    if (group == SettingGroup::Logs) {
        static const auto s_Intros = PerEdition(LogsIntro);
        return s_Intros[static_cast<size_t>(edition)];
    }

    if (group == SettingGroup::Testing)
        return "For testing the mod. Leave these off when you play: They change behavior or perform a lot of work "
               "that isn't necessary for normal play.";

    return {};
}

namespace {

SettingSection EssentialsSectionOf(SettingGroup group) {
    switch (group) {
        case SettingGroup::General: return SettingSection::General;
        case SettingGroup::FreeItems: return SettingSection::FreeItems;
        case SettingGroup::EssentialsUnowned: return SettingSection::UnownedItems;
        case SettingGroup::EssentialsWeapons: return SettingSection::Weapons;
        case SettingGroup::EssentialsMissions: return SettingSection::MissionsObjectives;
        case SettingGroup::Safehouse: return SettingSection::Safehouse;
        case SettingGroup::Logs:
        case SettingGroup::Testing: return SettingSection::Advanced;
        default: return SettingSection::Count;
    }
}

SettingSection SmallSectionOf(Edition edition, SettingGroup group) {
    switch (group) {
        case SettingGroup::General: return SettingSection::General;
        case SettingGroup::Places: return SettingSection::Places;
        case SettingGroup::Backup: return edition == Edition::Backup ? SettingSection::Backup : SettingSection::Count;
        case SettingGroup::Footsteps:
            return edition == Edition::Footsteps ? SettingSection::Footsteps : SettingSection::Count;
        case SettingGroup::Logs: return SettingSection::Advanced;
        default: return SettingSection::Count;
    }
}

} // namespace

SettingSection SettingSectionOf(Edition edition, SettingGroup group) {
    switch (edition) {
        case Edition::Randomizer: break;
        case Edition::Essentials: return EssentialsSectionOf(group);
        case Edition::Backup:
        case Edition::Footsteps: return SmallSectionOf(edition, group);
    }

    switch (group) {
        case SettingGroup::General: return SettingSection::General;
        case SettingGroup::Loadout:
        case SettingGroup::Briefcases:
        case SettingGroup::GearSlots:
        case SettingGroup::FreeItems:
        case SettingGroup::Supplier:
        case SettingGroup::Crates:
        case SettingGroup::Rarity:
        case SettingGroup::WeaponsMisc: return SettingSection::WeaponsGear;
        case SettingGroup::Variants:
        case SettingGroup::Starts:
        case SettingGroup::Doors:
        case SettingGroup::Targets:
        case SettingGroup::Enforcers: return SettingSection::Maps;
        case SettingGroup::Dials:
        case SettingGroup::Senses:
        case SettingGroup::Footsteps:
        case SettingGroup::Backup:
        case SettingGroup::SickNpcs: return SettingSection::Guards;
        case SettingGroup::ClientReqs:
        case SettingGroup::Prestige:
        case SettingGroup::Showdowns:
        case SettingGroup::Money:
        case SettingGroup::Loot: return SettingSection::ObjectivesMoney;
        case SettingGroup::Safehouse: return SettingSection::Safehouse;
        case SettingGroup::Logs:
        case SettingGroup::Testing: return SettingSection::Advanced;
        case SettingGroup::EssentialsUnowned:
        case SettingGroup::EssentialsWeapons:
        case SettingGroup::EssentialsMissions:
        case SettingGroup::Places:
        case SettingGroup::Count: break;
    }

    return SettingSection::Count;
}

std::string_view SettingSectionName(Edition, SettingSection section) {
    switch (section) {
        case SettingSection::General: return "General";
        case SettingSection::WeaponsGear: return "Weapons & gear";
        case SettingSection::Maps: return "Maps";
        case SettingSection::Guards: return "Guards & AI";
        case SettingSection::ObjectivesMoney: return "Objectives & money";
        case SettingSection::Safehouse: return "Safehouse";
        case SettingSection::Advanced: return "Advanced";
        case SettingSection::FreeItems: return "Free items";
        case SettingSection::UnownedItems: return "Items you don't own";
        case SettingSection::Weapons: return "Weapons";
        case SettingSection::MissionsObjectives: return "Missions & Objectives";
        case SettingSection::Places: return "Where it works";
        case SettingSection::Backup: return "Backup";
        case SettingSection::Footsteps: return "Footsteps";
        case SettingSection::Count: break;
    }

    return "?";
}

std::string_view SettingSectionIntro(Edition, SettingSection section) {
    // Essentials' Free items has none here: its group's intro (SettingGroupIntro) shows under the heading.
    if (section == SettingSection::UnownedItems)
        return "Spot the weapons and tools you don't own yet.";

    if (section == SettingSection::Weapons)
        return "Carry some weapons more easily.";

    if (section == SettingSection::MissionsObjectives)
        return "Fixes and small helps for missions, prestige objectives and showdowns.";

    if (section == SettingSection::Places)
        return "Never runs in elusive targets, sniper missions or player-made contracts.";

    // What the mod does: the Randomizer says it in the feature's switch, which the small editions don't have.
    if (section == SettingSection::Backup)
        return "When a guard radios in a noise and 47 takes him down before he's done checking, another guard may "
               "come.";

    if (section == SettingSection::Footsteps)
        return "Guards hear 47's footsteps and come to check.";

    if (section == SettingSection::Advanced)
        return "For troubleshooting and testing: most players never need to change these.";

    return {};
}

std::vector<SettingGroup> SettingSectionGroups(Edition edition, SettingSection section) {
    std::vector<SettingGroup> out;
    const std::span<const SettingInfo* const> table = SettingsTableFor(edition);

    for (size_t i = 0; i < static_cast<size_t>(SettingGroup::Count); ++i) {
        const SettingGroup group = static_cast<SettingGroup>(i);

        if (SettingSectionOf(edition, group) != section)
            continue;

        if (std::any_of(table.begin(), table.end(),
                        [&](const SettingInfo* info) { return DisplayGroup(edition, *info) == group; }))
            out.push_back(group);
    }

    return out;
}

bool SettingGroupIsSection(Edition edition, SettingGroup group) {
    const SettingSection section = SettingSectionOf(edition, group);

    if (SettingSectionGroups(edition, section).size() != 1)
        return false;

    // The other editions are flat: a section's only group never folds. The Randomizer folds one whose name differs from
    // its section's (Safehouse's "Coin, crate, fishing and gear").
    return edition != Edition::Randomizer || SettingGroupName(group) == SettingSectionName(edition, section);
}

std::string_view SettingAppliesText(SettingApplies applies) {
    return SettingAppliesTextIn(BuiltEdition(), applies);
}

std::string_view SettingAppliesTextIn(Edition edition, SettingApplies applies) {
    switch (applies) {
        case SettingApplies::Restart: return "after restarting the game";
        case SettingApplies::NextSyndicate: return "with the next syndicate you choose";
        case SettingApplies::Now: return "at once";
        case SettingApplies::NextLoad: break;
    }

    return IsSmallEdition(edition) ? "at the next mission start or restart"
                                   : "at the next mission start, restart or safehouse visit";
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

std::string SettingChoiceLabel(const SettingInfo& info, std::string_view choice) {
    if (info.key == "variant_force") {
        if (choice.empty())
            return "Off: the chances decide";

        if (choice == "none")
            return "Every map stays normal";

        if (const SettingInfo* chance = FindSetting("variant_chance_" + std::string(choice)))
            return std::string(chance->label);
    }

    // Plain names for the choices; the ini keeps the ids.
    struct Named {
        std::string_view key, choice, label;
    };
    static constexpr std::array kNamed = {
        Named {"client_reqs_mode", "campaign", "A list per syndicate"},
        Named {"client_reqs_mode", "mission", "Every allowed objective"},
        Named {"update_channel", "stable", "Stable"},
        Named {"update_channel", "beta", "Beta"},
        Named {"put_gear_away", "all", "Everything you didn't bring"},
        Named {"put_gear_away", "owned", "Only gear you already own"},
        Named {"put_gear_away", "off", "Off"},
    };

    for (const Named& named : kNamed) {
        if (named.key == info.key && named.choice == choice)
            return std::string(named.label);
    }

    return choice.empty() ? std::string("(off)") : std::string(choice);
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

std::vector<SettingListOption> SettingListOptions(const SettingInfo& info) {
    const SettingsExtension* s_Extension = BuiltSettingsExtension();
    return s_Extension ? s_Extension->listOptions(info) : std::vector<SettingListOption> {};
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

std::set<int32_t> SettingListIds(const SettingInfo& info, std::string_view text) {
    const SettingsExtension* s_Extension = BuiltSettingsExtension();
    return s_Extension ? s_Extension->listIds(info, text) : std::set<int32_t> {};
}

std::string SettingListToggle(const SettingInfo& info, std::string_view text, int32_t id, bool on) {
    const SettingsExtension* s_Extension = BuiltSettingsExtension();
    return s_Extension ? s_Extension->listToggle(info, text, id, on) : std::string(text);
}

bool SettingListLeavesEnough(const SettingInfo& info, const std::set<int32_t>& ids,
                             const std::set<int32_t>* p_PrestigeExclude) {
    const SettingsExtension* s_Extension = BuiltSettingsExtension();
    return s_Extension ? s_Extension->listLeavesEnough(info, ids, p_PrestigeExclude) : true;
}

bool SettingListMustClear(const SettingInfo& info, const std::set<int32_t>& ids,
                          const std::set<int32_t>* p_PrestigeExclude) {
    return !SettingListLeavesEnough(info, ids, p_PrestigeExclude) &&
           SettingListLeavesEnough(info, {}, p_PrestigeExclude);
}

std::string_view SettingListLockedTip(const SettingInfo& info) {
    if (info.key == "random_loadout_briefcase_exclude")
        return "Uncheck another first: at least one stays unchecked.";

    return "Uncheck another first: the shuffle needs enough left to pick from.";
}

std::string_view SettingListLockedFooter(const SettingInfo& info) {
    if (info.key == "random_loadout_briefcase_exclude")
        return "The dimmed one stays unchecked: at least one must be.";

    return "The dimmed ones must stay unchecked: the shuffle needs enough left to pick from.";
}

} // namespace fr
