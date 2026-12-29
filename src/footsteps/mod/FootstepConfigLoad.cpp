#include "FootstepConfigLoad.h"

#include "FreelancerMod.h"
#include "ModLog.h"
#include "ModSettings.h"
#include "OptionalSettingRead.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace {

void ReadDouble(FreelancerMod& p_Mod, std::string_view p_Key, double p_Default, double& p_Out) {
    if (fr::FindSetting(p_Key))
        p_Out = p_Mod.LoadDouble(p_Key, p_Default);
}

} // namespace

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
    std::string s_Gaits;

    for (size_t i = 0; i < fr::kFootstepGaits; ++i) {
        const std::string_view s_Key = fr::FootstepGaits()[i].key;
        s_Gaits += fmt::format("{}{} {} ({} m)", s_Gaits.empty() ? "" : ", ", s_Key, p_Config.enabled[i] ? "on" : "off",
                               p_Config.range[i]);
    }

    Log("config: footsteps {}: {}; {}", p_Config.on, s_Gaits,
        p_Config.vary ? fmt::format("roll sigma {} lean {} min {} max {}", s_Roll.sigma, s_Roll.lean, s_Roll.clampMin,
                                    s_Roll.clampMax)
                      : std::string("the same in every mission"));
}
