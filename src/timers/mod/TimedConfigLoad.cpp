#include "TimedConfigLoad.h"

#include "FreelancerMod.h"
#include "ModLog.h"
#include "ModSettings.h"
#include "OptionalSettingRead.h"
#include "TimersSettings.h"

#include <cstdint>
#include <map>
#include <string>

fr::TimedSettings LoadTimedConfig(FreelancerMod& p_Mod) {
    std::map<std::string, std::string> s_Texts;

    for (const fr::SettingInfo& s_Info : fr::TimedRows()) {
        std::string& s_Text = s_Texts[std::string(s_Info.key)];

        if (s_Info.type == fr::SettingType::Bool) {
            const bool s_Default = fr::SettingBoolOr(s_Info, s_Info.def);
            bool s_On = s_Default;
            ReadBool(p_Mod, s_Info.key, s_Default, s_On);
            s_Text = fr::SettingText(s_On);
        }
        else {
            const int32_t s_Default = fr::ParseSettingInt(s_Info.def).value_or(0);
            int32_t s_Value = s_Default;
            ReadInt(p_Mod, s_Info.key, s_Default, s_Value);
            s_Text = fr::SettingText(s_Value);
        }
    }

    const fr::TimedSettings s_Timed = fr::ReadTimedSettings(s_Texts);

    // Both of Time Trial's times were 0. Saved, so the menu shows the time used.
    if (const std::string s_PerTarget = fr::SettingText(s_Timed.trialPerTarget);
        s_PerTarget != s_Texts["timed_trial_per_target"]) {
        Log("settings: timed_trial_base and timed_trial_per_target are both 0; using and saving "
            "timed_trial_per_target = {}",
            s_PerTarget);
        p_Mod.SetSetting(FreelancerMod::kSettings, "timed_trial_per_target", s_PerTarget);
    }

    Log("config: timed_objectives {}, timed_trial_base {}, timed_trial_per_target {}, timed_get_disguises {}, "
        "timed_hide_and_seek {}, timed_silent_takedown {}, timed_pacify_suspects {}, timed_pace {}, "
        "timed_pace_percent {}%",
        s_Timed.on, fr::FormatClock(s_Timed.trialBase), fr::FormatClock(s_Timed.trialPerTarget),
        fr::FormatClock(s_Timed.getDisguises), fr::FormatClock(s_Timed.hideAndSeek),
        fr::FormatClock(s_Timed.silentTakedown), fr::FormatClock(s_Timed.pacifySuspects), s_Timed.pace,
        s_Timed.pacePercent);
    return s_Timed;
}
