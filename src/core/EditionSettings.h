#pragma once

// The settings of the mods but the Randomizer (RandomizerSettings.h), and the parts the Randomizer's are built from.

#include "Edition.h"
#include "ModSettings.h"

namespace fr {

const ModSettings& EssentialsSettings();
const ModSettings& BackupSettings();
const ModSettings& FootstepsSettings();

// The rows the edition has (EditionHas of each row's feature group), in table order.
std::vector<const SettingInfo*> HeldSettings(Edition edition);
// The Logs group's intro, which names the edition's log file.
SettingIntroOverride LogsIntro(Edition edition);
// The words for a change waiting for the next load, where the safehouse is one.
SettingTimingWords SafehouseLoadWords();
// The choice names of the rows more than one mod has.
std::vector<SettingChoiceName> SharedChoiceNames();
// What fr::Config starts with, and a shared log switch's topic.
std::optional<std::string> SharedStartValue(std::string_view key);

} // namespace fr
