#pragma once

// The investigation engine's settings, read from the ini through FreelancerMod's loaders (a missing key gets its
// default written, an invalid value is logged and replaced). Only keys the built mod has (fr::FindSetting) are read or
// written; a field whose key it doesn't have keeps the value the caller gave it. Game thread.

#include "Investigations.h"

class FreelancerMod;

// footsteps_investigate (a heard footstep may draw a real investigation, with footsteps_investigate_chance per hearing)
// and backup_guard (backup_guard_chance per backup, its delays and its notice); InvestigationFeatures.h.
void LoadInvestigationConfig(FreelancerMod& p_Mod, fr::InvestigationConfig& p_Config);
