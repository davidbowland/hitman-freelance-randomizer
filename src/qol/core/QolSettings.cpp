#include "QolSettings.h"

#include "CoreSettings.h"
#include "Edition.h"
#include "GearSlots.h"
#include "QolConfig.h"
#include "QolLogTopics.h"

#include <algorithm>
#include <array>
#include <vector>

namespace fr {

namespace {

using T = SettingType;

// Trailing fields a row leaves out keep their defaults.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
// clang-format off
constexpr std::array kRows = {
    // --- Free items ----------------------------------------------------------------------------------------------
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
        T::Choice, "nails", 0, 0, 0, false, "off|nails", {}, {}, {}, {}, {}, true},
    SettingInfo {"lockpick_nails", &groups::FreeItems, "Rusty nails given",
        "How many Rusty Old Nails 47 gets.",
        T::Int, "5", 1, 20, 1, false, {}, "lockpick_grant", {}, {}},

    // --- Items you don't own -------------------------------------------------------------------------------------
    SettingInfo {"npc_item_labels", &groups::UnownedItems, "Label NPCs carrying items you don't own",
        "Shows a label over any nearby NPC carrying a weapon or tool you could keep but don't own yet.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"npc_item_labels_range", &groups::UnownedItems, "Label range",
        "How far from 47 an NPC can be and still get a label, in steps of 5 m.", T::Number, "20", 5, 50, 5, false, {},
        "npc_item_labels", {}, "m"},
    SettingInfo {"npc_item_labels_keys", &groups::UnownedItems, "Also label keys you don't have",
        "The labels also name the keys and keycards NPCs carry, except any that 47 carries now.",
        T::Bool, "true", 0, 0, 0, false, {}, "npc_item_labels", {}, {}},
    SettingInfo {"pickup_notice", &groups::UnownedItems, "Show notification when picking up an unowned weapon or tool",
        "When 47 picks up a weapon or tool you could keep but don't own, \"UNOWNED WEAPON\" or \"UNOWNED TOOL\" "
        "appears above its name for 3 seconds. The same item won't trigger it again for 5 minutes.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Weapons -------------------------------------------------------------------------------------------------
    SettingInfo {"long_melee_briefcase", &groups::Weapons, "Long melee weapons fit in a briefcase",
        "47 can put long melee weapons in a briefcase, such as the croquet mallet, katana, baseball bat, shovel and "
        "golf club. Other cases, remote detonators, cameras and radios still don't fit.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"holster_long_melee", &groups::Weapons, "Holster long melee weapons",
        "47 can carry long melee weapons on his back, such as the croquet mallet, a baseball bat, an axe, a shovel or "
        "a cane. Ones that are legal to carry may start there instead of in a briefcase.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"concealable_mace", &groups::Weapons, "Holsterable mace",
        "47 can holster the mace, so it no longer comes in a briefcase.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"legal_sniper_rifles", &groups::Weapons, "Sniper rifles legal where guns are",
        "In a disguise that lets 47 carry a gun openly, such as most guards', a sniper rifle in his hands is legal "
        "too, not only in the few disguises that already allow one.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Missions & Objectives -----------------------------------------------------------------------------------
    SettingInfo {"supplier_small_zone", &groups::MissionsObjectives, "Small supplier busy zones",
        "A supplier won't deal while someone stands in the area around him. This shrinks every supplier's area to "
        "the size of the smallest one in the game, so passers-by bother him less. Off: each supplier keeps his own "
        "area.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"new_york_toilet_fix", &groups::MissionsObjectives, "Fix applicant not occupying toilet in New York",
        "In New York, an NPC made sick by emetic poison can use the toilet by the second-floor waiting lounge, except "
        "while the job applicant is in that bathroom. Off: as in the normal game, they can use it only while he's in "
        "there.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"sick_spot_kills", &groups::MissionsObjectives, "Sick NPCs prefer going where you can kill them",
        "An NPC made sick by emetic poison prefers to throw up where 47 can kill them: a toilet or other water to "
        "drown them in, or a ledge or railing to push them off. Off: they pick a place as in the normal game.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"sick_spot_kill_boost", &groups::MissionsObjectives, "How strongly they prefer those places",
        "How much more those places attract a sick NPC than a bin, a bush or a corner. Higher: they walk farther "
        "to reach one. 0: no preference.",
        T::Int, "1000", 0, 1500, 50, false, {}, "sick_spot_kills", {}, {}},
    SettingInfo {"arrange_meeting_fix", &groups::MissionsObjectives, "Fix Arrange Meeting",
        "Sometimes a burner phone meeting is confirmed but never starts, so Arrange Meeting fails. This fixes it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"suspect_look_marks", &groups::MissionsObjectives, "Mark suspects' looks and tells in the camera",
        "In showdowns, the camera shows which looks a suspect has, and which tells and agendas you've seen them do. "
        "Tells and agendas need a 16:9 or 16:10 screen.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"showdown_auto_select", &groups::MissionsObjectives, "Select the showdown automatically",
        "When the showdown is the only mission left, it's selected for you, so you don't have to pick it on the "
        "safehouse map. You can still cancel it there.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"waive_death_penalty", &groups::MissionsObjectives, "Skip the penalty for deaths you didn't cause",
        "The game takes 50 merces when a bystander dies (1,000 for a suspect), even when you had nothing to do with "
        "it. On: a death the game itself says you didn't cause is free. Your kills, accidents, poison and explosives "
        "still cost merces, and so do deaths in a crowd.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"walk_past_npcs", &groups::MissionsObjectives, "Walk through NPCs after bumping into them",
        "When 47 bumps into an NPC, they stay in his way for a moment, and then he can walk through them for about 2 "
        "seconds. This keeps them from trapping you in doorways. Off: they block you as in the normal game.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"key_legality", &groups::MissionsObjectives, "Keys and keycards",
        "In the normal game, many keycard readers are legal to use only in certain disguises, and some keys are "
        "illegal to pick up. Choose what's legal in any disguise: using them, picking them up too, or neither. "
        "Lockpicks, crowbars and the electronic key hacker stay illegal, and so does trespassing.",
        T::Choice, "use", 0, 0, 0, false, "off|use|pickup_and_use", {}, {}, {}},

    // --- Safehouse -----------------------------------------------------------------------------------------------
    SettingInfo {"safehouse_coin", &groups::Safehouse, "Bird's nest coin always spawns",
        "The bird's nest coin in the safehouse always appears, in one of its two nests.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"supply_crate_coin", &groups::Safehouse, "Fix supply crate's Outstanding Service coin",
        "The Outstanding Service coin can turn up in the safehouse's supply crate in any syndicate. Off: it turns up "
        "in only one, so in the others the crate opens empty once the coin is all you're missing.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"mission_details_stay", &groups::Safehouse, "Keep mission details on the safehouse screen",
        "The big screen in the safehouse shows how many targets, safes, couriers and suppliers the mission has. In the "
        "normal game they disappear when you pick a prestige objective. On: they stay.",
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

    // --- Logs ----------------------------------------------------------------------------------------------------
    SettingInfo {"log_loadout", &groups::Logs, "Log: pickup notices, NPC item labels, suspect marks and free items",
        "Logs each pickup notice, the NPC item labels, the showdown camera's suspect marks, the free items and "
        "lockpick 47 gets, and the gear put away after missions.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_money", &groups::Logs, "Log: death penalty",
        "Logs each death penalty the mod skips, and why.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_prestige_cards", &groups::Logs, "Log: Arrange Meeting fix",
        "Logs what the Arrange Meeting fix sees and does.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_safehouse", &groups::Logs,
        "Log: safehouse mission details, coins, fishing, gear slots and showdown",
        "Logs whether the mission details stay on the safehouse screen, where the bird's nest coin appears, whether "
        "the supply crate's coin was fixed, each fishing catch, the gear slots the mod sets, the showdown it selects "
        "and why any of them was left as the game made it.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_supplier_crates", &groups::Logs, "Log: supplier zone",
        "Logs each supplier zone the mod makes small.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},
    SettingInfo {"log_weapons", &groups::Logs, "Log: holstering, briefcases and sniper rifles",
        "Logs the long melee weapons and the mace 47 can now holster, the briefcases long melee weapons now fit in "
        "and the sniper rifles made legal.",
        T::Bool, "true", 0, 0, 0, false, {}, {}, {}, {}},

    // --- Testing tools -------------------------------------------------------------------------------------------
    // No log topic but a switch of its own, off by default. The ini key keeps its probe_* name.
    SettingInfo {"probe_npc_item_labels_all", &groups::Testing, "Label every item NPCs carry",
        "Labels every gun, tool and key the NPCs near 47 carry, including ones 47 already owns or carries, to check "
        "the NPC item labels. Shows the labels even with \"Label NPCs carrying items you don't own\" off (at its Label "
        "range). The \"npc labels:\" lines written to the log (Log: pickup notices, NPC item labels, suspect marks and "
        "free items) mark the items only this shows. Off for normal play.",
        T::Bool, "false", 0, 0, 0, false, {}, {}, {}, {}},
};
// clang-format on
#pragma GCC diagnostic pop

// A setting's value in the config that holds it, as ini text.
struct Start {
    std::string_view key;
    std::string (*value)(const QolConfig&);
};

constexpr std::array kStarts = {
    Start {"grant_coin", +[](const QolConfig& c) { return SettingText(c.grantCoin); }},
    Start {"grant_fish", +[](const QolConfig& c) { return SettingText(c.grantFish); }},
    Start {"grant_lethal_poison", +[](const QolConfig& c) { return SettingText(c.grantLethalPoison); }},
    Start {"grant_makeshift_explosive", +[](const QolConfig& c) { return SettingText(c.grantMakeshiftExplosive); }},
    Start {"lockpick_grant", +[](const QolConfig& c) { return c.lockpickGrant; }},
    Start {"lockpick_nails", +[](const QolConfig& c) { return SettingText(c.lockpickNails); }},
    Start {"npc_item_labels", +[](const QolConfig& c) { return SettingText(c.npcItemLabels); }},
    Start {"npc_item_labels_range", +[](const QolConfig& c) { return SettingText(c.npcItemLabelsRange); }},
    Start {"npc_item_labels_keys", +[](const QolConfig& c) { return SettingText(c.npcItemLabelsKeys); }},
    Start {"pickup_notice", +[](const QolConfig& c) { return SettingText(c.pickupNotice); }},
    Start {"long_melee_briefcase", +[](const QolConfig& c) { return SettingText(c.longMeleeBriefcase); }},
    Start {"holster_long_melee", +[](const QolConfig& c) { return SettingText(c.holsterLongMelee); }},
    Start {"concealable_mace", +[](const QolConfig& c) { return SettingText(c.concealableMace); }},
    Start {"legal_sniper_rifles", +[](const QolConfig& c) { return SettingText(c.legalSniperRifles); }},
    Start {"supplier_small_zone", +[](const QolConfig& c) { return SettingText(c.supplierSmallZone); }},
    Start {"new_york_toilet_fix", +[](const QolConfig& c) { return SettingText(c.newYorkToiletFix); }},
    Start {"sick_spot_kills", +[](const QolConfig& c) { return SettingText(c.sickSpotKills); }},
    Start {"sick_spot_kill_boost", +[](const QolConfig& c) { return SettingText(c.sickSpotKillBoost); }},
    Start {"arrange_meeting_fix", +[](const QolConfig& c) { return SettingText(c.arrangeMeetingFix); }},
    Start {"suspect_look_marks", +[](const QolConfig& c) { return SettingText(c.suspectLookMarks); }},
    Start {"showdown_auto_select", +[](const QolConfig& c) { return SettingText(c.showdownAutoSelect); }},
    Start {"waive_death_penalty", +[](const QolConfig& c) { return SettingText(c.waiveDeathPenalty); }},
    Start {"walk_past_npcs", +[](const QolConfig& c) { return SettingText(c.walkPastNpcs); }},
    Start {"key_legality", +[](const QolConfig& c) { return c.keyLegality; }},
    Start {"safehouse_coin", +[](const QolConfig& c) { return SettingText(c.safehouseCoin); }},
    Start {"supply_crate_coin", +[](const QolConfig& c) { return SettingText(c.supplyCrateCoin); }},
    Start {"mission_details_stay", +[](const QolConfig& c) { return SettingText(c.missionDetailsStay); }},
    Start {"fishing_script", +[](const QolConfig& c) { return SettingText(c.fishingScript); }},
    Start {"put_gear_away", +[](const QolConfig& c) { return c.putGearAway; }},
    Start {"gear_slots", +[](const QolConfig& c) { return SettingText(c.gearSlots); }},
    Start {"probe_npc_item_labels_all", +[](const QolConfig& c) { return SettingText(c.probeNpcItemLabelsAll); }},
};

ModSettings Make() {
    ModSettings mod;
    mod.sections = {
        {&sections::General, {&groups::General}},
        {&sections::FreeItems, {&groups::FreeItems}},
        {&sections::UnownedItems, {&groups::UnownedItems}},
        {&sections::Weapons, {&groups::Weapons}},
        {&sections::MissionsObjectives, {&groups::MissionsObjectives}},
        {&sections::Safehouse, {&groups::Safehouse}},
        {&sections::Advanced, {&groups::Logs, &groups::Testing}},
    };
    mod.overrides = {
        {.key = "check_for_updates", .help = kQolUpdateHelp},
        {.key = "log_ai_difficulty",
         .label = "Log: emetic poison spots and walking through NPCs",
         .help = "Logs where NPCs made sick by emetic poison go to throw up, and when 47 can walk through the NPCs he "
                 "bumped into."},
        {.key = "log_missions",
         .help = "Logs each level load, which of the mod's features run in it, and the keycard readers and keys made "
                 "legal."},
    };
    mod.rows = ArrangeSettings(mod, SettingRows({CoreRows(), QolRows(), AiLogRows()}));
    mod.intros = {QolLogsIntro(EditionOf(Edition::Essentials).modName, "items and file paths on your PC")};
    mod.choiceNames = CoreChoiceNames();

    for (const SettingChoiceName& name : QolChoiceNames())
        mod.choiceNames.push_back(name);

    // Built, then moved in: GCC 13 warns falsely (array-bounds) when a one-entry list is assigned directly.
    mod.timings = std::vector {QolLoadWords()};
    mod.topicsToLoad = {&topics::Missions, &topics::Loadout, &topics::SupplierCrates, &topics::PrestigeCards,
                        &topics::Weapons,  &topics::Money,   &topics::AiDifficulty,   &topics::Safehouse};
    mod.topicsToShow = mod.topicsToLoad;
    mod.startValues = {CoreStartValue, QolStartValue};
    IndexSettings(mod);
    return mod;
}

} // namespace

constinit const std::string_view kQolUpdateHelp =
    "At each game start, the mod asks GitHub whether a newer version is out and, if so, tells you in the "
    "safehouse and in this window. Nothing is downloaded unless you choose to update.";

std::span<const SettingInfo> QolRows() {
    return kRows;
}

std::vector<SettingChoiceName> QolChoiceNames() {
    return {
        {"put_gear_away", "all", "Everything you didn't bring"},
        {"put_gear_away", "owned", "Only gear you already own"},
        {"put_gear_away", "off", "Off"},
        {"key_legality", "off", "Same as the normal game"},
        {"key_legality", "use", "Always legal to use"},
        {"key_legality", "pickup_and_use", "Always legal to pick up and use"},
    };
}

std::optional<std::string> QolStartValue(std::string_view p_Key) {
    const auto at =
        std::find_if(kStarts.begin(), kStarts.end(), [p_Key](const Start& start) { return start.key == p_Key; });

    if (at == kStarts.end())
        return std::nullopt;

    return at->value(QolConfig {});
}

SettingTimingWords QolLoadWords() {
    return {SettingApplies::NextLoad,
            "at the next mission start, restart or safehouse visit",
            "the next mission or safehouse visit",
            "next mission",
            {}};
}

SettingIntroOverride QolLogsIntro(std::string_view p_ModName, std::string_view p_Holds) {
    const std::string file = std::string(p_ModName) + ".log";
    return {
        &groups::Logs,
        "These switches decide what goes into the log file, " + file +
            ", next to the mod; they change nothing in the game. A few essential lines are always written: the "
            "mod loading, the settings it read, and errors. The switches are on by default and write what each "
            "feature did and why it did nothing when it didn't, enough to look into a problem. The log holds your " +
            std::string(p_Holds) + ": check it before you share it."};
}

const ModSettings& EssentialsSettings() {
    static const ModSettings s_Mod = Make();
    return s_Mod;
}

} // namespace fr
