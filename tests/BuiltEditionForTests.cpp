// The host tests are built as the Randomizer; edition-specific tests name the edition they check.

#include "Edition.h"
#include "RandomizerSettings.h"

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Randomizer;
}

const fr::SettingsExtension* fr::BuiltSettingsExtension() {
    return &fr::RandomizerSettingsExtension();
}
