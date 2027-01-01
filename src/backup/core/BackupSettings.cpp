#include "BackupSettings.h"

#include "CoreSettings.h"
#include "Edition.h"
#include "GuardSettings.h"
#include "Investigations.h"
#include "LogTopics.h"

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
};
// clang-format on
#pragma GCC diagnostic pop

// A setting's value in the config that holds it, as ini text.
struct Start {
    std::string_view key;
    std::string (*value)(const InvestigationConfig&);
};

constexpr std::array kStarts = {
    Start {"backup_guard_chance", +[](const InvestigationConfig& c) { return SettingText(c.backupGuardChance); }},
    Start {"backup_guard_delay_min", +[](const InvestigationConfig& c) { return SettingText(c.backupGuardDelayMin); }},
    Start {"backup_guard_delay_max", +[](const InvestigationConfig& c) { return SettingText(c.backupGuardDelayMax); }},
    Start {"backup_guard_notice", +[](const InvestigationConfig& c) { return SettingText(c.backupGuardNotice); }},
};

ModSettings Make() {
    ModSettings mod;
    mod.sections = {
        {&sections::General, {&groups::General}},
        {&sections::Places, {&groups::Places}},
        {&sections::Backup, {&groups::Backup}},
        {&sections::Advanced, {&groups::Logs}},
    };
    // One-entry lists are built, then moved in: GCC 13 warns falsely (array-bounds) when one is assigned directly.
    mod.overrides = std::vector<SettingOverride> {
        {.key = "check_for_updates", .help = kGuardUpdateHelp},
    };
    mod.rows = ArrangeSettings(mod, SettingRows({CoreRows(), PlaceRows(), BackupRows()}));
    mod.intros = {GuardLogsIntro(EditionOf(Edition::Backup).modName)};
    mod.choiceNames = CoreChoiceNames();
    mod.timings = std::vector {SmallLoadWords()};
    mod.topicsToLoad = std::vector {&topics::Missions};
    mod.topicsToShow = mod.topicsToLoad;
    mod.startValues = {CoreStartValue, PlaceStartValue, BackupStartValue};
    IndexSettings(mod);
    return mod;
}

} // namespace

std::span<const SettingInfo> BackupRows() {
    return kRows;
}

std::optional<std::string> BackupStartValue(std::string_view p_Key) {
    const auto at =
        std::find_if(kStarts.begin(), kStarts.end(), [p_Key](const Start& start) { return start.key == p_Key; });

    if (at == kStarts.end())
        return std::nullopt;

    return at->value(InvestigationConfig {});
}

const ModSettings& BackupSettings() {
    static const ModSettings s_Mod = Make();
    return s_Mod;
}

} // namespace fr
