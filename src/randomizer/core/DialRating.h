#pragma once

// How far a rolled AI dial went, and which way it pushes the mission: the overlay's words and order for it.

#include "Dials.h"

#include <cstdint>
#include <string>

namespace fr {

// Overlay rating of a written multiplier (relative to the loaded value),
// measured in log space as the fraction of the way from x1 to the clamp on
// that side: ln(m) / ln(clampMax) above x1, ln(m) / ln(clampMin) below.
constexpr double kNotableReach = 0.25; // at or beyond: notable (x1.32 / x0.80 with clamps 0.4..3.0)
constexpr double kExtremeReach = 0.75; // at or beyond: extreme (x2.28 / x0.50 with clamps 0.4..3.0)

// Multiplier thresholds for a roll config's (sanitized) clamps: at or above a
// High, or at or below a Low, rates that level. A clamp of x1 or nearer makes
// every change on that side extreme.
struct DialBands {
    double notableHigh;
    double notableLow;
    double extremeHigh;
    double extremeLow;
};
DialBands BandsFor(const RollConfig& cfg);

enum class DialLevel { Normal, Notable, Extreme };
// Which way the change pushes the mission; Neutral for symmetric dials (dir 0),
// params not in the table, and exactly x1.
enum class DialSide { Neutral, Harder, Easier };

struct DialRating {
    DialLevel level;
    DialSide side;
    double reach; // ln(m) over the log of the clamp on that side, >= 0; infinity when there is no room
                  // on that side or the multiplier is non-finite or non-positive
};

// A non-finite or non-positive multiplier rates Extreme and Neutral. Exactly
// x1 is Normal whatever the clamps.
DialRating RateMultiplier(double multiplier, int8_t dir, const RollConfig& cfg);
// RateMultiplier with the table's dir for param (0 when not in the table).
DialRating RateDial(int32_t param, double multiplier, const RollConfig& cfg);
// Plain words for the overlay's Effect column and the logs: "" (Normal),
// "Harder" / "Easier" (Notable), "Much harder" / "Much easier" (Extreme), or
// "Change" / "Big change" when the side is not known.
std::string DialMarker(const DialRating& rating);
// Strict ordering for the overlay's "Biggest first": higher level first, then harder before
// neutral before easier, then larger reach.
bool WilderFirst(const DialRating& a, const DialRating& b);
// Where the rating's Effect word sorts with "Biggest first" off: 0 "Much harder", 1 "Harder",
// 2 "Big change", 3 "Change", 4 no word (Normal, any side), 5 "Easier", 6 "Much easier".
int EffectRank(const DialRating& rating);
// Strict ordering by EffectRank: much harder first, much easier last; reach is ignored.
bool HarderFirst(const DialRating& a, const DialRating& b);

} // namespace fr
