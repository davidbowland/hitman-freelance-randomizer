#include "DialRoll.h"

#include "Rng.h"

#include <cmath>
#include <string>

namespace fr {

RollConfig SanitizeRollConfig(RollConfig cfg, const RollConfig& def) {
    if (!std::isfinite(cfg.sigma) || cfg.sigma < 0.0)
        cfg.sigma = def.sigma;
    if (!std::isfinite(cfg.lean))
        cfg.lean = def.lean;
    if (!std::isfinite(cfg.clampMin) || !std::isfinite(cfg.clampMax) || cfg.clampMin <= 0.0 || cfg.clampMax <= 0.0 ||
        cfg.clampMin > cfg.clampMax) {
        cfg.clampMin = def.clampMin;
        cfg.clampMax = def.clampMax;
    }
    return cfg;
}

RollResult RollMultiplier(int32_t seed, std::string_view scene, int32_t param, int8_t dir, const RollConfig& cfg) {
    return RollFromHash(DialHash(seed, scene, "ai", param), dir, cfg);
}

RollResult RollFromHash(uint64_t first, int8_t dir, const RollConfig& cfg) {
    for (int k = 0; k < kMaxRollAttempts; ++k) {
        uint64_t h = first;
        if (k > 0) {
            uint64_t st = first ^ (static_cast<uint64_t>(k) * 0x9E3779B97F4A7C15ull);
            h = SplitMix64(st);
        }
        const double m = std::exp(cfg.sigma * NormalFromHash(h) + dir * cfg.lean * cfg.sigma);
        // Bounds apply to the multiplier, not the value, so a negative base
        // never inverts them. A NaN draw is never in range.
        if (m >= cfg.clampMin && m <= cfg.clampMax)
            return {m, k + 1, false};
    }
    return {1.0, kMaxRollAttempts, true};
}

std::string RollNote(const RollResult& roll) {
    if (roll.fellBack)
        return "no valid roll, kept default";
    if (roll.attempts > 1)
        return "re-rolled " + std::to_string(roll.attempts - 1) + (roll.attempts == 2 ? " time" : " times");
    return {};
}

} // namespace fr
