// The Freelancer Essentials DLL's edition: the one per-edition source file it builds (the Randomizer builds
// src/editions/Randomizer.cpp instead). It sees only the shared folders, so it names nothing from src/randomizer.

#include "Edition.h"
#include "EditionHooks.h"
#include "EditionSettings.h"

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Essentials;
}

const fr::ModSettings& fr::BuiltSettings() {
    return fr::EssentialsSettings();
}

// No edition features: FreelancerMod runs the shared ones alone.
std::unique_ptr<EditionHooks> MakeEditionHooks(FreelancerMod&) {
    return nullptr;
}
