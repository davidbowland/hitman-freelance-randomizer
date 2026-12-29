#include "DialRating.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace fr {

DialBands BandsFor(const RollConfig& cfg) {
    const RollConfig safe = SanitizeRollConfig(cfg);
    // No room on a side (clamp at or past x1): the bands sit at x1, so any change there is extreme.
    const double hi = std::max(std::log(safe.clampMax), 0.0);
    const double lo = std::min(std::log(safe.clampMin), 0.0);
    return {std::exp(kNotableReach * hi), std::exp(kNotableReach * lo), std::exp(kExtremeReach * hi),
            std::exp(kExtremeReach * lo)};
}

DialRating RateMultiplier(double multiplier, int8_t dir, const RollConfig& cfg) {
    constexpr double kInf = std::numeric_limits<double>::infinity();
    if (!std::isfinite(multiplier) || multiplier <= 0.0)
        return {DialLevel::Extreme, DialSide::Neutral, kInf};
    if (multiplier == 1.0)
        return {DialLevel::Normal, DialSide::Neutral, 0.0};

    const RollConfig safe = SanitizeRollConfig(cfg);
    const DialBands bands = BandsFor(safe);
    const bool up = multiplier > 1.0;

    DialLevel level = DialLevel::Normal;
    if (up ? multiplier >= bands.extremeHigh : multiplier <= bands.extremeLow)
        level = DialLevel::Extreme;
    else if (up ? multiplier >= bands.notableHigh : multiplier <= bands.notableLow)
        level = DialLevel::Notable;

    DialSide side = DialSide::Neutral;
    if (dir != 0)
        side = up == (dir > 0) ? DialSide::Harder : DialSide::Easier;

    const double room = up ? std::log(safe.clampMax) : -std::log(safe.clampMin);
    const double reach = room > 0.0 ? std::abs(std::log(multiplier)) / room : kInf;
    return {level, side, reach};
}

DialRating RateDial(int32_t param, double multiplier, const RollConfig& cfg) {
    const DialSpec* dial = FindDial(param);
    return RateMultiplier(multiplier, dial ? dial->dir : 0, cfg);
}

std::string DialMarker(const DialRating& rating) {
    if (rating.level == DialLevel::Normal)
        return {};
    const bool extreme = rating.level == DialLevel::Extreme;
    switch (rating.side) {
        case DialSide::Harder: return extreme ? "Much harder" : "Harder";
        case DialSide::Easier: return extreme ? "Much easier" : "Easier";
        case DialSide::Neutral: break;
    }
    return extreme ? "Big change" : "Change";
}

bool WilderFirst(const DialRating& a, const DialRating& b) {
    const auto sideRank = [](DialSide side) {
        switch (side) {
            case DialSide::Harder: return 0;
            case DialSide::Neutral: return 1;
            case DialSide::Easier: return 2;
        }
        return 1;
    };
    if (a.level != b.level)
        return a.level > b.level;
    if (a.side != b.side)
        return sideRank(a.side) < sideRank(b.side);
    return a.reach > b.reach;
}

int EffectRank(const DialRating& rating) {
    if (rating.level == DialLevel::Normal)
        return 4;
    const bool extreme = rating.level == DialLevel::Extreme;
    switch (rating.side) {
        case DialSide::Harder: return extreme ? 0 : 1;
        case DialSide::Easier: return extreme ? 6 : 5;
        case DialSide::Neutral: break;
    }
    return extreme ? 2 : 3;
}

bool HarderFirst(const DialRating& a, const DialRating& b) {
    return EffectRank(a) < EffectRank(b);
}

} // namespace fr
