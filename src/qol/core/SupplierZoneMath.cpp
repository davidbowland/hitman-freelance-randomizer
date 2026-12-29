#include "SupplierZoneMath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fr {

namespace {

constexpr double kSameSizeMeters = 0.001;
constexpr double kTiltedUp = 0.9;

// Box axis p_Row, scaled to length 1 (empty for a zero or NaN row).
std::optional<std::array<double, 3>> UnitRow(const WorldAxes& p_Axes, size_t p_Row) {
    const std::array<double, 3> s_Row {p_Axes[3 * p_Row], p_Axes[3 * p_Row + 1], p_Axes[3 * p_Row + 2]};
    const double s_Length = std::sqrt(s_Row[0] * s_Row[0] + s_Row[1] * s_Row[1] + s_Row[2] * s_Row[2]);

    if (!std::isfinite(s_Length) || s_Length < 1e-4)
        return std::nullopt;

    return std::array<double, 3> {s_Row[0] / s_Length, s_Row[1] / s_Length, s_Row[2] / s_Length};
}

bool SameSize(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    for (size_t k = 0; k < 3; ++k) {
        if (!(std::fabs(a[k] - b[k]) <= kSameSizeMeters))
            return false;
    }

    return true;
}

bool SameBox(const CrateBox& a, const CrateBox& b) {
    return SameTransform(a.world, b.world) && SameSize(a.size, b.size);
}

} // namespace

std::optional<SupplierZoneFit> FitSupplierZone(const CrateBox& p_Box, const SupplierZoneTarget& p_Target) {
    for (const double s_Side : p_Box.size) {
        if (!std::isfinite(s_Side) || s_Side <= 0.0)
            return std::nullopt;
    }

    const std::optional<size_t> s_UpRow = UpRow(p_Box.world.axes);

    if (!s_UpRow)
        return std::nullopt;

    const size_t s_Up = *s_UpRow;
    const std::optional<std::array<double, 3>> s_UpAxis = UnitRow(p_Box.world.axes, s_Up);

    if (!s_UpAxis)
        return std::nullopt;

    // The floor axes, lower index first; the longer gets the long side (a tie: the lower index).
    const size_t s_First = s_Up == 0 ? 1 : 0;
    const size_t s_Second = s_Up == 2 ? 1 : 2;
    const bool s_FirstLong = p_Box.size[s_First] >= p_Box.size[s_Second];
    const size_t s_Long = s_FirstLong ? s_First : s_Second;
    const size_t s_Short = s_FirstLong ? s_Second : s_First;

    SupplierZoneFit s_Fit;
    s_Fit.box = p_Box;
    s_Fit.box.size[s_Up] = std::min(p_Target.height, p_Box.size[s_Up]);
    s_Fit.box.size[s_Long] = std::min(p_Target.longSide, p_Box.size[s_Long]);
    s_Fit.box.size[s_Short] = std::min(p_Target.shortSide, p_Box.size[s_Short]);

    // Down by half the height lost, along the up axis signed so z goes down.
    const double s_Drop = (p_Box.size[s_Up] - s_Fit.box.size[s_Up]) / 2.0;
    const double s_Sign = (*s_UpAxis)[2] >= 0.0 ? -1.0 : 1.0;

    for (size_t c = 0; c < 3; ++c)
        s_Fit.box.world.at[c] = static_cast<float>(p_Box.world.at[c] + s_Sign * s_Drop * (*s_UpAxis)[c]);

    s_Fit.changed = !SameSize(s_Fit.box.size, p_Box.size);
    s_Fit.tilted = std::fabs((*s_UpAxis)[2]) < kTiltedUp;
    return s_Fit;
}

bool InSupplierBox(const WorldPoint& p_Point, const CrateBox& p_Box) {
    const std::array<double, 3> s_Offset {p_Point[0] - p_Box.world.at[0], p_Point[1] - p_Box.world.at[1],
                                          p_Point[2] - p_Box.world.at[2]};

    for (size_t k = 0; k < 3; ++k) {
        const std::optional<std::array<double, 3>> s_Axis = UnitRow(p_Box.world.axes, k);

        if (!s_Axis)
            return false;

        const double s_Along = s_Offset[0] * (*s_Axis)[0] + s_Offset[1] * (*s_Axis)[1] + s_Offset[2] * (*s_Axis)[2];

        if (!(std::fabs(s_Along) <= p_Box.size[k] / 2.0))
            return false;
    }

    return true;
}

bool SmallerSupplierBox(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    const double s_VolumeA = a[0] * a[1] * a[2];
    const double s_VolumeB = b[0] * b[1] * b[2];

    if (std::fabs(s_VolumeA - s_VolumeB) > 1e-9)
        return s_VolumeA < s_VolumeB;

    return a[0] * a[1] < b[0] * b[1];
}

bool SmallerThanSupplierZoneTarget(const std::array<double, 3>& p_Size, const SupplierZoneTarget& p_Target) {
    const double s_Volume = p_Size[0] * p_Size[1] * p_Size[2];
    const double s_Target = p_Target.longSide * p_Target.shortSide * p_Target.height;
    return s_Volume < s_Target * (1.0 - kSupplierZoneSmallerMargin);
}

std::string DescribeSupplierBox(const std::array<double, 3>& p_Size) {
    char s_Buf[96];
    std::snprintf(s_Buf, sizeof(s_Buf), "%.2f x %.2f x %.2f m", p_Size[0], p_Size[1], p_Size[2]);
    return s_Buf;
}

SupplierZoneStep NextSupplierZoneStep(bool p_On, const CrateBox& p_Now,
                                      const std::optional<SupplierZoneMemory>& p_Memory) {
    if (!p_Memory)
        return p_On ? SupplierZoneStep::Fit : SupplierZoneStep::Skip;

    if (SameBox(p_Now, p_Memory->written))
        return p_On ? SupplierZoneStep::AlreadyResized : SupplierZoneStep::Restore;

    if (SameBox(p_Now, p_Memory->original))
        return p_On ? SupplierZoneStep::Fit : SupplierZoneStep::Forget;

    return SupplierZoneStep::Foreign;
}

} // namespace fr
