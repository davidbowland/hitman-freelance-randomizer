#pragma once

#include <cstdint>

namespace fr {

// Where a mission's seed came from. The Randomizer resolves a campaign's (randomizer/core/CampaignSeed.h).
//
// Fallback: no source held a non-zero seed; rolls use seed 0.
// Drawn: not a campaign's seed, a random one drawn for this mission.
enum class SeedSource { Live, Generated, Persisted, Fallback, Drawn };

struct SeedResolution {
    SeedSource source;
    int32_t seed; // 0 when source is Fallback
};

const char* SeedSourceName(SeedSource source);

} // namespace fr
