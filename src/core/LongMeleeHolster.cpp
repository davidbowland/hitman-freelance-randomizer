#include "LongMeleeHolster.h"

#include "ConcealableMace.h"
#include "Scene.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace fr {

namespace {

bool NamesNoWeapon(std::string_view name) {
    const std::string s_Lower = ToLower(name);

    for (const std::string_view s_Word : {"extinguisher", "propane", "battery"})
        if (s_Lower.find(s_Word) != std::string::npos)
            return true;

    return false;
}

// The katana's back attach point.
constexpr SpatialTransform kKatana {{0.02529f, 0.99452f, 0.10142f, 0.97030f, 0.0f, -0.24192f, -0.24060f, 0.10453f,
                                     -0.96498f},
                                    {0.03f, -0.04f, 0.08f}};

constexpr double kMiddleHeight = -0.08; // m, the model's middle in the back frame: between the shoulder blades
constexpr float kMaxSide = 5.0f;        // m

bool Usable(const ModelBounds& bounds) {
    for (size_t i = 0; i < 3; ++i) {
        const float s_Min = bounds[i];
        const float s_Max = bounds[3 + i];

        if (!std::isfinite(s_Min) || !std::isfinite(s_Max) || s_Max <= s_Min || s_Max - s_Min > kMaxSide)
            return false;
    }

    return true;
}

} // namespace

bool IsLongMelee(std::string_view title, std::string_view commonName, std::string_view icon,
                 std::string_view itemSize) {
    return IsMeleeIcon(icon) && IsLargeItemSize(itemSize) && !IsMaceName(title, commonName) && !NamesNoWeapon(title) &&
           !NamesNoWeapon(commonName);
}

bool ShouldHolsterOnBack(std::string_view title, std::string_view commonName, std::string_view icon,
                         std::string_view itemSize, std::string_view holster) {
    return holster == kCanNotBeHolstered && IsLongMelee(title, commonName, icon, itemSize);
}

std::optional<ModelBounds> BoundsInArt(const SpatialTransform& model, const ModelBounds& bounds) {
    if (!Usable(bounds))
        return std::nullopt;

    ModelBounds s_Out {};

    for (size_t s_Axis = 0; s_Axis < 3; ++s_Axis) {
        s_Out[s_Axis] = s_Out[3 + s_Axis] = model.at[s_Axis];

        // Each model axis reaches furthest at one of its two ends.
        for (size_t r = 0; r < 3; ++r) {
            const float s_A = bounds[r] * model.axes[3 * r + s_Axis];
            const float s_B = bounds[3 + r] * model.axes[3 * r + s_Axis];
            s_Out[s_Axis] += std::min(s_A, s_B);
            s_Out[3 + s_Axis] += std::max(s_A, s_B);
        }
    }

    return s_Out;
}

SpatialTransform BackPose(const std::optional<ModelBounds>& bounds) {
    SpatialTransform s_Pose = kKatana;

    if (!bounds || !Usable(*bounds))
        return s_Pose;

    const double s_Middle = (static_cast<double>((*bounds)[2]) + (*bounds)[5]) / 2.0;
    const double s_Slide = (kMiddleHeight - s_Pose.at[2]) / s_Pose.axes[8] - s_Middle;

    for (size_t i = 0; i < 3; ++i)
        s_Pose.at[i] = static_cast<float>(s_Pose.at[i] + s_Slide * s_Pose.axes[6 + i]);

    return s_Pose;
}

} // namespace fr
