// The Loud Footsteps DLL's edition (guards hear 47's footsteps and come to check): the one per-edition source file it
// builds. Its features are the guard features the Randomizer shares (src/guards), run by SmallParts.

#include "Edition.h"
#include "FootstepsSettings.h"
#include "SmallParts.h"

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Footsteps;
}

const fr::ModSettings& fr::BuiltSettings() {
    return fr::FootstepsSettings();
}

std::unique_ptr<Mod> MakeMod(FreelancerMod& p_Core) {
    return std::make_unique<SmallParts>(p_Core);
}
