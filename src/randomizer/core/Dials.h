#pragma once

// The AI dials: which difficulty parameters the Randomizer rolls, and which way each is harder. The roll itself is in
// footsteps/core/DialRoll.h, which Loud Footsteps has too.

#include "DialRoll.h"

#include <cstdint>
#include <set>
#include <string_view>

namespace fr {

// One rollable difficulty parameter and its harder direction:
// +1 = larger is harder, -1 = smaller is harder, 0 = symmetric variety.
struct DialSpec {
    int32_t param;
    int8_t dir;
};

const DialSpec* FindDial(int32_t param);

enum class SkipReason { None, NotInTable, Off, ZeroBase };

struct DialDecision {
    bool apply;
    SkipReason reason;
    double multiplier;
    float value;
    int attempts = 0;      // see RollResult; 0 when skipped
    bool fellBack = false; // see RollResult
};

DialDecision DecideDial(int32_t seed, std::string_view scene, int32_t param, float base, const RollConfig& cfg,
                        const std::set<int32_t>& off);

} // namespace fr
