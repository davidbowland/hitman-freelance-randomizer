#pragma once

// The footsteps' settings, read from the ini as GuardConfig.h reads the investigation engine's. Game thread.

#include "Footsteps.h"

class FreelancerMod;

// footsteps, its gaits and ranges, and its roll; sanitized (fr::SanitizeFootstepConfig). fr::FootstepConfig::vary has
// no key: it is the caller's.
void LoadFootstepConfig(FreelancerMod& p_Mod, fr::FootstepConfig& p_Config);
