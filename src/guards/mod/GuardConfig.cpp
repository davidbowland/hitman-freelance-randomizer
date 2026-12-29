#include "GuardConfig.h"

#include "FreelancerMod.h"
#include "ModLog.h"
#include "ModSettings.h"
#include "OptionalSettingRead.h"

#include <cmath>
#include <cstdint>
#include <string_view>

namespace {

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

    // backup_guard: a guard taken down mid-investigation of a noise brings another (Investigations.h), with
    // backup_guard_chance per backup.
    ReadBool(p_Mod, "backup_guard", s_Defaults.backupGuard, p_Config.backupGuard);
    int32_t s_BackupChance = p_Config.backupGuardChance;
    ReadChance(p_Mod, "backup_guard_chance", s_Defaults.backupGuardChance, s_BackupChance);
    p_Config.backupGuardChance = fr::ClampBackupChance(s_BackupChance);

    int32_t s_DelayMin = p_Config.backupGuardDelayMin;
    int32_t s_DelayMax = p_Config.backupGuardDelayMax;
    ReadInt(p_Mod, "backup_guard_delay_min", s_Defaults.backupGuardDelayMin, s_DelayMin);
    ReadInt(p_Mod, "backup_guard_delay_max", s_Defaults.backupGuardDelayMax, s_DelayMax);
    const fr::BackupDelays s_Delays = fr::ClampBackupDelays(s_DelayMin, s_DelayMax);
    p_Config.backupGuardDelayMin = s_Delays.min;
    p_Config.backupGuardDelayMax = s_Delays.max;

    if (s_Delays.min != s_DelayMin || s_Delays.max != s_DelayMax)
        Log("settings: backup_guard_delay_max {} is below backup_guard_delay_min {}; using {} / {}", s_DelayMax,
            s_DelayMin, s_Delays.min, s_Delays.max);

    ReadBool(p_Mod, "backup_guard_notice", s_Defaults.backupGuardNotice, p_Config.backupGuardNotice);
    Log("config: footsteps_investigate {}, footsteps_investigate_chance {}%, backup_guard {} ({}-{} s after the "
        "takedown, chance {}%, notice {})",
        p_Config.footstepsInvestigate, p_Config.footstepsInvestigateChance, p_Config.backupGuard, s_Delays.min,
        s_Delays.max, p_Config.backupGuardChance, p_Config.backupGuardNotice);
}
