#pragma once

// The Randomizer's change to each timed objective's limit (setting timed_random).

#include <cstdint>
#include <string_view>

namespace fr {

struct TimedRandom {
    bool on = true;  // timed_random
    int amount = 30; // timed_random_seconds: the most a limit gains or loses
};

// Whole seconds from -amount to +amount, each equally likely; the same for the same mission, so a restart keeps it.
// mission: its scene (any case), or its contract id when the scene isn't known. objective: TimedObjective::number.
int RollTimedOffset(int32_t seed, std::string_view mission, int objective, int amount);

} // namespace fr
