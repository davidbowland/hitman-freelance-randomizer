#include "TimedRoll.h"

#include "Rng.h"

namespace fr {

int RollTimedOffset(int32_t seed, std::string_view mission, int objective, int amount) {
    if (amount <= 0)
        return 0;

    const double u = UniformFromHash(DialHash(seed, mission, "timed", static_cast<int32_t>(objective)));
    return static_cast<int>(u * (2.0 * amount + 1.0)) - amount; // u is below 1, so never past +amount
}

} // namespace fr
