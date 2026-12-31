#pragma once

// The timed objectives' settings, read from the ini as FootstepConfigLoad.h reads the footsteps'. Game thread.

#include "TimedLimits.h"

class FreelancerMod;

// The timed_* keys of TimedRows the built mod has, a missing one written with its default, clamped
// (fr::ReadTimedSettings) and logged. A key it doesn't have is neither read nor written and keeps its default.
fr::TimedSettings LoadTimedConfig(FreelancerMod& p_Mod);
