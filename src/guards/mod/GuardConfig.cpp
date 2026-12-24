#include "GuardConfig.h"

#include "FreelancerMod.h"
#include "ModLog.h"
#include "SettingsTable.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace {

void ReadBool(FreelancerMod& p_Mod, std::string_view p_Key, bool p_Default, bool& p_Out) {
    if (fr::FindSetting(p_Key))
        p_Out = p_Mod.LoadBool(p_Key, p_Default);
}

void ReadDouble(FreelancerMod& p_Mod, std::string_view p_Key, double p_Default, double& p_Out) {
    if (fr::FindSetting(p_Key))
        p_Out = p_Mod.LoadDouble(p_Key, p_Default);
}

void ReadInt(FreelancerMod& p_Mod, std::string_view p_Key, int32_t p_Default, int32_t& p_Out) {
    if (fr::FindSetting(p_Key))
        p_Out = p_Mod.LoadInt(p_Key, p_Default);
}

// A chance in whole percent.
void ReadChance(FreelancerMod& p_Mod, std::string_view p_Key, int p_DefaultPercent, int32_t& p_Out) {
    if (fr::FindSetting(p_Key))
        p_Out = static_cast<int32_t>(
            std::lround(fr::FractionToPercent(p_Mod.LoadPercent(p_Key, p_DefaultPercent / 100.0))));
}

} // namespace

void LoadInvestigationConfig(FreelancerMod& p_Mod, fr::InvestigationConfig& p_Config) {
    const fr::InvestigationConfig s_Defaults;

    ReadBool(p_Mod, "footsteps_investigate", s_Defaults.footstepsInvestigate, p_Config.footstepsInvestigate);
    int32_t s_Chance = p_Config.footstepsInvestigateChance;
    ReadChance(p_Mod, "footsteps_investigate_chance", s_Defaults.footstepsInvestigateChance, s_Chance);
    p_Config.footstepsInvestigateChance = fr::ClampFootstepInvestigateChance(s_Chance);

    if (p_Config.footstepsInvestigateChance != s_Chance)
        Log("settings: footsteps_investigate_chance {} is outside 0-100; using {}", s_Chance,
            p_Config.footstepsInvestigateChance);

    // backup_guard: a guard taken down mid-investigation of a noise brings another (Investigations.h), with
    // backup_guard_chance per backup.
    ReadBool(p_Mod, "backup_guard", s_Defaults.backupGuard, p_Config.backupGuard);
    int32_t s_BackupChance = p_Config.backupGuardChance;
    ReadChance(p_Mod, "backup_guard_chance", s_Defaults.backupGuardChance, s_BackupChance);
    p_Config.backupGuardChance = fr::ClampBackupChance(s_BackupChance);

    if (p_Config.backupGuardChance != s_BackupChance)
        Log("settings: backup_guard_chance {} is outside 0-100; using {}", s_BackupChance, p_Config.backupGuardChance);

    int32_t s_DelayMin = p_Config.backupGuardDelayMin;
    int32_t s_DelayMax = p_Config.backupGuardDelayMax;
    ReadInt(p_Mod, "backup_guard_delay_min", s_Defaults.backupGuardDelayMin, s_DelayMin);
    ReadInt(p_Mod, "backup_guard_delay_max", s_Defaults.backupGuardDelayMax, s_DelayMax);
    const fr::BackupDelays s_Delays = fr::ClampBackupDelays(s_DelayMin, s_DelayMax);
    p_Config.backupGuardDelayMin = s_Delays.min;
    p_Config.backupGuardDelayMax = s_Delays.max;

    if (s_Delays.min != s_DelayMin || s_Delays.max != s_DelayMax)
        Log("settings: backup_guard_delay_min {} / backup_guard_delay_max {} are outside 0-{} or max is below min; "
            "using {} / {}",
            s_DelayMin, s_DelayMax, fr::kBackupDelayLimit, s_Delays.min, s_Delays.max);

    ReadBool(p_Mod, "backup_guard_notice", s_Defaults.backupGuardNotice, p_Config.backupGuardNotice);
    Log("config: footsteps_investigate {}, footsteps_investigate_chance {}%, backup_guard {} ({}-{} s after the "
        "takedown, chance {}%, notice {})",
        p_Config.footstepsInvestigate, p_Config.footstepsInvestigateChance, p_Config.backupGuard, s_Delays.min,
        s_Delays.max, p_Config.backupGuardChance, p_Config.backupGuardNotice);
}

void LoadFootstepConfig(FreelancerMod& p_Mod, fr::FootstepConfig& p_Config) {
    const fr::FootstepConfig s_Defaults = fr::DefaultFootstepConfig();
    fr::FootstepConfig s_Steps = p_Config;
    ReadBool(p_Mod, "footsteps", s_Defaults.on, s_Steps.on);

    for (size_t i = 0; i < fr::kFootstepGaits; ++i) {
        const std::string_view s_Key = fr::FootstepGaits()[i].key;
        ReadBool(p_Mod, fmt::format("footsteps_{}", s_Key), s_Defaults.enabled[i], s_Steps.enabled[i]);
        ReadDouble(p_Mod, fmt::format("footsteps_{}_range", s_Key), s_Defaults.range[i], s_Steps.range[i]);
    }

    ReadDouble(p_Mod, "footsteps_sigma", s_Defaults.roll.sigma, s_Steps.roll.sigma);
    ReadDouble(p_Mod, "footsteps_lean", s_Defaults.roll.lean, s_Steps.roll.lean);
    ReadDouble(p_Mod, "footsteps_min", s_Defaults.roll.clampMin, s_Steps.roll.clampMin);
    ReadDouble(p_Mod, "footsteps_max", s_Defaults.roll.clampMax, s_Steps.roll.clampMax);
    p_Config = fr::SanitizeFootstepConfig(s_Steps);
    const fr::RollConfig& s_Roll = p_Config.roll;

    if (s_Roll.sigma != s_Steps.roll.sigma || s_Roll.lean != s_Steps.roll.lean ||
        s_Roll.clampMin != s_Steps.roll.clampMin || s_Roll.clampMax != s_Steps.roll.clampMax) {
        Log("settings: invalid footstep roll values reset to defaults (loaded footsteps_sigma {} footsteps_lean {} "
            "footsteps_min {} footsteps_max {}; using {} {} {} {})",
            s_Steps.roll.sigma, s_Steps.roll.lean, s_Steps.roll.clampMin, s_Steps.roll.clampMax, s_Roll.sigma,
            s_Roll.lean, s_Roll.clampMin, s_Roll.clampMax);
    }

    std::string s_Gaits;

    for (size_t i = 0; i < fr::kFootstepGaits; ++i) {
        const std::string_view s_Key = fr::FootstepGaits()[i].key;

        if (p_Config.range[i] != s_Steps.range[i]) {
            Log("settings: footsteps_{}_range = {} is not a range above 0; using {}", s_Key, s_Steps.range[i],
                p_Config.range[i]);
        }

        s_Gaits += fmt::format("{}{} {} ({} m)", s_Gaits.empty() ? "" : ", ", s_Key, p_Config.enabled[i] ? "on" : "off",
                               p_Config.range[i]);
    }

    Log("config: footsteps {}: {}; {}", p_Config.on, s_Gaits,
        p_Config.vary ? fmt::format("roll sigma {} lean {} min {} max {}", s_Roll.sigma, s_Roll.lean, s_Roll.clampMin,
                                    s_Roll.clampMax)
                      : std::string("the same in every mission"));
}
