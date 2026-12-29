#include "EditionSettings.h"

#include "Config.h"
#include "LogTopics.h"
#include "SettingGroups.h"

#include <algorithm>
#include <array>

namespace fr {

namespace {

struct Start {
    std::string_view key;
    std::string (*value)(const Config&);
};

constexpr std::array kStarts = {
    Start {"enabled", +[](const Config& c) { return SettingText(c.enabled); }},
    Start {"check_for_updates", +[](const Config& c) { return SettingText(c.checkForUpdates); }},
    Start {"update_channel", +[](const Config& c) { return std::string(UpdateChannelName(c.updateChannel)); }},
    Start {"auto_update", +[](const Config& c) { return SettingText(c.autoUpdate); }},
    Start {"npc_item_labels", +[](const Config& c) { return SettingText(c.npcItemLabels); }},
    Start {"npc_item_labels_range", +[](const Config& c) { return SettingText(c.npcItemLabelsRange); }},
    Start {"npc_item_labels_keys", +[](const Config& c) { return SettingText(c.npcItemLabelsKeys); }},
    Start {"pickup_notice", +[](const Config& c) { return SettingText(c.pickupNotice); }},
    Start {"long_melee_briefcase", +[](const Config& c) { return SettingText(c.longMeleeBriefcase); }},
    Start {"grant_coin", +[](const Config& c) { return SettingText(c.grantCoin); }},
    Start {"grant_fish", +[](const Config& c) { return SettingText(c.grantFish); }},
    Start {"grant_lethal_poison", +[](const Config& c) { return SettingText(c.grantLethalPoison); }},
    Start {"grant_makeshift_explosive", +[](const Config& c) { return SettingText(c.grantMakeshiftExplosive); }},
    Start {"lockpick_grant", +[](const Config& c) { return c.lockpickGrant; }},
    Start {"lockpick_nails", +[](const Config& c) { return SettingText(c.lockpickNails); }},
    Start {"supplier_small_zone", +[](const Config& c) { return SettingText(c.supplierSmallZone); }},
    Start {"holster_long_melee", +[](const Config& c) { return SettingText(c.holsterLongMelee); }},
    Start {"concealable_mace", +[](const Config& c) { return SettingText(c.concealableMace); }},
    Start {"legal_sniper_rifles", +[](const Config& c) { return SettingText(c.legalSniperRifles); }},
    Start {"new_york_toilet_fix", +[](const Config& c) { return SettingText(c.newYorkToiletFix); }},
    Start {"sick_spot_kills", +[](const Config& c) { return SettingText(c.sickSpotKills); }},
    Start {"sick_spot_kill_boost", +[](const Config& c) { return SettingText(c.sickSpotKillBoost); }},
    Start {"arrange_meeting_fix", +[](const Config& c) { return SettingText(c.arrangeMeetingFix); }},
    Start {"suspect_look_marks", +[](const Config& c) { return SettingText(c.suspectLookMarks); }},
    Start {"waive_death_penalty", +[](const Config& c) { return SettingText(c.waiveDeathPenalty); }},
    Start {"safehouse_coin", +[](const Config& c) { return SettingText(c.safehouseCoin); }},
    Start {"supply_crate_coin", +[](const Config& c) { return SettingText(c.supplyCrateCoin); }},
    Start {"fishing_script", +[](const Config& c) { return SettingText(c.fishingScript); }},
    Start {"put_gear_away", +[](const Config& c) { return c.putGearAway; }},
    Start {"gear_slots", +[](const Config& c) { return SettingText(c.gearSlots); }},
    Start {"probe_npc_item_labels_all", +[](const Config& c) { return SettingText(c.probeNpcItemLabelsAll); }},
    Start {"where_campaign", +[](const Config& c) { return SettingText(c.whereCampaign); }},
    Start {"where_escalations", +[](const Config& c) { return SettingText(c.whereEscalations); }},
    Start {"where_freelancer", +[](const Config& c) { return SettingText(c.whereFreelancer); }},
};

const std::vector<LogTopic*>& SharedTopics() {
    static const std::vector<LogTopic*> s_Topics {
        &topics::Missions, &topics::Loadout, &topics::SupplierCrates, &topics::PrestigeCards,
        &topics::Weapons,  &topics::Money,   &topics::AiDifficulty,   &topics::Safehouse,
    };
    return s_Topics;
}

std::string LogsIntroText(Edition edition) {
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

// The mods but the Randomizer: the row's solo words, or in a small edition its small ones where it has them.
SettingOverride OverrideOf(Edition edition, const SettingInfo& info) {
    const bool small = IsSmallEdition(edition);
    const auto words = [small](std::string_view soloWords, std::string_view smallWords) {
        return small && !smallWords.empty() ? smallWords : soloWords;
    };
    SettingOverride out {.key = info.key,
                         .group = nullptr,
                         .label = words(info.soloLabel, info.smallLabel),
                         .help = words(info.soloHelp, info.smallHelp),
                         .parent = small ? info.smallParent : std::string_view {}};

    if (!small && info.group != &groups::General && info.group != &groups::Logs && info.group != &groups::Testing)
        out.group = FeatureGroupOf(FeatureOfSetting(info)).essentialsGroup;

    return out;
}

ModSettings Make(Edition edition, std::vector<SettingSectionLayout> layout, std::string_view first = {}) {
    ModSettings mod;
    const std::vector<const SettingInfo*> held = HeldSettings(edition);
    mod.sections = std::move(layout);

    for (const SettingInfo* info : held) {
        const SettingOverride override = OverrideOf(edition, *info);

        if (override.group || !override.label.empty() || !override.help.empty() || !override.parent.empty())
            mod.overrides.push_back(override);
    }

    mod.rows = ArrangeSettings(mod, held, first);
    mod.intros = {LogsIntro(edition)};
    mod.choiceNames = SharedChoiceNames();
    mod.timings = {SafehouseLoadWords()};

    if (IsSmallEdition(edition))
        mod.timings = {{SettingApplies::NextLoad,
                        "at the next mission start or restart",
                        "the next mission start or restart",
                        "next mission",
                        {}}};

    for (LogTopic* const topic : SharedTopics()) {
        if (FindSetting(mod, topic->Key()))
            mod.topicsToLoad.push_back(topic);
    }

    mod.topicsToShow = mod.topicsToLoad;
    mod.startValues = {SharedStartValue};
    return mod;
}

} // namespace

const ModSettings& EssentialsSettings() {
    static const ModSettings s_Mod =
        Make(Edition::Essentials, {
                                      {&sections::General, {&groups::General}},
                                      {&sections::FreeItems, {&groups::FreeItems}},
                                      {&sections::UnownedItems, {&groups::UnownedItems}},
                                      {&sections::Weapons, {&groups::Weapons}},
                                      {&sections::MissionsObjectives, {&groups::MissionsObjectives}},
                                      {&sections::Safehouse, {&groups::Safehouse}},
                                      {&sections::Advanced, {&groups::Logs, &groups::Testing}},
                                  });
    return s_Mod;
}

const ModSettings& BackupSettings() {
    static const ModSettings s_Mod = Make(Edition::Backup, {
                                                               {&sections::General, {&groups::General}},
                                                               {&sections::Places, {&groups::Places}},
                                                               {&sections::Backup, {&groups::Backup}},
                                                               {&sections::Advanced, {&groups::Logs}},
                                                           });
    return s_Mod;
}

const ModSettings& FootstepsSettings() {
    // Guards investigate footsteps stays ahead of the movement checkboxes.
    static const ModSettings s_Mod = Make(Edition::Footsteps,
                                          {
                                              {&sections::General, {&groups::General}},
                                              {&sections::Places, {&groups::Places}},
                                              {&sections::Footsteps, {&groups::Footsteps}},
                                              {&sections::Advanced, {&groups::Logs}},
                                          },
                                          "footsteps_investigate");
    return s_Mod;
}

std::vector<const SettingInfo*> HeldSettings(Edition edition) {
    std::vector<const SettingInfo*> held;

    for (const SettingInfo& info : AllSettings()) {
        if (EditionHas(edition, FeatureOfSetting(info)))
            held.push_back(&info);
    }

    return held;
}

SettingIntroOverride LogsIntro(Edition edition) {
    return {&groups::Logs, LogsIntroText(edition)};
}

SettingTimingWords SafehouseLoadWords() {
    return {SettingApplies::NextLoad,
            "at the next mission start, restart or safehouse visit",
            "the next mission or safehouse visit",
            "next mission",
            {}};
}

std::vector<SettingChoiceName> SharedChoiceNames() {
    return {
        {"update_channel", "stable", "Stable"},
        {"update_channel", "beta", "Beta"},
        {"put_gear_away", "all", "Everything you didn't bring"},
        {"put_gear_away", "owned", "Only gear you already own"},
        {"put_gear_away", "off", "Off"},
    };
}

std::optional<std::string> SharedStartValue(std::string_view key) {
    for (const LogTopic* const topic : SharedTopics()) {
        if (topic->Key() == key)
            return SettingText(LogTopic::kOnByDefault);
    }

    const auto at =
        std::find_if(kStarts.begin(), kStarts.end(), [key](const Start& start) { return start.key == key; });

    if (at == kStarts.end())
        return std::nullopt;

    return at->value(Config {});
}

} // namespace fr
