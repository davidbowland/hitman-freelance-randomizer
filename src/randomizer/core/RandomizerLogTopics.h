#pragma once

// The log topics (LogTopics.h) only the randomizer's features write to. RandomizerSettings.cpp lists all of the
// Randomizer's.
//
// Lines without a topic: the load fault recorder's and the target watch's few "target picks (game):", "target pool
// (mod):" and "target down" lines (randomizer/mod/TargetWatch.h) are always written; footsteps_investigate and
// backup_guard log whenever they run; and so do four probes in Advanced > Testing tools (groups::Testing, off by
// default): the NPC movement recorder, probe_roles ("Record NPC movement (for mapping new variants)":
// randomizer/mod/RolesProbe.h, with the variant and crate spot lines), the effective-value check
// (probe_effective_values), the blend start probe (probe_blend_start) and the spawn probe (probe_hero_spawn).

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
