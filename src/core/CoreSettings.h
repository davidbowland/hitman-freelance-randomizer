#pragma once

// The settings every mod has, whatever its features: Mod enabled, the updater's switches and the level load log. Their
// words name no feature; a mod says more through its ModSettings::overrides. Also log_ai_difficulty (AiLogRows), which
// every mod but Backup Investigations and Personalized Timers has, and words the small editions share.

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

// check_for_updates' help in the mods whose update card shows in the safehouse (UpdateCardInSafehouse).
extern const std::string_view kSafehouseUpdateHelp;
// The small editions' next load: none does anything in the safehouse.
SettingTimingWords SmallLoadWords();
// A small edition's Logs intro (it may have a single switch). modName: the mod's file name (EditionInfo::modName).
// alwaysWritten: the lines beside the mod loading, the settings it read and errors, "the guards it sends to check, ",
// or empty. holds: what the log holds about the player, "file paths on your PC".
SettingIntroOverride SmallLogsIntro(std::string_view modName, std::string_view alwaysWritten, std::string_view holds);

} // namespace fr
