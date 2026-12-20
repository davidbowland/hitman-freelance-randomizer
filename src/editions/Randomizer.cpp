// The Freelancer Randomizer DLL's edition: the one per-edition source file it builds (Essentials builds
// src/editions/Essentials.cpp instead).

#include "Edition.h"
#include "RandomizerParts.h"
#include "RandomizerSettings.h"

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Randomizer;
}

const fr::SettingsExtension* fr::BuiltSettingsExtension() {
    return &fr::RandomizerSettingsExtension();
}

// The Randomizer's features, behind the shared plugin's edition hooks.
std::unique_ptr<EditionHooks> MakeEditionHooks(FreelancerMod& p_Mod) {
    return std::make_unique<RandomizerParts>(p_Mod);
}
