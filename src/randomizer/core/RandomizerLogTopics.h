#pragma once

// The log topics (LogTopics.h) only the randomizer's features write to. RandomizerSettings.cpp lists all of the
// Randomizer's.

#include "LogTopics.h"

namespace fr {

namespace topics {

// The common objective shuffle.
inline constinit LogTopic CommonObjectives {"log_common_objectives"};
// Variant picks, loading, Diana's briefing.
inline constinit LogTopic MapVariants {"log_map_variants"};
// Where safes can appear.
inline constinit LogTopic SafeSpots {"log_safe_spots"};
// The door lock swap (its plan, why nothing moves).
inline constinit LogTopic DoorLocks {"log_door_locks"};
// Target pool, enforcer and guard weapon swaps.
inline constinit LogTopic Targets {"log_targets"};

} // namespace topics

} // namespace fr
