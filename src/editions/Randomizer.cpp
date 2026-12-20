// The Freelancer Randomizer DLL's edition: the one per-edition source file it builds (Essentials builds
// src/editions/Essentials.cpp instead).

#include "Edition.h"
#include "RandomizerSettings.h"

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Randomizer;
}

const fr::SettingsExtension* fr::BuiltSettingsExtension() {
    return &fr::RandomizerSettingsExtension();
}
