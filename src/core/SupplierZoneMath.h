#pragma once

// supplier_small_zone: each supplier helper's private volume (the box a
// supplier won't deal while someone stands in) fitted to one target size,
// never bigger along any of its axes, its bottom face kept:
// - the box axis nearest world up (UpRow) gets the target height;
// - the target's long side goes along the box's longer floor axis, its short
//   side along the shorter one (a tie: the lower index gets the long side);
// - each axis is new = min(target, original);
// - the center moves down along the up axis by (old height - new height) / 2.
// The engine side is src/mod/SupplierZone.h.

#include "GameIds.h" // kSupplierPackageTblu, the supplier helper the engine side walks
#include "SpatialMath.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace fr {

struct SupplierZoneTarget {
    double longSide, shortSide, height; // m
};

// Marrakesh Supplier01's box (00048E86C447E109.TEMP entity #81, m_vGlobalSize as float32 read into a double): the
// smallest one in use, by volume and by floor area.
inline constexpr SupplierZoneTarget kSupplierZoneTarget {10.975299835205078, 2.869149923324585, 1.556339979171753};

// How far below the target's volume a box must be to count as smaller than it (0.5%): float rounding and a
// hand-entered target never make the target's own box "smaller".
inline constexpr double kSupplierZoneSmallerMargin = 0.005;

struct SupplierZoneFit {
    CrateBox box {};      // the new world transform (axes as before, center lowered) and m_vGlobalSize
    bool changed = false; // differs from the original by more than 1 mm on any axis
    bool tilted = false;  // no box axis within 0.9 of world up (|z| of the UpRow axis < 0.9); fitted anyway
};

// Empty when the box can't be fitted: a size NaN, infinite or <= 0, or UpRow empty (NaN or zero rotation).
std::optional<SupplierZoneFit> FitSupplierZone(const CrateBox& p_Box,
                                               const SupplierZoneTarget& p_Target = kSupplierZoneTarget);

// Whether a world point is inside a box (full size p_Box.size centered on p_Box.world.at, along its axes).
bool InSupplierBox(const WorldPoint& p_Point, const CrateBox& p_Box);

// The smaller of two boxes by volume, ties by floor area (x times y; for the "smallest seen" line).
bool SmallerSupplierBox(const std::array<double, 3>& a, const std::array<double, 3>& b);

// Whether a box's volume is below the target's by more than kSupplierZoneSmallerMargin (then the target is stale).
bool SmallerThanSupplierZoneTarget(const std::array<double, 3>& p_Size,
                                   const SupplierZoneTarget& p_Target = kSupplierZoneTarget);

// "10.98 x 2.87 x 1.56 m".
std::string DescribeSupplierBox(const std::array<double, 3>& p_Size);

// A box's original and the size and transform the mod wrote, kept per box for the session.
struct SupplierZoneMemory {
    CrateBox original;
    CrateBox written;
};

// What to do with a box at a load, from the box as it reads now and its
// memory (same: SameTransform and every size within 1 mm):
// - no memory: on Fit, off Skip;
// - now is the written box: on AlreadyResized, off Restore;
// - now is the original (a fresh brick): on Fit (the memory replaced), off Forget (dropped silently);
// - otherwise Foreign: something else wrote it; left alone, the memory dropped.
enum class SupplierZoneStep : uint8_t { Fit, AlreadyResized, Restore, Foreign, Forget, Skip };

SupplierZoneStep NextSupplierZoneStep(bool p_On, const CrateBox& p_Now,
                                      const std::optional<SupplierZoneMemory>& p_Memory);

} // namespace fr
