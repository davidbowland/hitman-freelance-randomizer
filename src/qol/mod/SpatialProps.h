#pragma once

// Guarded reads and writes of a spatial entity's world transform and of an
// SVector3 property (a ZBoxVolumeEntity's size), shared by the supply crates
// (CrateGuns) and the supplier zone (SupplierZone).

#include "SpatialMath.h"

#include <Glacier/ZEntity.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>

// A spatial entity's world transform, refreshed through the engine as
// GetObjectToWorldMatrix does (guarded), or empty when unread.
std::optional<fr::SpatialTransform> ReadSpatial(ZEntityType** p_Entity);

// Sets an entity's world transform to p_Want: its m_mTransform property (the
// transform under m_eidParent, computed from the parent's world transform),
// else SetObjectToWorldMatrixFromEditor. True when the world transform reads
// back as p_Want; *p_How says which way took, or why neither did.
// p_GameThread false (a caller that may be off the game thread): nothing is
// refreshed through the engine (ZSpatialEntity_UpdateCachedWorldMat is game
// thread only). The parent's cached world transform is used, and a write that
// reports success isn't read back.
bool WriteSpatialTransform(ZEntityType** p_Entity, const fr::SpatialTransform& p_Want, std::string* p_How,
                           bool p_GameThread = true);

inline constexpr std::string_view kBoxSizeProperty =
    "m_vGlobalSize"; // ZBoxVolumeEntity's size (SVector3, along its axes)

// A raw SVector3 property (a box's m_vGlobalSize), or empty.
std::optional<std::array<double, 3>> ReadVector3Property(ZEntityType** p_Entity, std::string_view p_Name);

// Sets an SVector3 property through the engine setter (its change handlers run, as for a value set in the editor).
// True when it reads back within a millimeter; *p_How says why not.
bool WriteVector3Property(ZEntityType** p_Entity, std::string_view p_Name, const std::array<double, 3>& p_Value,
                          std::string* p_How);
