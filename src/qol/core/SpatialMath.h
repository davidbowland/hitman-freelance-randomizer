#pragma once

// World rotations, transforms and boxes: shared by the randomizer's supply crates (CrateItems.h) and the supplier
// zone (SupplierZoneMath.h, src/qol/mod/SpatialProps.h).

#include <array>
#include <cstddef>
#include <optional>

namespace fr {

// A world rotation: the X, Y and Z axes in world space (x, y, z each; world
// up is +Z), as ZSpatialEntity::m_mTransform's rows.
using WorldAxes = std::array<float, 9>;

// A world position (m).
using WorldPoint = std::array<double, 3>;

// A world transform: rotation rows (WorldAxes) and position.
struct SpatialTransform {
    WorldAxes axes {1, 0, 0, 0, 1, 0, 0, 0, 1};
    std::array<float, 3> at {};
};

// world relative to parent (what ZSpatialEntity's m_mTransform property
// holds: the transform under m_eidParent); a scaled parent axis is divided out.
SpatialTransform LocalTransform(const SpatialTransform& parent, const SpatialTransform& world);

// The other way: local (under parent) in the world.
SpatialTransform WorldTransform(const SpatialTransform& parent, const SpatialTransform& local);

// Within 0.02 per axis component and 1 cm.
bool SameTransform(const SpatialTransform& a, const SpatialTransform& b);

// A crate option's box: its world transform (rows: its axes) and m_vGlobalSize (m, along its own axes).
struct CrateBox {
    SpatialTransform world;
    std::array<double, 3> size {};
};

// The box axis nearest world up (its row's z the largest), or none for a NaN or zero rotation.
std::optional<size_t> UpRow(const WorldAxes& axes);

struct CrateBoxSize {
    double side = 0.0;   // m, across the floor
    double height = 0.0; // m, up
};

} // namespace fr
