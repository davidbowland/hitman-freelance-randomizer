#pragma once

// Gear slots: the pure part. How many gear slots the safehouse gives the player: Essentials' flat number (gear_slots)
// and the Randomizer's draw per campaign (random_gear_slots, random_gear_slots_min, random_gear_slots_max). By default
// Essentials sets none, so the game's own number stays, and the Randomizer draws one.

#include <cstdint>

namespace fr {

inline constexpr int32_t kGearSlotsMin = 5;
inline constexpr int32_t kGearSlotsMax = 30;
inline constexpr int32_t kGearSlotsGameOwn = 15;       // gear_slots: leaves the game's own number alone (the default)
inline constexpr int32_t kDefaultGearSlotsFewest = 12; // random_gear_slots_min
inline constexpr int32_t kDefaultGearSlotsMost = 18;   // random_gear_slots_max

// Clamped to kGearSlotsMin..kGearSlotsMax.
int32_t ClampGearSlots(int32_t slots);

// The numbers a campaign draws from, both ends included.
struct GearSlotRange {
    int32_t min = kDefaultGearSlotsFewest;
    int32_t max = kDefaultGearSlotsMost;
};

// Each end clamped (ClampGearSlots); max raised to min when below it.
GearSlotRange ClampGearSlotRange(int32_t min, int32_t max);

// A campaign's number: even odds for every number in range (one ClampGearSlotRange gave). The same seed and range give
// the same number.
int32_t GearSlotsForSeed(int32_t seed, GearSlotRange range);

} // namespace fr
