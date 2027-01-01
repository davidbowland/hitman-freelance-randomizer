#pragma once

// The timed objectives' settings at a config load. Game thread.

class FreelancerMod;

// Writes the missing timed_* keys of TimedRows the built mod has, with their defaults, and logs the settings as
// fr::ReadTimedSettings clamps them. When both of Time Trial's times are 0, saves the time per target used instead. A key
// the mod doesn't have is neither read nor written. Nothing is kept: TimedObjectives reads the menu's values at each
// fetch.
void LoadTimedConfig(FreelancerMod& p_Mod);
