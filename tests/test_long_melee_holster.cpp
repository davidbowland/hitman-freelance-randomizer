#include "doctest.h"

#include "LongMeleeHolster.h"

#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

TEST_CASE("long melee holster: large melee weapons are long ones") {
    CHECK(fr::IsLongMelee("Baseball bat", "Melee_BaseballBat", "melee", "ITEMSIZE_LARGE"));
    CHECK(fr::IsLongMelee("Croquet Mallet", "", "melee", "ITEMSIZE_LARGE"));
    CHECK(fr::IsLongMelee("Fire Axe", "Melee_FireAxe", "melee", "ITEMSIZE_LARGE"));
    CHECK(fr::IsLongMelee("Shovel", "Melee_Shovel", "melee", "ITEMSIZE_LARGE"));
    CHECK(fr::IsLongMelee("", "Melee_Cane", "melee", "ITEMSIZE_LARGE"));
    // The game's texts in another case.
    CHECK(fr::IsLongMelee("Baseball bat", "", "Melee", "itemsize_large"));
}

TEST_CASE("long melee holster: other items are no long melee weapon") {
    // Large melee items that are no weapon to carry on the back, named by either name.
    CHECK_FALSE(fr::IsLongMelee("Fire Extinguisher", "", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("", "Prop_FIREEXTINGUISHER", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Propane Flask", "", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Flask", "Prop_Propane_Flask", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Car Battery", "", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("", "Prop_Car_Battery", "melee", "ITEMSIZE_LARGE"));
    // Medium and small weapons, or no size known.
    CHECK_FALSE(fr::IsLongMelee("Hatchet", "", "melee", "ITEMSIZE_MEDIUM"));
    CHECK_FALSE(fr::IsLongMelee("Fire Poker", "", "melee", "ITEMSIZE_MEDIUM"));
    CHECK_FALSE(fr::IsLongMelee("Kitchen Knife", "", "melee", "ITEMSIZE_SMALL"));
    CHECK_FALSE(fr::IsLongMelee("Baseball bat", "", "melee", ""));
    // Every mace belongs to the mace's own setting, even a large one.
    CHECK_FALSE(fr::IsLongMelee("Mace", "Melee_Mace", "melee", "ITEMSIZE_MEDIUM"));
    CHECK_FALSE(fr::IsLongMelee("Ceremonial Mace", "", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("", "Melee_Mace", "melee", "ITEMSIZE_LARGE"));
    // Large items that are not melee.
    CHECK_FALSE(fr::IsLongMelee("Jaeger 7", "", "sniperrifle", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Briefcase", "", "suitcase", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Baseball bat", "", "", "ITEMSIZE_LARGE"));
}

TEST_CASE("long melee holster: only a long melee weapon that can't be holstered is changed") {
    const auto changed = [](std::string_view title, std::string_view itemSize, std::string_view holster) {
        return fr::ShouldHolsterOnBack(title, "", "melee", itemSize, holster);
    };

    CHECK(changed("Baseball bat", "ITEMSIZE_LARGE", "eCanNotBeHolstered"));
    // Already on the back, or into the pockets.
    CHECK_FALSE(changed("Katana", "ITEMSIZE_LARGE", "eHolsterTemporarilyOnly"));
    CHECK_FALSE(changed("Branding Iron", "ITEMSIZE_LARGE", "eHolsteringAllowed"));
    // Any other text, and none, stay as they are.
    CHECK_FALSE(changed("Baseball bat", "ITEMSIZE_LARGE", "eUndecided"));
    CHECK_FALSE(changed("Baseball bat", "ITEMSIZE_LARGE", "ecannotbeholstered"));
    CHECK_FALSE(changed("Baseball bat", "ITEMSIZE_LARGE", ""));
    // No long melee weapon, though it can't be holstered either.
    CHECK_FALSE(changed("Hatchet", "ITEMSIZE_MEDIUM", "eCanNotBeHolstered"));
    CHECK_FALSE(changed("Mace", "ITEMSIZE_LARGE", "eCanNotBeHolstered"));
    CHECK_FALSE(changed("Fire Extinguisher", "ITEMSIZE_LARGE", "eCanNotBeHolstered"));
}

namespace {

// Where a point in the art's axes lands in the back frame (origin on 47's back, Z up).
std::array<double, 3> OnBack(const fr::SpatialTransform& pose, const std::array<double, 3>& point) {
    std::array<double, 3> s_Out {};

    for (size_t k = 0; k < 3; ++k)
        s_Out[k] = pose.at[k] + point[0] * pose.axes[k] + point[1] * pose.axes[3 + k] + point[2] * pose.axes[6 + k];

    return s_Out;
}

// A weapon's bounds with its shaft from z to zEnd.
fr::ModelBounds Shaft(float z, float zEnd) {
    return {-0.04f, -0.1f, z, 0.04f, 0.1f, zEnd};
}

void CheckAt(const fr::SpatialTransform& pose, double x, double y, double z) {
    CHECK(std::fabs(pose.at[0] - x) < 0.001);
    CHECK(std::fabs(pose.at[1] - y) < 0.001);
    CHECK(std::fabs(pose.at[2] - z) < 0.001);
}

} // namespace

TEST_CASE("long melee holster: a weapon hangs with its middle between the shoulder blades") {
    const fr::SpatialTransform s_Katana = fr::BackPose(std::nullopt);

    // A bat, an axe, a mallet and a cane.
    for (const auto& [z, zEnd] : {std::pair {-0.383f, 0.629f}, {-0.431f, 0.361f}, {-0.510f, 0.347f}, {-0.75f, 0.14f}}) {
        CAPTURE(z);
        const fr::SpatialTransform s_Pose = fr::BackPose(Shaft(z, zEnd));
        CHECK(std::fabs(OnBack(s_Pose, {0.0, 0.0, (z + zEnd) / 2.0})[2] + 0.08) < 0.001);
        CHECK(s_Pose.axes == s_Katana.axes);
        // The handle, the shaft's low end, is up.
        CHECK(OnBack(s_Pose, {0.0, 0.0, z})[2] > OnBack(s_Pose, {0.0, 0.0, zEnd})[2]);
    }
}

TEST_CASE("long melee holster: the places measured in the game") {
    CheckAt(fr::BackPose(Shaft(-0.383f, 0.629f)), 0.020, -0.036, 0.039);   // bat
    CheckAt(fr::BackPose(Shaft(-0.431f, 0.361f)), -0.018, -0.019, -0.114); // axe
    CheckAt(fr::BackPose(Shaft(-0.510f, 0.347f)), -0.030, -0.014, -0.159); // mallet
}

TEST_CASE("long melee holster: without usable bounds a weapon hangs where the katana does") {
    constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
    constexpr float kInf = std::numeric_limits<float>::infinity();
    const fr::SpatialTransform s_Katana = fr::BackPose(std::nullopt);
    CheckAt(s_Katana, 0.03, -0.04, 0.08);
    // Handle up, leaning about 15 degrees.
    CHECK(std::acos(-s_Katana.axes[8]) * 180.0 / 3.14159265 == doctest::Approx(15.0).epsilon(0.05));

    for (const fr::ModelBounds& s_Bounds : {
             Shaft(kNan, 0.6f),
             Shaft(-0.4f, kInf),
             Shaft(0.6f, -0.4f),                               // max below min
             Shaft(0.3f, 0.3f),                                // no length
             Shaft(-0.4f, 4.7f),                               // over 5 m
             fr::ModelBounds {0, -0.1f, -0.4f, 0, 0.1f, 0.6f}, // flat in another axis
             fr::ModelBounds {-3, -0.1f, -0.4f, 3, 0.1f, 0.6f},
         }) {
        const fr::SpatialTransform s_Pose = fr::BackPose(s_Bounds);
        CHECK(s_Pose.at == s_Katana.at);
        CHECK(s_Pose.axes == s_Katana.axes);
        CHECK_FALSE(fr::BoundsInArt({}, s_Bounds));
    }
}

TEST_CASE("long melee holster: a model turned and moved in its art hangs by the same middle") {
    // A bat modeled along its own X axis, which is the art's -Z, and set 0.2 m up the shaft: z -0.4 to 0.6 in the art.
    const fr::SpatialTransform s_Model {{0, 0, -1, 0, 1, 0, 1, 0, 0}, {0.0f, 0.0f, 0.2f}};
    const auto s_Bounds = fr::BoundsInArt(s_Model, {-0.4f, -0.1f, -0.03f, 0.6f, 0.1f, 0.05f});
    REQUIRE(s_Bounds);
    const fr::ModelBounds s_Want {-0.03f, -0.1f, -0.4f, 0.05f, 0.1f, 0.6f};

    for (size_t i = 0; i < 6; ++i)
        CHECK((*s_Bounds)[i] == doctest::Approx(s_Want[i]));

    CHECK(std::fabs(OnBack(fr::BackPose(s_Bounds), {0.0, 0.0, 0.1})[2] + 0.08) < 0.001);
}
