#pragma once

// The roll of one difficulty value: a multiplier drawn from the seed, the scene and the parameter. For the footstep
// ranges (Footsteps.h) and the Randomizer's AI and sensor dials (randomizer/core/Dials.h, SensorDials.h).

#include <cstdint>
#include <string>
#include <string_view>

namespace fr {

struct RollConfig {
    double sigma = 0.35;   // spread in log space
    double lean = 0.5;     // harder skew, in standard deviations
    double clampMin = 0.4; // multiplier bounds (relative to base)
    double clampMax = 3.0;
};

// Returns cfg with invalid fields replaced by def's: sigma (non-finite or
// negative) and lean (non-finite) each fall back alone; the clamps fall back as
// a pair if either is non-finite or <= 0, or clampMin > clampMax. The mod
// passes its settings' defaults as def.
RollConfig SanitizeRollConfig(RollConfig cfg, const RollConfig& def = {});

// Draws per roll before giving up and keeping the default (x1).
constexpr int kMaxRollAttempts = 8;

struct RollResult {
    double multiplier; // within [clampMin, clampMax], or exactly 1.0 when fellBack
    int attempts;      // draws used: 1 = first draw accepted; kMaxRollAttempts when fellBack
    bool fellBack;     // no draw was in range; the loaded value is kept
};

// Multiplier for (seed, scene, param). Draws until one lands in
// [clampMin, clampMax] (out-of-range draws are re-rolled, not clamped), up to
// kMaxRollAttempts, then falls back to 1.0.
// The scene's case does not matter.
RollResult RollMultiplier(int32_t seed, std::string_view scene, int32_t param, int8_t dir, const RollConfig& cfg);

// The same draws from a given first-draw hash, for dials keyed outside the
// EDifficultyParameter space (the sensor dials hash their own feature name).
RollResult RollFromHash(uint64_t first, int8_t dir, const RollConfig& cfg);

// Log/overlay note for a roll: empty, "re-rolled N time(s)" (N = attempts - 1; ASCII so the overlay font can always
// draw it), or "no valid roll, kept default".
std::string RollNote(const RollResult& roll);

} // namespace fr
