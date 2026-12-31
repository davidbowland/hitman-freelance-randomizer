#pragma once

// Freelancer Randomizer's settings (ModSettings.h): its rows' order, words, checklists and log topics.

#include "ModSettings.h"
#include "TimedRoll.h"

#include <map>
#include <string>

namespace fr {

const ModSettings& RandomizerSettings();

// The random time limits' switch and amount from the ini's texts, as the config load reads them. Safe on any thread, as
// ReadTimedSettings is (TimersSettings.h).
TimedRandom ReadTimedRandom(const SettingLookup& p_Value);
TimedRandom ReadTimedRandom(const std::map<std::string, std::string>& p_Texts);

} // namespace fr
