#pragma once

// The randomizer's typed parts of the settings table (SettingsTable.h): the accessors of the rows whose field is in
// fr::RandomizerConfig, and the options, ids, toggles and "leaves enough" checks of its four checklists
// (client_reqs_exclude, prestige_exclude, showdown_prestige_exclude, dials_off, sensor_dials_off).

#include "SettingsTable.h"

namespace fr {

// The Randomizer's settings extension: src/editions/Randomizer.cpp returns it as fr::BuiltSettingsExtension().
const SettingsExtension& RandomizerSettingsExtension();

} // namespace fr
