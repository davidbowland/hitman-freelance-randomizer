#pragma once

// Every mod's settings by its edition, for the tests that check them all.

#include "Edition.h"
#include "EditionSettings.h"
#include "ModSettings.h"
#include "RandomizerSettings.h"

#include <array>

namespace fr::test {

inline constexpr std::array kEditions {Edition::Randomizer, Edition::Essentials, Edition::Backup, Edition::Footsteps};

inline const ModSettings& SettingsOf(Edition p_Edition) {
    switch (p_Edition) {
        case Edition::Randomizer: break;
        case Edition::Essentials: return EssentialsSettings();
        case Edition::Backup: return BackupSettings();
        case Edition::Footsteps: return FootstepsSettings();
    }

    return RandomizerSettings();
}

// Whether the mod shows the row under the group.
inline bool ShowsUnder(const ModSettings& p_Mod, const SettingInfo& p_Info, const SettingGroup& p_Group) {
    return &DisplayGroup(p_Mod, p_Info) == &p_Group;
}

} // namespace fr::test
