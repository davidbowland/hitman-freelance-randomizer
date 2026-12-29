#pragma once

// Loud Footsteps' settings. The Randomizer has its feature's rows too, under its own switch (footsteps).

#include "ModSettings.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace fr {

namespace sections {

// Says what the mod does: the Randomizer says it in the feature's switch, which the mod doesn't have.
inline constexpr SettingSection Footsteps {"Footsteps", "Guards hear 47's footsteps and come to check."};

} // namespace sections

namespace groups {

inline constexpr SettingGroup Footsteps {"Footsteps", {}};

} // namespace groups

// The feature's rows: which movements guards hear, from how far, and whether they come to check. The parent of most,
// footsteps, is the Randomizer's alone: in Loud Footsteps they stand on their own.
std::span<const SettingInfo> FootstepsRows();
// SettingStartValue for FootstepsRows.
std::optional<std::string> FootstepsStartValue(std::string_view p_Key);

const ModSettings& FootstepsSettings();

} // namespace fr
