// The Freelancer Essentials DLL's edition: the one per-edition source file it builds (the Randomizer builds
// src/editions/Randomizer.cpp instead). It sees only the shared folders, so it names nothing from src/randomizer.

#include "Edition.h"
#include "EditionHooks.h"
#include "SettingsTable.h"

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Essentials;
}

// No randomizer settings: the shared rows need no extension.
const fr::SettingsExtension* fr::BuiltSettingsExtension() {
    return nullptr;
}

// No edition features: FreelancerMod runs the shared ones alone.
std::unique_ptr<EditionHooks> MakeEditionHooks(FreelancerMod&) {
    return nullptr;
}

// Essentials exports nothing for the Randomizer to ask.
void fr::SetRandomizerActive(bool) {}
