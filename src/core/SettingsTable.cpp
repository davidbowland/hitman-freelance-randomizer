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
        "with a little more risk. Switching back to Stable keeps your version until a newer stable release is out.",
        T::Choice, "stable", 0, 0, 0, false, "stable|beta", "check_for_updates", kNow, {},
        +[](const Config& c) { return std::string(UpdateChannelName(c.updateChannel)); }},
    SettingInfo {"auto_update", G::General, "Install updates automatically",
        "Downloads and installs a new version when one is found; it runs from the next game start.",
        T::Bool, "false", 0, 0, 0, false, {}, "check_for_updates", kNow, {}, FR_GET(c.autoUpdate)},

    // --- Weapons & gear: Loadout ----------------------------------------------------------------------------------
    SettingInfo {"random_loadout", G::Loadout, "Random loadout",
        "At the start of each Freelancer mission, the mod fills the gear slots you left empty with items you own: "
        "a lockpick, what the prestige objective and common objectives need (the common objective that pays most "
        "in that mission first), then random items that fit. Gear wall "
        "items are only lent: they go back on the wall after the mission, even if 47 drops, throws or uses them, "
        "carries them out or the mission fails, so you never have to unpack them in the safehouse (only if 47 also "
        "picked up another one in the mission does it come back in your loadout). Freelancer tools are not lent: "
        "as with any tool, one 47 drops or uses up is gone, and only one he carries out comes back.",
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
        "In a Freelancer mission, a short label over the head of each NPC within range names the weapons and tools "
        "they carry that could go on your gear wall or into your Freelancer tools but that you don't own yet, by the "
        "names the game shows for them. Items you own, carry, or can't keep show nothing.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.npcItemLabels)},
    SettingInfo {"npc_item_labels_range", G::Loadout, "Label range",
        "How far from 47 an NPC can be and still get a label, in steps of 5 m.", T::Number, "20", 5, 50, 5, false, {},
        "npc_item_labels", {}, "m", FR_GET(c.npcItemLabelsRange)},
    SettingInfo {"npc_item_labels_keys", G::Loadout, "Also label keys you don't have",
        "The labels also name the keys and keycards NPCs carry, except any that 47 carries now.",
        T::Bool, "true", 0, 0, 0, false, {}, "npc_item_labels", {}, {}, FR_GET(c.npcItemLabelsKeys)},
    SettingInfo {"pickup_notice", G::Loadout, "Show notification when picking up an unowned weapon or tool",
        "When 47 picks up a weapon or tool in a Freelancer mission that could go on your gear wall or into your "
        "Freelancer tools but you don't own yet, a small label above the item you're holding, at the bottom right of "
        "the screen, says \"UNOWNED WEAPON\" or \"UNOWNED TOOL\" over the item's name for 3 seconds. Each item shows "
        "it the first time you pick it up in a mission. Picking up the same item again shows it again only after 5 "
        "minutes of play since its last message. A large item bought from a supplier shows it when the supplier hands "
        "you its briefcase, not again when you take it out. A new message replaces the one on screen. Items you can't "
        "keep show nothing.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.pickupNotice)},

    // --- Weapons & gear: Briefcases -------------------------------------------------------------------------------
    // Not locked by Holsterable items only: the briefcase you pack yourself still gets its case.
    SettingInfo {"random_loadout_briefcase_chance", G::Briefcases, "Random briefcase chance",
        "The percent chance that your briefcase comes as something else each mission: another briefcase model, a "
        "flower bouquet or a leather bag, picked with the same odds from the ones not checked under Never pick. "
        "Used for the briefcase you pack yourself and for the one the loadout brings. A bouquet or bag only holds an "
        "item that fits one (never a melee item); for any other item, another briefcase not checked under Never pick "
        "is picked, or the normal one when every briefcase is checked. A restart keeps the same pick.",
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
        "Each campaign gives you a random number of gear slots, between Fewest and Most gear slots, instead of the "
        "number you've earned. If you're over the number, the safehouse makes you drop gear before you leave. Off: "
        "the game's own number.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"random_gear_slots_min", G::GearSlots, "Fewest gear slots",
        "The fewest gear slots a campaign can give you. Changing it can change the number for the campaign you're "
        "playing. Set both to the same number to get it every time.",
        T::Int, "12", kGearSlotsMin, kGearSlotsMax, 1, false, {}, "random_gear_slots", {}, {}, nullptr},
    SettingInfo {"random_gear_slots_max", G::GearSlots, "Most gear slots",
        "The most gear slots a campaign can give you. Below Fewest gear slots, it counts as Fewest gear slots. "
        "Changing it can change the number for the campaign you're playing.",
        T::Int, "18", kGearSlotsMin, kGearSlotsMax, 1, false, {}, "random_gear_slots", {}, {}, nullptr},

    // --- Weapons & gear: Free items -------------------------------------------------------------------------------
    SettingInfo {"grant_coin", G::FreeItems, "Free coin (bird's nest)",
        "If 47 starts a Freelancer mission without a coin, he gets a Classic Coin for that mission only, instead "
        "of you taking the coin from the safehouse's bird's nest. It takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.grantCoin)},
    SettingInfo {"grant_fish", G::FreeItems, "Free fish (fishing)",
        "If 47 starts a Freelancer mission without a fish, he gets a Fish for that mission only, instead of you "
        "catching one at the safehouse's fishing spot. It takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.grantFish)},
    SettingInfo {"grant_lethal_poison", G::FreeItems, "Free lethal poison (shack distilled mushroom)",
        "If 47 starts a Freelancer mission without a lethal poison (vial or pills), he gets a Lethal Poison Vial "
        "for that mission only, instead of you distilling one from the safehouse's mushrooms. It takes no gear "
        "slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.grantLethalPoison)},
    SettingInfo {"grant_makeshift_explosive", G::FreeItems, "Free makeshift explosive (garage explosive bench)",
        "If 47 starts a Freelancer mission without a makeshift explosive, he gets one for that mission only, "
        "instead of you taking one from the explosive bench in the safehouse garage. It takes no gear slot.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.grantMakeshiftExplosive)},
    // A checkbox: checked writes "nails", unchecked "off". The nail count hangs under it.
    SettingInfo {"lockpick_grant", G::FreeItems, "Rusty nails when you bring no lockpick",
        "If 47 starts a mission with no lockpick of his own (packed, or added by Lockpick first), he gets a few "
        "Rusty Old Nails for that mission only, one lock each. Off: he gets none.",
        T::Choice, "nails", 0, 0, 0, false, "off|nails", {}, {}, {}, FR_GET(c.lockpickGrant), {}, {}, {},
        // Essentials has no Lockpick first.
        "If 47 starts a mission with no lockpick of his own, he gets a few Rusty Old Nails for that mission only, "
        "one lock each. Off: he gets none.",
        {}, {}, {}, true},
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
        "When one of the supplier's gun slots comes up empty even though it has a gun you don't own, the slot "
        "offers one.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"supplier_small_zone", G::Supplier, "Small supplier busy zones",
        "A supplier won't deal while someone stands in the area around him. This shrinks every supplier's area to "
        "the size of the smallest one in the game, so passers-by bother him less. Off: each supplier keeps his own "
        "area.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.supplierSmallZone)},

    // --- Weapons & gear: Supply crates ----------------------------------------------------------------------------
    // Gun crates.
    SettingInfo {"crate_guns", G::Crates, "Guns in supply crates",
        "Supply crates can offer a gun you don't own, alone in its crate. With New items in supply crates on, any "
        "gun can turn up, and once you own them all, a gun crate offers three other items instead. With it off, "
        "only the 13 guns the crates hold on their own can, and once you own them all, crates stay as usual.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"crate_gun_chance", G::Crates, "Gun crate chance",
        "The percent chance that an opened crate offers a gun you don't own, alone.",
        T::Int, "5", 0, 100, 5, false, {}, "crate_guns", {}, "%", nullptr},
    SettingInfo {"crate_guns_share", G::Crates, "Gun odds in a gun crate",
        "Only with New items in supply crates off: in a gun crate, how likely the offer is a gun rather than "
        "merces, in percent. 100: always a gun.",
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
        "The mod fills each supply crate you open. Most crates offer three random items from what the crates and "
        "the supplier hold and items found around the map. Some offer a gun you don't own instead, some Freelancer "
        "tools you don't own, and some only merces, each at its own chance below. A large item, such as a staff, "
        "comes alone in its crate. Crates never offer an item you already own. Off: crates offer their usual "
        "items.",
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
        "With New items in supply crates on: crates may also offer the items lying around the mission's map, such "
        "as keys, keycards, tools and odd objects, so each map brings its own. Guns, money, briefcases and story "
        "items (ID cards, invitations, notes) never come this way, nor anything you already own, and a large item "
        "comes alone. Off: crates keep to what the "
        "crates and the supplier hold.",
        T::Bool, "true", 0, 0, 0, false, {}, "crate_items", {}, {}, nullptr},
    SettingInfo {"crate_items_unloaded", G::Crates, "Items from beyond the map",
        "With New items in supply crates on: gun and tool crates may also offer guns and Freelancer tools the "
        "mission's map has not loaded, so every gun you don't own and every Freelancer tool can turn up. Other "
        "crates always keep to items found in the mission. Off: gun and tool crates keep to them too.",
        T::Bool, "true", 0, 0, 0, false, {}, "crate_items", {}, {}, nullptr},
    SettingInfo {"crate_even_boxes", G::Crates, "Same-size selection boxes",
        "With New items in supply crates on: the box that marks the crate item you are looking at is the same "
        "size for every item and sits on the item, instead of keeping the size of whatever the crate held there "
        "before. Off: each box keeps the size the game gives it.",
        T::Bool, "true", 0, 0, 0, false, {}, "crate_items", {}, {}, nullptr},

    // --- Weapons & gear: Weapon rarity ----------------------------------------------------------------------------
    SettingInfo {"weapon_rarity", G::Rarity, "Shuffle weapon rarities",
        "Each campaign shuffles the firearms' rarities. Each rarity keeps its number of guns, except that one more "
        "gun can become epic so that at least one unsilenced pistol is epic. The safehouse gear wall shows the new "
        "rarities.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"weapon_rarity_keep_min", G::Rarity, "Smallest share unchanged",
        "The smallest percent of firearms that keep their rarity. Each campaign draws a percent between this and "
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
    SettingInfo {"sick_spot_kills", G::WeaponsMisc, "Sick NPCs prefer going where you can kill them",
        "An NPC made sick by emetic poison prefers to throw up where 47 can kill them: a toilet or other water to "
        "drown them in, or a ledge or railing to push them off. Off: they pick a place as in the normal game.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.sickSpotKills)},
    SettingInfo {"sick_spot_kill_boost", G::WeaponsMisc, "How strongly they prefer those places",
        "How much more those places attract a sick NPC than a bin, a bush or a corner. Higher: they walk farther "
        "to reach one. 0: no preference.",
        T::Int, "1000", 0, 1500, 50, false, {}, "sick_spot_kills", {}, {}, FR_GET(c.sickSpotKillBoost)},
    SettingInfo {"legal_sniper_rifles", G::WeaponsMisc, "Sniper rifles legal where guns are",
        "In a disguise that lets 47 carry a gun openly, such as most guards', a sniper rifle in his hands is legal "
        "too, not only in the few disguises that already allow one.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.legalSniperRifles)},

    // --- Maps: Map variants ---------------------------------------------------------------------------------------
    SettingInfo {"variants", G::Variants, "Map variants",
        "Ambrose Island, Bangkok, Berlin, Chongqing, Colorado, Dartmoor, Dubai, Haven, Hokkaido, Isle of Sgail, "
        "Marrakesh, Mendoza, Miami, Mumbai, Paris, Santa Fortuna, Sapienza and Whittleton Creek missions may take on "
        "the look of one of the game's bonus missions, special assignments, escalations or elusive target missions. "
        "The chances below, map by map, set how often each one comes up; the other missions use the normal map "
        "(each map's heading shows its share). Raising one chance lowers the others for that map, so they never "
        "add up to more than 100%. The campaign picks in advance, so restarting a mission keeps the same look.",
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
        "Percent of Bangkok missions set up as in the elusive target mission The Ex-Dictator. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_food_critic", G::Variants, "Bangkok: The Food Critic",
        "Percent of Bangkok missions set up as in the elusive target mission The Food Critic. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_infiltrator", G::Variants, "Bangkok: The Infiltrator",
        "Percent of Bangkok missions set up as in the elusive target mission The Infiltrator, with its guests and "
        "its story. It changes who is on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_source", G::Variants, "Bangkok: The Source",
        "Percent of Bangkok missions that load all of The Source: night, the Zika outbreak and its NPCs.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_veteran", G::Variants, "Bangkok: The Veteran",
        "Percent of Bangkok missions set up as in The Veteran, one of the bonus missions of The Sarajevo Six. "
        "It changes who is on the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_warlord", G::Variants, "Bangkok: The Warlord",
        "Percent of Bangkok missions set up as in the elusive target mission The Warlord. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_lust", G::Variants, "Berlin: Lust",
        "Percent of Berlin missions set up as in Lust, the Seven Deadly Sins escalation. It changes who is on the "
        "map and where NPCs can walk, so a target may be missing.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_drop", G::Variants, "Berlin: The Drop",
        "Percent of Berlin missions during the rave of The Drop: club lights, a DJ, ravers, a bouncer and more "
        "guards. It changes who is on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_liability", G::Variants, "Berlin: The Liability",
        "Percent of Berlin missions set up as in the elusive target mission The Liability. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_gluttony", G::Variants, "Chongqing: Gluttony",
        "Percent of Chongqing missions set up as in Gluttony, the Seven Deadly Sins escalation. It changes who is "
        "on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_rage", G::Variants, "Chongqing: The Rage",
        "Percent of Chongqing missions with the streets of The Rage: Sully Bowden, his guards, and fences and "
        "barriers around the block. It changes who is on the map, so a target may be missing.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_splitter", G::Variants, "Chongqing: The Splitter",
        "Percent of Chongqing missions set up as in the elusive target mission The Splitter, with its training "
        "camp, its people and its story. It changes who is on the map and where NPCs can walk, so a target may be "
        "missing. Several of the usual targets may be gone.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_bookkeeper", G::Variants, "Colorado: The Bookkeeper",
        "Percent of Colorado missions set up as in the elusive target mission The Bookkeeper. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_chameleon", G::Variants, "Colorado: The Chameleon",
        "Percent of Colorado missions set up as in the elusive target mission The Chameleon. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_mercenary", G::Variants, "Colorado: The Mercenary",
        "Percent of Colorado missions set up as in The Mercenary, one of the bonus missions of The Sarajevo "
        "Six. It changes who is on the map, so a target may be missing.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_garden_show", G::Variants, "Dartmoor: Garden Show",
        "Percent of Dartmoor missions during the Dartmoor Garden Show: themed gardens, a crowd of visitors and "
        "four garden contestants, under the show's own sky. It changes who is on the map and where NPCs can "
        "walk, so a target may be missing. A garden may also cover a safe, a stash or the supplier. Not in "
        "showdowns: the show closes the mansion where the suspects stand.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_sloth", G::Variants, "Dartmoor: Sloth",
        "Percent of Dartmoor missions set up as in Sloth, the Seven Deadly Sins escalation. It changes who is on "
        "the map and where NPCs can walk, so a target may be missing. Not in showdowns: it removes the "
        "showdown's start and most of its people.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_collector", G::Variants, "Dartmoor: The Collector",
        "Percent of Dartmoor missions set up as in the elusive target mission The Collector. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_harbinger", G::Variants, "Dartmoor: The Harbinger",
        "Percent of Dartmoor missions set up as in the elusive target mission The Harbinger: the lab and party "
        "dressing, its guests, guards and story. It changes who is on the map and where NPCs can walk, so a "
        "target may be missing. Lab doors, door sensors and an airlock may block a route, an exit or the "
        "supplier.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_procurers", G::Variants, "Dartmoor: The Procurers",
        "Percent of Dartmoor missions set up as in the elusive target mission The Procurers. It changes who is on "
        "the map and where NPCs can walk, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_ascensionist", G::Variants, "Dubai: The Ascensionist",
        "Percent of Dubai missions set up as in the elusive target mission The Ascensionist, with its crowd and "
        "its story. It changes who is on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_herbalist_party", G::Variants, "Haven: The Herbalist",
        "Percent of Haven missions set up as in the elusive target mission The Herbalist: the party dressing "
        "and lights, its guests, staff and story. It changes who is on the map and where NPCs can walk, so a "
        "target may be missing.",
        T::Int, "45", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_patient_zero", G::Variants, "Hokkaido: Patient Zero",
        "Percent of Hokkaido missions played in Patient Zero's outbreak: the quarantined hospital with its biosuit "
        "staff, doctors and quarantine guards, and the outbreak's lighting. Nobody gets infected. Some hospital "
        "doors become keycard doors, which may block a route. Not in showdowns.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_snow_festival", G::Variants, "Hokkaido: Snow Festival",
        "Percent of Hokkaido missions during the snow festival: garden lamps, light strings, snow sculptures and "
        "food stalls. It adds a guard and a patient and removes a few people, so a target may be missing.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_controller", G::Variants, "Hokkaido: The Controller",
        "Percent of Hokkaido missions set up as in The Controller, one of the bonus missions of The Sarajevo "
        "Six. It changes who is on the map, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_fugitive", G::Variants, "Hokkaido: The Fugitive",
        "Percent of Hokkaido missions set up as in the elusive target mission The Fugitive. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_reflection", G::Variants, "Hokkaido: The Reflection",
        "Percent of Hokkaido missions set up as in the elusive target mission The Reflection: the diner and "
        "stage, its guests and its story. It changes who is on the map and where NPCs can walk, so a target may "
        "be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_surgeons", G::Variants, "Hokkaido: The Surgeons",
        "Percent of Hokkaido missions set up as in the elusive target mission The Surgeons. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_appraiser", G::Variants, "Isle of Sgail: The Appraiser",
        "Percent of Isle of Sgail missions set up as in the elusive target mission The Appraiser. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_stowaway", G::Variants, "Isle of Sgail: The Stowaway",
        "Percent of Isle of Sgail missions set up as in the elusive target mission The Stowaway. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_wizard", G::Variants, "Isle of Sgail: The Wizard",
        "Percent of Isle of Sgail missions set up as in the elusive target mission The Wizard, with its crowd and "
        "its story. It changes who is on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_angel_of_death", G::Variants, "Marrakesh: The Angel of Death",
        "Percent of Marrakesh missions set up as in the elusive target mission The Angel of Death. It changes "
        "who is on the map, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_entertainer", G::Variants, "Marrakesh: The Entertainer",
        "Percent of Marrakesh missions played on the night level, as in the elusive target mission The "
        "Entertainer: the night bazaar and shisha café with their people, plus the target and his bodyguards. The "
        "consulate and the school are closed. Not in showdowns.",
        T::Int, "35", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_extractor", G::Variants, "Marrakesh: The Extractor",
        "Percent of Marrakesh missions set up as in The Extractor, one of the bonus missions of The Sarajevo "
        "Six. It changes who is on the map, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_fixer", G::Variants, "Marrakesh: The Fixer",
        "Percent of Marrakesh missions set up as in the elusive target mission The Fixer. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_gunrunner", G::Variants, "Marrakesh: The Gunrunner",
        "Percent of Marrakesh missions set up as in the elusive target mission The Gunrunner. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_envy", G::Variants, "Mendoza: Envy",
        "Percent of Mendoza missions set up as in Envy, the Seven Deadly Sins escalation. It changes who is on "
        "the map and where NPCs can walk, so a target may be missing.",
        T::Int, "20", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_heartbreaker", G::Variants, "Mendoza: The Heartbreaker",
        "Percent of Mendoza missions set up as in the elusive target mission The Heartbreaker. It changes who is on "
        "the map and where NPCs can walk, so a target may be missing.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_iconoclast", G::Variants, "Mendoza: The Iconoclast",
        "Percent of Mendoza missions set up as in the elusive target mission The Iconoclast. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_a_silver_tongue", G::Variants, "Miami: A Silver Tongue",
        "Percent of Miami missions set up as in the special assignment A Silver Tongue. It changes who is on the "
        "map and where NPCs can walk, so a target may be missing.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_undying", G::Variants, "Miami: The Undying",
        "Percent of Miami missions set up as in the elusive target mission The Undying, with its crowd and its "
        "story. It changes who is on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "25", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_undying_returns", G::Variants, "Miami: The Undying Returns",
        "Percent of Miami missions set up as in the elusive target mission The Undying Returns, with its crowd and "
        "its story. It changes who is on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_illusions_of_grandeur", G::Variants, "Mumbai: Illusions of Grandeur",
        "Percent of Mumbai missions set up as in the special assignment Illusions of Grandeur. It changes who is "
        "on the map and where NPCs can walk, so a target may be missing. One area is closed off.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_holiday_hoarders", G::Variants, "Paris: Holiday Hoarders",
        "Percent of Paris missions at Christmas, as in Holiday Hoarders. This can change who is on the map, so a "
        "target may be missing.",
        T::Int, "15", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_banker", G::Variants, "Paris: The Banker",
        "Percent of Paris missions set up as in the elusive target mission The Banker, with its guests and its "
        "story. It changes who is on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_black_hat", G::Variants, "Paris: The Black Hat",
        "Percent of Paris missions set up as in the elusive target mission The Black Hat. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_blackmailer", G::Variants, "Paris: The Blackmailer",
        "Percent of Paris missions set up as in the elusive target mission The Blackmailer. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_broker", G::Variants, "Paris: The Broker",
        "Percent of Paris missions set up as in the elusive target mission The Broker. It changes who is on the "
        "map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_chef", G::Variants, "Paris: The Chef",
        "Percent of Paris missions set up as in the elusive target mission The Chef. It changes who is on the "
        "map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_director", G::Variants, "Paris: The Director",
        "Percent of Paris missions set up as in The Director, one of the bonus missions of The Sarajevo Six. It "
        "changes who is on the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_forger", G::Variants, "Paris: The Forger",
        "Percent of Paris missions set up as in the elusive target mission The Forger. It changes who is on the "
        "map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_identity_thief", G::Variants, "Paris: The Identity Thief",
        "Percent of Paris missions set up as in the elusive target mission The Identity Thief. It changes who "
        "is on the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_paparazzo", G::Variants, "Paris: The Paparazzo",
        "Percent of Paris missions set up as in the elusive target mission The Paparazzo. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_pharmacist", G::Variants, "Paris: The Pharmacist",
        "Percent of Paris missions set up as in the elusive target mission The Pharmacist. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_sensation", G::Variants, "Paris: The Sensation",
        "Percent of Paris missions set up as in the elusive target mission The Sensation. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_embrace_of_the_serpent", G::Variants, "Santa Fortuna: Embrace of the Serpent",
        "Percent of Santa Fortuna missions set up as in the special assignment Embrace of the Serpent. It changes "
        "who is on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_revolutionary", G::Variants, "Santa Fortuna: The Revolutionary",
        "Percent of Santa Fortuna missions set up as in the elusive target mission The Revolutionary. It changes "
        "who is on the map, so a target may be missing.",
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
        "Percent of Sapienza missions set up as in the elusive target mission The Congressman. It changes who "
        "is on the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_deceivers", G::Variants, "Sapienza: The Deceivers",
        "Percent of Sapienza missions set up as in the elusive target mission The Deceivers, which brings The "
        "Congressman and The Guru together. It changes who is on the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_enforcer", G::Variants, "Sapienza: The Enforcer",
        "Percent of Sapienza missions set up as in The Enforcer, one of the bonus missions of The Sarajevo Six. "
        "It changes who is on the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_guru", G::Variants, "Sapienza: The Guru",
        "Percent of Sapienza missions set up as in the elusive target mission The Guru. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_lighting_copperhead", G::Variants, "Sapienza: The Icon",
        "Percent of Sapienza missions played on The Icon's level: Dino Bosco's night-time film shoot on the movie "
        "set. Only the set is open, so most places move onto it. Not in showdowns.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_prince", G::Variants, "Sapienza: The Prince",
        "Percent of Sapienza missions set up as in the elusive target mission The Prince. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "10", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_twin", G::Variants, "Sapienza: The Twin",
        "Percent of Sapienza missions set up as in the elusive target mission The Twin. It changes who is on "
        "the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_the_wildcard", G::Variants, "Sapienza: The Wildcard",
        "Percent of Sapienza missions set up as in the elusive target mission The Wildcard. It changes who is "
        "on the map, so a target may be missing.",
        T::Int, "5", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_a_bitter_pill", G::Variants, "Whittleton Creek: A Bitter Pill",
        "Percent of Whittleton Creek missions set up as in the special assignment A Bitter Pill. It changes who "
        "is on the map and where NPCs can walk, so a target may be missing.",
        T::Int, "30", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},
    SettingInfo {"variant_chance_serial_killer", G::Variants, "Whittleton Creek: The Serial Killer",
        "Percent of Whittleton Creek missions set up as in the elusive target mission The Serial Killer, in the "
        "normal daylight. It changes who is on the map, so a target may be missing.",
        T::Int, "40", 0, 100, 5, false, {}, "variants", {}, "%", nullptr},

    // --- Maps: Starting locations --------------------------------------------------------------------------------
    SettingInfo {"even_starting_locations", G::Starts, "Even starting locations",
        "The mod picks where 47 starts, and every one of Freelancer's starting locations on the map has about the "
        "same chance. With Start blended in on, the hide in plain sight spots (a bench, a railing, a bar table) count "
        "as extra starting locations with about the same chance too: on a map with 4 starting locations and 4 such "
        "spots, half the missions start 47 blended in at one of the spots, and maps with many spots, such as "
        "Mumbai, start blended in most of the time. Blend start chance is then ignored. The campaign decides in "
        "advance, so restarting a mission keeps the same start. Of the map variants that replace the map, only "
        "Patient Zero takes part, with its own starting locations and no spots. Even with this off, "
        "a mission that asks for a starting location Patient Zero closes gets one of its open ones, evenly. With "
        "another map variant, only the starting locations and spots it leaves usable count "
        "(no spots with the Reflection). Showdowns use only Freelancer's starting locations, never the spots.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"blend_starts", G::Starts, "Start blended in",
        "Some missions start 47 blended in at a hide in plain sight spot, in his suit, instead of at a normal "
        "starting location. Blend start chance, or Even starting locations, sets how often. The campaign "
        "decides in advance, so restarting a mission keeps the same start. With a map variant, "
        "only the spots it leaves clear; none with the Reflection or a variant that replaces the map. Not in "
        "showdowns.",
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
        "In missions other than showdowns, some possible targets (the NPCs who can become targets) are swapped "
        "for other NPCs who are always on the map: people who walk around, and guards. Possible targets who are "
        "out of reach or must never be targets are always swapped, or taken out when no one is left. On maps "
        "whose walkers are known, possible targets who stand still are swapped too while walkers and guards last. "
        "On those maps, about 1 swap in 10 brings in a guard who stands still instead of a walker. A new target may "
        "be hard or impossible to reach.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"target_pool_swap_min", G::Targets, "Fewest swapped",
        "Each mission swaps one random share of its possible targets, between this percent and Most swapped; "
        "guards and civilians alike can take any swapped place. Possible targets who are out of reach, must never "
        "be targets or stand still are swapped first, even beyond this share. Set both to the same percent to "
        "swap that share every time.",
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
        "Each Freelancer mission randomizes the AI's difficulty values (hearing, attention, search times, damage, "
        "and more) around the game's own, leaning toward harder. The Status tab lists this mission's values. Off: "
        "the AI keeps the game's values.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"dials_sigma", G::Dials, "Spread",
        "How far the random values can stray from the game's values. Higher: bigger swings. 0: no change.",
        T::Number, "0.7", 0, 1.5, 0.05, false, {}, "dials", {}, {}, nullptr},
    SettingInfo {"dials_lean", G::Dials, "Lean toward harder",
        "How much the random values lean toward harder. 0: easier and harder are equally likely. Below 0: they lean "
        "toward easier.",
        T::Number, "0.5", -2, 2, 0.1, false, {}, "dials", {}, {}, nullptr},
    SettingInfo {"dials_min", G::Dials, "Lowest multiplier",
        "No value goes below the game's value times this. Keep it at or below the highest multiplier.",
        T::Number, "0.4", 0.05, 1, 0.05, false, {}, "dials", {}, "x", nullptr},
    SettingInfo {"dials_max", G::Dials, "Highest multiplier",
        "No value goes above the game's value times this.",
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
        "Guards hear 47's footsteps for the movements checked below, at a random range each mission, but only "
        "where 47 isn't allowed to be: trespassing or in a hostile area. Off: guards hear only what the normal "
        "game lets them hear.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},

    // --- Footsteps: a heard footstep is investigated (Investigations.h); listed before the movements ---
    SettingInfo {"footsteps_investigate", G::Footsteps, "Guards investigate footsteps",
        "When a guard hears 47's footsteps, the mod can make a noise where 47 stands, the kind the game uses for "
        "noisy objects, so the guard comes over to check. Only where 47 isn't allowed to be: trespassing or in a "
        "hostile area. At most once every 8 seconds, and once every 20 seconds "
        "per guard. What it does is written to the log file, for troubleshooting; the detail lines stop after "
        "2,000 per scene.",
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
        "Ranges never drop below the ranges above times this.", T::Number, "0.7", 0.1, 1, 0.05, false, {}, "footsteps", {},
        "x", nullptr},
    SettingInfo {"footsteps_max", G::Footsteps, "Footstep highest multiplier",
        "Ranges never rise above the ranges above times this.", T::Number, "1.4", 1, 3, 0.1, false, {}, "footsteps", {},
        "x", nullptr},

    // --- Guards & AI: Backup guards (Investigations.h) --------------------------------------------------------------
    SettingInfo {"backup_guard", G::Backup, "Backup checks on a guard who never reported back",
        "When a guard radios in a noise (a thrown item, a coin, a radio) and goes to check, and 47 takes him down "
        "before he is done, another guard comes to check the spot a little later, with the Backup chance below. "
        "If no guard comes within a few seconds, the sounds move to where the first guard radioed from. "
        "No backup when the first guard finished checking. What it does is written to the log file, for "
        "troubleshooting; the detail lines stop after 2,000 per scene.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"backup_guard_chance", G::Backup, "Backup chance",
        "How often a guard taken down after radioing in a noise brings a backup. Each backup rolls this once, "
        "when 47 takes the guard down.",
        T::Int, "85", 0, 100, 5, false, {}, "backup_guard", {}, "%", nullptr},
    SettingInfo {"backup_guard_delay_min", G::Backup, "Backup arrives after at least",
        "The shortest time after the first guard's radio call before the backup sets off. If 47 takes the guard "
        "down later than that, the backup sets off right away.",
        T::Int, "20", 0, 120, 5, false, {}, "backup_guard", {}, "s", nullptr},
    SettingInfo {"backup_guard_delay_max", G::Backup, "Backup arrives after at most",
        "The longest time after the first guard's radio call before the backup sets off. Each backup picks a time "
        "between the two.",
        T::Int, "45", 0, 120, 5, false, {}, "backup_guard", {}, "s", nullptr},
    SettingInfo {"backup_guard_notice", G::Backup, "Show backup notices",
        "Short messages above the minimap: \"Backup has been called\" when the backup sets off, then \"Backup is on the "
        "way\" when a guard answers and comes to check (\"Someone is coming to investigate\" when a civilian gets there "
        "first). No second message when nobody comes.",
        T::Bool, "true", 0, 0, 0, false, {}, "backup_guard", {}, {}, nullptr},

    // --- Objectives & money: Common objectives --------------------------------------------------------------------
    SettingInfo {"client_reqs", G::ClientReqs, "Shuffle common objectives",
        "When you choose a campaign, its missions get random common objectives in place of the game's. As in the "
        "game, the showdown gets the objectives of the campaign's mission on the same map. The Status tab shows "
        "each campaign's objectives before you choose.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"client_reqs_mode", G::ClientReqs, "Pick from",
        "A list per campaign: each campaign draws its own list of common objectives, and its missions pick from "
        "it. Every allowed objective: each mission picks from all the common objectives you allow.",
        T::Choice, "campaign", 0, 0, 0, false, "campaign|mission", "client_reqs", {}, {}, nullptr},
    SettingInfo {"client_reqs_pool_size", G::ClientReqs, "List size",
        "With A list per campaign: how many common objectives each campaign's list holds.",
        T::Int, "10", 3, 30, 1, false, {}, "client_reqs", {}, {}, nullptr},
    SettingInfo {"client_reqs_exclude", G::ClientReqs, "Never pick",
        "Check the common objectives the shuffle must never pick. At least three must stay unchecked; Kill Only "
        "Targets and Do Not Pacify count as one, since a campaign never gets both.",
        T::List, "3,4,18,72", 0, 0, 0, false, {}, "client_reqs", {}, {}, nullptr},

    // --- Objectives & money: Prestige objectives ------------------------------------------------------------------
    SettingInfo {"prestige_shuffle", G::Prestige, "Shuffle prestige cards",
        "The safehouse laptop offers three random prestige objective cards. The draw belongs to the campaign, so "
        "a campaign always offers the same cards. If the shuffle can't run, you get the game's own cards. "
        "Showdowns have their own switch (see Shuffle showdown prestige cards below).",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"prestige_exclude", G::Prestige, "Never pick",
        "Check the prestige objectives the laptop must never offer. Leave enough unchecked for three cards: the "
        "first card is always a Silent Assassin or Timed objective, and the laptop shows at most one Silent "
        "Assassin, one Timed and one Collateral Kill card. If the game turns down an objective you left unchecked, "
        "a card may show one you checked. Before a showdown, the laptop offers showdown objectives instead when "
        "Shuffle showdown prestige cards (below) is on.",
        T::List, "115,117,118,119,120", 0, 0, 0, false, {}, "prestige_shuffle", {}, {}, nullptr},

    // Showdowns: their own switch and list, after the regular ones.
    SettingInfo {"showdown_prestige_shuffle", G::Prestige, "Shuffle showdown prestige cards",
        "Before a showdown, the safehouse laptop offers three random showdown objectives, such as Eliminate Leader "
        "- During Tell or Neutralize an Assassin, drawn from the campaign like the other prestige cards. The first "
        "card is Timed - Pacify Suspects - Silent or one of the Silent Assassin and Timed objectives the first card "
        "offers before other missions (those not checked in the regular Never pick list above). A mission quit "
        "to the menu without counting as a campaign step (with No Penalty) gets cards for its own kind when you "
        "play it again. If "
        "the mod can't tell that the next mission is a showdown, it offers the usual cards; if the game turns down a "
        "showdown card the first time the cards are drawn in a visit, you get the game's own cards for that visit. "
        "Off: the laptop works as without this switch.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"showdown_prestige_exclude", G::Prestige, "Never pick",
        "Check the showdown objectives the laptop must never offer before a showdown. Two must stay unchecked for "
        "the second and third cards. Timed - Pacify Suspects - Silent can be checked while the regular Never pick "
        "list above leaves a Silent Assassin or Timed objective for the first card. If the game turns "
        "down one you left unchecked, a card may show one you checked.",
        T::List, "126", 0, 0, 0, false, {}, "showdown_prestige_shuffle", {}, {}, nullptr},

    // Kept after the shuffle switches on purpose (an exception to the A-Z checkbox order).
    SettingInfo {"arrange_meeting_fix", G::Prestige, "Fix Arrange Meeting",
        "Sometimes the game confirms a meeting you set up with a burner phone but never starts it, and Arrange "
        "Meeting fails. With this on, the mod starts the meeting a second later, so the objective completes. It "
        "only acts while Arrange Meeting is the mission's prestige objective, and not while the leader is "
        "escaping.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.arrangeMeetingFix)},

    // --- Objectives & money: Showdowns ---------------------------------------------------------------------------
    SettingInfo {"suspect_look_marks", G::Showdowns, "Mark suspects' looks in the camera",
        "In showdowns, while you look through the camera, marks each clue with a check if the suspect in the "
        "camera's center circle has that look, or an X if not. No marks when two suspects are in the circle or the "
        "view is blocked.",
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
        "No payout goes below the objective's base amount times this. Keep it at or below the highest multiplier.",
        T::Number, "0.5", 0.05, 1, 0.05, false, {}, "payouts", {}, "x", nullptr},
    SettingInfo {"payout_max", G::Money, "Highest multiplier",
        "No payout goes above the objective's base amount times this. A jackpot adds its bonus on top, so it can "
        "pay more.",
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
        "Each safe, supply crate merces offer, money mule and New York's bank vault holds its own random amount "
        "of merces, between the least and the most set below for its kind (by default: safes 1,500-10,000, "
        "crates 250-5,000, mules 250-3,500, the vault 4,000-25,000). Most amounts land in the lower part of the "
        "range.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, nullptr},
    SettingInfo {"loot_amount_vault_min", G::Loot, "Bank vault: least",
        "The least merces New York's bank vault holds. If it is above the most, the two are swapped.",
        T::Int, "4000", 500, 100000, 500, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_vault_max", G::Loot, "Bank vault: most",
        "The most merces New York's bank vault holds. If it equals the least, the vault always holds that "
        "amount.",
        T::Int, "25000", 500, 100000, 500, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_safe_min", G::Loot, "Safe: least",
        "The least merces a safe holds. If it is above the most, the two are swapped.",
        T::Int, "1500", 250, 50000, 250, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_safe_max", G::Loot, "Safe: most",
        "The most merces a safe holds.",
        T::Int, "10000", 250, 50000, 250, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_crate_min", G::Loot, "Supply crate: least",
        "The least merces a supply crate offers. If it is above the most, the two are swapped.",
        T::Int, "250", 50, 10000, 50, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_crate_max", G::Loot, "Supply crate: most",
        "The most merces a supply crate offers.",
        T::Int, "5000", 50, 10000, 50, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_mule_min", G::Loot, "Money mule: least",
        "The least merces a money mule carries. If it is above the most, the two are swapped.",
        T::Int, "250", 50, 10000, 50, true, {}, "loot_amounts", {}, {}, nullptr},
    SettingInfo {"loot_amount_mule_max", G::Loot, "Money mule: most",
        "The most merces a money mule carries.",
        T::Int, "3500", 50, 10000, 50, true, {}, "loot_amounts", {}, {}, nullptr},

    // --- Safehouse ------------------------------------------------------------------------------------------------
    SettingInfo {"safehouse_coin", G::Safehouse, "Bird's nest coin always spawns",
        "The bird's nest coin in the safehouse always appears, in one of its two nests.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.safehouseCoin)},
    SettingInfo {"supply_crate_coin", G::Safehouse, "Fix supply crate's Outstanding Service coin: tool, not reward",
        "The game treats the Outstanding Service coin as a reward crate item, unlike the other items in the "
        "safehouse's supply crate. So the crate can open empty when the coin is the only one of its items you don't "
        "own. On: the coin is drawn by the same rules as the crate's other items, which makes it likelier with most "
        "syndicates and less likely with one. Off: the game's own rules.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.supplyCrateCoin)},
    SettingInfo {"fishing_script", G::Safehouse, "Scripted fishing catches",
        "In the safehouse, your first catch is a fish, the second the fishing line, the third the pirate saber; "
        "later catches are random. The order starts over on every safehouse visit.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.fishingScript)},
    // Essentials only: the Randomizer has Random gear slots.
    SettingInfo {"gear_slots", G::Safehouse, "Gear slots",
        "How many gear slots the safehouse gives you. At 15, the mod changes nothing: you keep the number you've "
        "earned, even if it isn't 15. If you're over the number, the safehouse makes you drop gear before you leave.",
        T::Int, "15", kGearSlotsMin, kGearSlotsMax, 1, false, {}, {}, {}, {}, FR_GET(c.gearSlots)},

    // --- Advanced: Logs -------------------------------------------------------------------------------------------
    // One switch per topic (LogTopics.h), each a "Log: " row, A-Z by label as every checkbox list in the menu is
    // (test_settings_table checks it). The probes, which are no topic, are under Testing tools below.
    SettingInfo {"log_ai_difficulty", G::Logs, "Log: AI difficulty rolls",
        "Writes the AI difficulty values, guard senses and footstep ranges the mod rolls for each mission, and "
        "where poisoned NPCs go to throw up, to the log file, for troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logAiDifficulty), {}, {},
        "Log: emetic poison spots",
        "Writes to the log file where NPCs made sick by emetic poison go to throw up, for troubleshooting.",
        "Log: footsteps",
        "Writes how far away guards hear each of 47's movements, and any the mod couldn't set, to the log file, for "
        "troubleshooting."},
    SettingInfo {"log_common_objectives", G::Logs, "Log: common objective picks",
        "Writes each campaign's common objectives, the game's and the mod's, to the log file, for troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logCommonObjectives)},
    SettingInfo {"log_door_locks", G::Logs, "Log: door lock swaps",
        "Writes which doors the mod locks and unlocks, and why it left the doors alone when it did, to the log "
        "file, for troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logDoorLocks)},
    SettingInfo {"log_missions", G::Logs, "Log: level loads and campaign seeds",
        "Writes each level load (with the bricks the game loads for it), the campaign seed and which of the mod's "
        "features run in it to the log file, for troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logMissions), {}, {},
        "Log: level loads",
        "Writes each level load and which of the mod's features run in it to the log file, for "
        "troubleshooting."},
    SettingInfo {"log_loadout", G::Logs, "Log: loadout and free items",
        "Writes the random loadout's plan, the items 47 gets and the gear wall items the mission lends him to the "
        "log file, for troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logLoadout), {}, {},
        "Log: pickup notices, NPC item labels, suspect marks and free items",
        "Writes each pickup notice, the NPC item labels, the showdown camera's suspect marks and the free items "
        "and lockpick 47 gets to the log file, for troubleshooting."},
    SettingInfo {"log_map_variants", G::Logs, "Log: map variant picks and loading",
        "Writes which map variant each mission gets, how it loads and what it changes (Diana's briefing, mission "
        "stories, closed areas) to the log file, for troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logMapVariants)},
    SettingInfo {"log_money", G::Logs, "Log: payouts and loot amounts",
        "Writes the payout the mod sets for each objective and the merces it puts in each safe, crate, money mule "
        "and vault, and whether each bystander's death costs merces, to the log file, for troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logMoney), {}, {},
        "Log: death penalty",
        "Writes each death penalty the mod skips, and why, to the log file, for troubleshooting."},
    SettingInfo {"log_prestige_cards", G::Logs, "Log: prestige card picks",
        "Writes the prestige cards the laptop offers and how they were drawn to the log file, for troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logPrestigeCards), {}, {},
        "Log: Arrange Meeting fix",
        "Writes what the Arrange Meeting fix sees and does to the log file, for troubleshooting."},
    SettingInfo {"log_safehouse", G::Logs, "Log: safehouse coin, crate, fishing and gear slots",
        "Writes where the bird's nest coin appears, whether the supply crate's coin was fixed, each fishing catch, the "
        "gear slots the mod sets and why any of them was left as the game made it to the log file, for "
        "troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logSafehouse)},
    SettingInfo {"log_supplier_crates", G::Logs, "Log: supplier and supply crates",
        "Writes how the mod changes the supplier's odds and picks, what each supply crate offers (its items and "
        "guns) and what you take, and why any of it was left as the game made it, to the log file, for "
        "troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logSupplierCrates), {}, {},
        "Log: supplier zone",
        "Writes each supplier zone the mod makes small to the log file, for troubleshooting."},
    SettingInfo {"log_targets", G::Logs, "Log: target, enforcer and guard weapon swaps",
        "Writes which NPCs become possible targets, which enforcers swap and which weapons guards get to the log "
        "file, for troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logTargets)},
    SettingInfo {"log_weapons", G::Logs, "Log: weapon rarities, holstering, briefcases and sniper rifles",
        "Writes the shuffled weapon rarities, the long melee weapons and the mace 47 can now holster, the briefcases "
        "long melee weapons now fit in and the disguises where sniper rifles were made legal to the log file, for "
        "troubleshooting.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}, FR_GET(c.logWeapons), {}, {},
        "Log: holstering, briefcases and sniper rifles",
        "Writes the long melee weapons and the mace 47 can now holster, the briefcases long melee weapons now fit in "
        "and the sniper rifles made legal to the log file, for troubleshooting."},
    SettingInfo {"log_safe_spots", G::Logs, "Log: where safes can appear",
        "Writes how many places each mission has for its safe, which one the game picked and where, and what a map "
        "variant placed near it to the log file, for troubleshooting.",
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

    // Essentials has no loadouts or campaigns, so its log holds less.
    const std::string_view holds = edition == Edition::Essentials
                                       ? "items and file paths on your PC"
                                       : "items, loadouts, objectives and campaign seeds and file paths on your PC";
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
        case SettingGroup::ClientReqs: return "Common objectives";
        case SettingGroup::Prestige: return "Prestige objectives";
        case SettingGroup::Showdowns: return "Showdowns";
        case SettingGroup::Money: return "Payouts";
        case SettingGroup::Loot: return "Loot money";
        case SettingGroup::Safehouse: return "Coin, crate and fishing";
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
        case SettingGroup::Backup: return SettingSection::Guards;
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
    // its section's (Safehouse's "Coin, crate and fishing").
    return edition != Edition::Randomizer || SettingGroupName(group) == SettingSectionName(edition, section);
}

std::string_view SettingAppliesText(SettingApplies applies) {
    return SettingAppliesTextIn(BuiltEdition(), applies);
}

std::string_view SettingAppliesTextIn(Edition edition, SettingApplies applies) {
    switch (applies) {
        case SettingApplies::Restart: return "after restarting the game";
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
        Named {"client_reqs_mode", "campaign", "A list per campaign"},
        Named {"client_reqs_mode", "mission", "Every allowed objective"},
        Named {"update_channel", "stable", "Stable"},
        Named {"update_channel", "beta", "Beta"},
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
