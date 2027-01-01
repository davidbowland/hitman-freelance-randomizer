#pragma once

// Every mod's settings by its edition, and every row by its owner, for the tests that check them all.

#include "BackupSettings.h"
#include "CoreSettings.h"
#include "Edition.h"
#include "FootstepsSettings.h"
#include "GuardSettings.h"
#include "ModSettings.h"
#include "QolSettings.h"
#include "RandomizerRows.h"
#include "RandomizerSettings.h"
#include "TimersSettings.h"

#include <algorithm>
#include <array>
#include <vector>

namespace fr::test {

inline constexpr std::array kEditions {Edition::Randomizer, Edition::Essentials, Edition::Backup, Edition::Footsteps,
                                       Edition::Timers};

inline const ModSettings& SettingsOf(Edition p_Edition) {
    switch (p_Edition) {
        case Edition::Randomizer: break;
        case Edition::Essentials: return EssentialsSettings();
        case Edition::Backup: return BackupSettings();
        case Edition::Footsteps: return FootstepsSettings();
        case Edition::Timers: return TimersSettings();
    }

    return RandomizerSettings();
}

// Backup, Footsteps and Timers: one Randomizer feature alone.
inline bool IsSmallEdition(Edition p_Edition) {
    return p_Edition != Edition::Randomizer && p_Edition != Edition::Essentials;
}

// Every row any owner defines.
inline std::vector<const SettingInfo*> AllRows() {
    return SettingRows({CoreRows(), AiLogRows(), PlaceRows(), QolRows(), TimedRows(), BackupRows(), FootstepsRows(),
                        RandomizerRows()});
}

// Whether the mod shows the row under the group.
inline bool ShowsUnder(const ModSettings& p_Mod, const SettingInfo& p_Info, const SettingGroup& p_Group) {
    return &DisplayGroup(p_Mod, p_Info) == &p_Group;
}

// The section the mod shows the group in; null for a group it never shows.
inline const SettingSection* SettingSectionOf(const ModSettings& p_Mod, const SettingGroup& p_Group) {
    for (const SettingSectionLayout& s_Layout : p_Mod.sections) {
        if (std::find(s_Layout.groups.begin(), s_Layout.groups.end(), &p_Group) != s_Layout.groups.end())
            return s_Layout.section;
    }

    return nullptr;
}

} // namespace fr::test
