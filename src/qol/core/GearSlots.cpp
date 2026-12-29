#include "GearSlots.h"
#include "Rng.h"

#include <algorithm>
#include <cmath>

namespace fr {

int32_t ClampGearSlots(int32_t slots) {
    return std::clamp(slots, kGearSlotsMin, kGearSlotsMax);
}

GearSlotRange ClampGearSlotRange(int32_t min, int32_t max) {
    GearSlotRange r;
    r.min = ClampGearSlots(min);
    r.max = std::max(ClampGearSlots(max), r.min);
    return r;
}

int32_t GearSlotsForSeed(int32_t seed, GearSlotRange range) {
    // No scene: the number belongs to the campaign, not to a mission.
    const double u = UniformFromHash(DialHash(seed, "", "gear_slots", int32_t {0}));
    return range.min + static_cast<int32_t>(std::floor(u * (range.max - range.min + 1)));
}

} // namespace fr
