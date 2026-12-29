#pragma once

// Backup Investigations' settings. The Randomizer has its feature's rows too, under its own switch (backup_guard).

#include "ModSettings.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace fr {

namespace sections {

// Says what the mod does: the Randomizer says it in the feature's switch, which the mod doesn't have.
inline constexpr SettingSection Backup {
    "Backup",
    "When a guard radios in a noise and 47 takes him down before he's done checking, another guard may come."};

} // namespace sections

namespace groups {

inline constexpr SettingGroup Backup {"Backup guards", {}};

} // namespace groups

// The feature's rows. Their parent, backup_guard, is the Randomizer's alone: in Backup Investigations they stand on
// their own.
std::span<const SettingInfo> BackupRows();
// SettingStartValue for BackupRows.
std::optional<std::string> BackupStartValue(std::string_view p_Key);

const ModSettings& BackupSettings();

} // namespace fr
