// The Backup Investigations DLL's edition (a guard taken down after radioing in a noise may bring another): the one
// per-edition source file it builds. Its features are the guard features the Randomizer shares (src/guards), run by
// SmallParts.

#include "Edition.h"
#include "EditionHooks.h"
#include "SettingsTable.h"
#include "SmallParts.h"

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Backup;
}

// No settings of its own beyond the shared table's.
const fr::SettingsExtension* fr::BuiltSettingsExtension() {
    return nullptr;
}

std::unique_ptr<EditionHooks> MakeEditionHooks(FreelancerMod& p_Mod) {
    return std::make_unique<SmallParts>(p_Mod);
}
