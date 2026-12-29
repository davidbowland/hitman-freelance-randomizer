#include "SpatialMath.h"

#include <cmath>

namespace fr {

namespace {

// Axis i of a rotation (a row), as doubles.
std::array<double, 3> Row(const WorldAxes& axes, size_t i) {
    return {axes[3 * i], axes[3 * i + 1], axes[3 * i + 2]};
}

double Dot(const std::array<double, 3>& a, const std::array<double, 3>& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

} // namespace

SpatialTransform LocalTransform(const SpatialTransform& parent, const SpatialTransform& world) {
    SpatialTransform s_Out;
    const std::array<double, 3> s_Offset {world.at[0] - static_cast<double>(parent.at[0]),
                                          world.at[1] - static_cast<double>(parent.at[1]),
                                          world.at[2] - static_cast<double>(parent.at[2])};

    for (size_t k = 0; k < 3; ++k) {
        const std::array<double, 3> s_P = Row(parent.axes, k);
        const double s_Square = Dot(s_P, s_P);
        const double s_Scale = s_Square > 1e-8 ? 1.0 / s_Square : 0.0;

        for (size_t i = 0; i < 3; ++i)
            s_Out.axes[3 * i + k] = static_cast<float>(Dot(Row(world.axes, i), s_P) * s_Scale);

        s_Out.at[k] = static_cast<float>(Dot(s_Offset, s_P) * s_Scale);
    }

    return s_Out;
}

SpatialTransform WorldTransform(const SpatialTransform& parent, const SpatialTransform& local) {
    SpatialTransform s_Out;

    for (size_t k = 0; k < 3; ++k) {
        double s_At = parent.at[k];

        for (size_t j = 0; j < 3; ++j) {
            s_At += static_cast<double>(local.at[j]) * parent.axes[3 * j + k];

            double s_Axis = 0.0;

            for (size_t m = 0; m < 3; ++m)
                s_Axis += static_cast<double>(local.axes[3 * j + m]) * parent.axes[3 * m + k];

            s_Out.axes[3 * j + k] = static_cast<float>(s_Axis);
        }

        s_Out.at[k] = static_cast<float>(s_At);
    }

    return s_Out;
}

bool SameTransform(const SpatialTransform& a, const SpatialTransform& b) {
    for (size_t i = 0; i < 9; ++i) {
        if (!(std::fabs(a.axes[i] - b.axes[i]) <= 0.02f))
            return false;
    }

    for (size_t i = 0; i < 3; ++i) {
        if (!(std::fabs(a.at[i] - b.at[i]) <= 0.01f))
            return false;
    }

    return true;
}

std::optional<size_t> UpRow(const WorldAxes& axes) {
    std::optional<size_t> s_Best;
    double s_Up = 0.0;

    for (size_t k = 0; k < 3; ++k) {
        const std::array<double, 3> s_Row = Row(axes, k);
        const double s_Length = std::sqrt(Dot(s_Row, s_Row));

        if (std::isnan(s_Length) || std::isinf(s_Length) || s_Length < 1e-4)
            return std::nullopt;

        if (std::fabs(s_Row[2]) / s_Length > s_Up) {
            s_Up = std::fabs(s_Row[2]) / s_Length;
            s_Best = k;
        }
    }

    return s_Best;
}

} // namespace fr
