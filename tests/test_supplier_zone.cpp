#include "doctest.h"

#include "SupplierZoneMath.h"

#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

namespace {

constexpr double kYawed = 0.6435; // cos 0.8, sin 0.6
constexpr double kLong = fr::kSupplierZoneTarget.longSide;
constexpr double kShort = fr::kSupplierZoneTarget.shortSide;
constexpr double kHeight = fr::kSupplierZoneTarget.height;

// Marrakesh Supplier01's m_vGlobalSize as the game holds it (float32), read into doubles.
constexpr std::array<double, 3> kMarrakeshSupplier01 {static_cast<double>(10.9753F), static_cast<double>(2.86915F),
                                                      static_cast<double>(1.55634F)};

// A box turned about world up by p_Yaw (rad), centered on p_Center.
fr::CrateBox Box(std::array<double, 3> p_Size, double p_Yaw, std::array<float, 3> p_Center = {}) {
    const auto c = static_cast<float>(std::cos(p_Yaw));
    const auto s = static_cast<float>(std::sin(p_Yaw));
    fr::CrateBox s_Box;
    s_Box.world.axes = {c, s, 0, -s, c, 0, 0, 0, 1};
    s_Box.world.at = p_Center;
    s_Box.size = p_Size;
    return s_Box;
}

void CheckSize(const fr::CrateBox& p_Box, std::array<double, 3> p_Want) {
    for (size_t k = 0; k < 3; ++k) {
        CAPTURE(k);
        CHECK(p_Box.size[k] == doctest::Approx(p_Want[k]).epsilon(1e-9));
    }
}

// The box's extent along world x, y and z.
std::array<double, 3> WorldExtent(const fr::CrateBox& p_Box) {
    std::array<double, 3> s_Out {};

    for (size_t c = 0; c < 3; ++c) {
        for (size_t k = 0; k < 3; ++k)
            s_Out[c] += p_Box.size[k] * std::fabs(p_Box.world.axes[3 * k + c]);
    }

    return s_Out;
}

double BottomZ(const fr::CrateBox& p_Box) {
    const size_t s_Up = *fr::UpRow(p_Box.world.axes);
    return p_Box.world.at[2] - p_Box.size[s_Up] / 2.0 * std::fabs(p_Box.world.axes[3 * s_Up + 2]);
}

} // namespace

TEST_CASE("supplier zone: Sapienza garage") {
    const fr::CrateBox s_Box = Box({5.93, 17.87, 3.04}, kYawed, {10.0f, -4.0f, 1.52f});
    const std::optional<fr::SupplierZoneFit> s_Fit = fr::FitSupplierZone(s_Box);
    REQUIRE(s_Fit);
    CheckSize(s_Fit->box, {kShort, kLong, kHeight});
    CHECK(s_Fit->box.world.at[2] == doctest::Approx(1.52 - (3.04 - kHeight) / 2).epsilon(1e-3));
    CHECK(s_Fit->box.world.at[0] == doctest::Approx(10.0));
    CHECK(s_Fit->box.world.at[1] == doctest::Approx(-4.0));
    CHECK(s_Fit->box.world.axes == s_Box.world.axes);
    CHECK(s_Fit->changed);
    CHECK_FALSE(s_Fit->tilted);
}

TEST_CASE("supplier zone: Sapienza #44") {
    const std::optional<fr::SupplierZoneFit> s_Fit = fr::FitSupplierZone(Box({7.44, 16.82, 3.04}, kYawed));
    REQUIRE(s_Fit);
    CheckSize(s_Fit->box, {kShort, kLong, kHeight});
}

TEST_CASE("supplier zone: Marrakesh Supplier01 is the target") {
    const std::optional<fr::SupplierZoneFit> s_Fit = fr::FitSupplierZone(Box(kMarrakeshSupplier01, kYawed));
    REQUIRE(s_Fit);
    CheckSize(s_Fit->box, kMarrakeshSupplier01);
    CHECK_FALSE(s_Fit->changed);
}

TEST_CASE("supplier zone: Marrakesh Supplier01 is not smaller than the target") {
    CHECK_FALSE(fr::SmallerThanSupplierZoneTarget(kMarrakeshSupplier01));
    // The rounded sizes the log prints are not smaller either (a hair bigger).
    CHECK_FALSE(fr::SmallerThanSupplierZoneTarget({10.98, 2.87, 1.56}));
    // Within the 0.5% margin: not smaller; past it: smaller.
    CHECK_FALSE(fr::SmallerThanSupplierZoneTarget({kLong * 0.996, kShort, kHeight}));
    CHECK(fr::SmallerThanSupplierZoneTarget({kLong * 0.99, kShort, kHeight}));
    CHECK(fr::SmallerThanSupplierZoneTarget({6.59, 6.76, 1.0}));
    CHECK_FALSE(fr::SmallerThanSupplierZoneTarget({5.93, 17.87, 3.04}));
}

TEST_CASE("supplier zone: Marrakesh #167 keeps its long side") {
    const std::optional<fr::SupplierZoneFit> s_Fit = fr::FitSupplierZone(Box({6.59, 6.76, 3.19}, kYawed));
    REQUIRE(s_Fit);
    CheckSize(s_Fit->box, {kShort, 6.76, kHeight});
}

TEST_CASE("supplier zone: Hokkaido #191") {
    const std::optional<fr::SupplierZoneFit> s_Fit = fr::FitSupplierZone(Box({9.50, 4.29, 3.79}, kYawed));
    REQUIRE(s_Fit);
    CheckSize(s_Fit->box, {9.50, kShort, kHeight});
}

TEST_CASE("supplier zone: long side follows the box's own longer floor axis") {
    const std::optional<fr::SupplierZoneFit> s_AlongY = fr::FitSupplierZone(Box({5.93, 17.87, 3.04}, 0.0));
    const std::optional<fr::SupplierZoneFit> s_AlongX =
        fr::FitSupplierZone(Box({17.87, 5.93, 3.04}, std::numbers::pi / 2));
    REQUIRE(s_AlongY);
    REQUIRE(s_AlongX);
    const std::array<double, 3> a = WorldExtent(s_AlongY->box);
    const std::array<double, 3> b = WorldExtent(s_AlongX->box);

    for (size_t c = 0; c < 3; ++c) {
        CAPTURE(c);
        CHECK(a[c] == doctest::Approx(b[c]).epsilon(1e-3));
    }

    CHECK(a[1] == doctest::Approx(kLong).epsilon(1e-3));
}

TEST_CASE("supplier zone: the fitted zone is never bigger than the box on any side") {
    const std::array<double, 6> s_Sides {0.5, 2, 3, 8, 12, 20};

    for (const double x : s_Sides) {
        for (const double y : s_Sides) {
            for (const double z : s_Sides) {
                for (const double s_Yaw : {0.0, kYawed, 1.2}) {
                    const fr::CrateBox s_Box = Box({x, y, z}, s_Yaw, {1.0f, 2.0f, 3.0f});
                    const std::optional<fr::SupplierZoneFit> s_Fit = fr::FitSupplierZone(s_Box);
                    CAPTURE(x);
                    CAPTURE(y);
                    CAPTURE(z);
                    CAPTURE(s_Yaw);
                    REQUIRE(s_Fit);

                    for (size_t k = 0; k < 3; ++k)
                        CHECK(s_Fit->box.size[k] <= s_Box.size[k] + 1e-9);
                }
            }
        }
    }
}

TEST_CASE("supplier zone: the fitted zone keeps the box's bottom") {
    const std::array<double, 6> s_Sides {0.5, 2, 3, 8, 12, 20};

    for (const double x : s_Sides) {
        for (const double y : s_Sides) {
            for (const double z : s_Sides) {
                for (const double s_Yaw : {0.0, kYawed, 1.2}) {
                    const fr::CrateBox s_Box = Box({x, y, z}, s_Yaw, {1.0f, 2.0f, 3.0f});
                    const std::optional<fr::SupplierZoneFit> s_Fit = fr::FitSupplierZone(s_Box);
                    CAPTURE(x);
                    CAPTURE(y);
                    CAPTURE(z);
                    CAPTURE(s_Yaw);
                    REQUIRE(s_Fit);
                    CHECK(BottomZ(s_Fit->box) == doctest::Approx(BottomZ(s_Box)).epsilon(1e-3));
                }
            }
        }
    }
}

TEST_CASE("supplier zone: a box with a bad size or axes gets no zone") {
    const double s_NaN = std::numeric_limits<double>::quiet_NaN();
    const double s_Inf = std::numeric_limits<double>::infinity();

    CHECK_FALSE(fr::FitSupplierZone(Box({s_NaN, 5, 3}, 0)));
    CHECK_FALSE(fr::FitSupplierZone(Box({5, 0, 3}, 0)));
    CHECK_FALSE(fr::FitSupplierZone(Box({5, 5, -3}, 0)));
    CHECK_FALSE(fr::FitSupplierZone(Box({5, s_Inf, 3}, 0)));

    fr::CrateBox s_Zero = Box({5, 5, 3}, 0);
    s_Zero.world.axes = {};
    CHECK_FALSE(fr::FitSupplierZone(s_Zero));

    fr::CrateBox s_NaNAxes = Box({5, 5, 3}, 0);
    s_NaNAxes.world.axes[4] = std::numeric_limits<float>::quiet_NaN();
    CHECK_FALSE(fr::FitSupplierZone(s_NaNAxes));
}

TEST_CASE("supplier zone: a tilted box fits around its axis nearest world up") {
    // Rolled 60 degrees about its x axis: y is the axis nearest world up (z 0.87).
    const auto c = static_cast<float>(std::cos(std::numbers::pi / 3));
    const auto s = static_cast<float>(std::sin(std::numbers::pi / 3));
    fr::CrateBox s_Box;
    s_Box.world.axes = {1, 0, 0, 0, c, s, 0, -s, c};
    s_Box.size = {5, 6, 3};
    const std::optional<fr::SupplierZoneFit> s_Fit = fr::FitSupplierZone(s_Box);
    REQUIRE(s_Fit);
    CHECK(s_Fit->tilted);
    CHECK(s_Fit->changed);
    CheckSize(s_Fit->box, {5, kHeight, kShort});
}

TEST_CASE("supplier zone: InSupplierBox") {
    for (const double s_Yaw : {0.0, kYawed}) {
        CAPTURE(s_Yaw);
        const fr::CrateBox s_Box = Box({4, 10, 2}, s_Yaw, {1.0f, 2.0f, 3.0f});
        const auto c = std::cos(s_Yaw);
        const auto s = std::sin(s_Yaw);
        // A point at (u, v, w) in the box's own axes, in the world.
        const auto At = [&](double u, double v, double w) {
            return fr::WorldPoint {1.0 + u * c - v * s, 2.0 + u * s + v * c, 3.0 + w};
        };

        CHECK(fr::InSupplierBox(At(0, 0, 0), s_Box));
        CHECK(fr::InSupplierBox(At(0.49 * 4, 0.49 * 10, 0.49 * 2), s_Box));
        CHECK(fr::InSupplierBox(At(-0.49 * 4, 0.49 * 10, -0.49 * 2), s_Box));
        CHECK_FALSE(fr::InSupplierBox(At(0.51 * 4, 0, 0), s_Box));
        CHECK_FALSE(fr::InSupplierBox(At(0, -0.51 * 10, 0), s_Box));
        CHECK_FALSE(fr::InSupplierBox(At(0, 0, 0.51 * 2), s_Box));
    }
}

TEST_CASE("supplier zone: SmallerSupplierBox and DescribeSupplierBox") {
    CHECK(fr::SmallerSupplierBox({10.98, 2.87, 1.56}, {6.59, 6.76, 3.19}));
    CHECK_FALSE(fr::SmallerSupplierBox({6.59, 6.76, 3.19}, {10.98, 2.87, 1.56}));
    // The same volume: the smaller floor area.
    CHECK(fr::SmallerSupplierBox({2, 2, 4}, {4, 4, 1}));
    CHECK_FALSE(fr::SmallerSupplierBox({4, 4, 1}, {2, 2, 4}));
    CHECK_FALSE(fr::SmallerSupplierBox({2, 2, 4}, {2, 2, 4}));

    CHECK(fr::DescribeSupplierBox({10.98, 2.87, 1.56}) == "10.98 x 2.87 x 1.56 m");
    CHECK(fr::DescribeSupplierBox({kLong, kShort, kHeight}) == "10.98 x 2.87 x 1.56 m");
    CHECK(fr::DescribeSupplierBox({5.931, 17.866, 3.04}) == "5.93 x 17.87 x 3.04 m");
}

TEST_CASE("supplier zone: session memory steps") {
    const fr::CrateBox s_Original = Box({5.93, 17.87, 3.04}, kYawed, {0.0f, 0.0f, 1.52f});
    const fr::CrateBox s_Written = fr::FitSupplierZone(s_Original)->box;
    const fr::SupplierZoneMemory s_Memory {s_Original, s_Written};
    fr::CrateBox s_Foreign = s_Original;
    s_Foreign.size = {4, 4, 2};

    using Step = fr::SupplierZoneStep;
    CHECK(fr::NextSupplierZoneStep(true, s_Original, std::nullopt) == Step::Fit);
    CHECK(fr::NextSupplierZoneStep(false, s_Original, std::nullopt) == Step::Skip);
    CHECK(fr::NextSupplierZoneStep(true, s_Written, s_Memory) == Step::AlreadyResized);
    CHECK(fr::NextSupplierZoneStep(false, s_Written, s_Memory) == Step::Restore);
    CHECK(fr::NextSupplierZoneStep(true, s_Original, s_Memory) == Step::Fit);
    CHECK(fr::NextSupplierZoneStep(false, s_Original, s_Memory) == Step::Forget);
    CHECK(fr::NextSupplierZoneStep(true, s_Foreign, s_Memory) == Step::Foreign);
    CHECK(fr::NextSupplierZoneStep(false, s_Foreign, s_Memory) == Step::Foreign);

    // A moved box is not the same either.
    fr::CrateBox s_Moved = s_Written;
    s_Moved.world.at[0] += 0.5f;
    CHECK(fr::NextSupplierZoneStep(true, s_Moved, s_Memory) == Step::Foreign);

    // Sizes match within a millimeter.
    fr::CrateBox s_Near = s_Written;
    s_Near.size[0] += 0.0005;
    CHECK(fr::NextSupplierZoneStep(true, s_Near, s_Memory) == Step::AlreadyResized);
    fr::CrateBox s_Off = s_Written;
    s_Off.size[0] += 0.002;
    CHECK(fr::NextSupplierZoneStep(true, s_Off, s_Memory) == Step::Foreign);
}
