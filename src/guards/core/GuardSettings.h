#pragma once

// What the settings of Backup Investigations and Loud Footsteps share: where the mod works, and their words for the
// rows every mod has. The Randomizer runs in Freelancer alone and has none of these rows.

#include "ModSettings.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace fr {

namespace sections {

inline constexpr SettingSection Places {"Where it works",
                                        "Never runs in elusive targets, sniper missions or player-made contracts."};

} // namespace sections

namespace groups {

// The mission types the mod runs in (where_*).
inline constexpr SettingGroup Places {"Where it works", {}};

} // namespace groups

// where_campaign, where_escalations, where_freelancer (Places.h).
std::span<const SettingInfo> PlaceRows();
// SettingStartValue for PlaceRows.
std::optional<std::string> PlaceStartValue(std::string_view p_Key);

// check_for_updates' help: their update card shows at the main menu too, since their players may never visit the
// safehouse.
extern const std::string_view kGuardUpdateHelp;
// The next load's words: neither mod does anything in the safehouse.
SettingTimingWords GuardLoadWords();
// The Logs group's intro. p_ModName: the mod's file name (EditionInfo::modName). The mod may have a single switch, and
// its log names no items.
SettingIntroOverride GuardLogsIntro(std::string_view p_ModName);

} // namespace fr
