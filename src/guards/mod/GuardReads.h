#pragma once

// A setting read for a feature that several mods have: only a key the built mod has (fr::FindSetting) is read or
// written; without it p_Out keeps the caller's value. Game thread.

#include "FreelancerMod.h"
#include "ModSettings.h"

#include <string_view>

inline void ReadBool(FreelancerMod& p_Mod, std::string_view p_Key, bool p_Default, bool& p_Out) {
    if (fr::FindSetting(p_Key))
        p_Out = p_Mod.LoadBool(p_Key, p_Default);
}
