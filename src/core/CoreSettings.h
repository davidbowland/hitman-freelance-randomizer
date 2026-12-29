#pragma once

// The settings every mod has, whatever its features: Mod enabled, the updater's switches and the level load log. Their
// words name no feature; a mod says more through its ModSettings::overrides. Also log_ai_difficulty (AiLogRows), which
// every mod but Backup Investigations has.

#include "ModSettings.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

std::span<const SettingInfo> CoreRows();
// log_ai_difficulty alone, for the mods whose features write to that topic (topics::AiDifficulty). Each words it for
// what its features log.
std::span<const SettingInfo> AiLogRows();
// The plain names of the core rows' choices.
std::vector<SettingChoiceName> CoreChoiceNames();
// SettingStartValue for CoreRows.
std::optional<std::string> CoreStartValue(std::string_view key);

} // namespace fr
