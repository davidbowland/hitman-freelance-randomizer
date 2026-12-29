// The Backup Investigations DLL's edition (a guard taken down after radioing in a noise may bring another): the one
// per-edition source file it builds. Its features are the guard features the Randomizer shares (src/guards), run by
// SmallParts.

#include "Edition.h"
#include "BackupSettings.h"
#include "SmallParts.h"

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Backup;
}

const fr::ModSettings& fr::BuiltSettings() {
    return fr::BackupSettings();
}

std::unique_ptr<Mod> MakeMod(FreelancerMod& p_Core) {
    return std::make_unique<SmallParts>(p_Core);
}
