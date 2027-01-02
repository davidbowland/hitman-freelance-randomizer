#pragma once

// The settings this player has never had: which of the mod's rows are new after an update, how the ini keeps them until
// the player has seen them, and how the New tab shows them.

#include "ModSettings.h"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// The rows a stored list (NewSettingsText) names, in the mod's order, each once. Keys the mod has no row for are
// dropped, and so are the Advanced section's (logs and testing tools are never announced).
std::vector<const SettingInfo*> StoredNewSettings(const ModSettings& p_Mod, std::string_view p_Stored);

// The stored list plus the rows an update added: those the ini lacks, since the config load writes every missing key's
// default. p_InIni: whether [settings] has the key, asked before this start writes any but enabled. Nothing is added
// for a new install, nor when the ini has none of the mod's Advanced rows: the config was then never loaded (the mod
// was off since its first start). The other rows can't tell, as a start with the mod off writes some of them.
std::vector<const SettingInfo*> FindNewSettings(const ModSettings& p_Mod, bool p_ExistingInstall,
                                                const std::function<bool(std::string_view)>& p_InIni,
                                                std::string_view p_Stored);

// The list as the ini stores it: the keys, separated by commas.
std::string NewSettingsText(const std::vector<const SettingInfo*>& p_New);

struct NewSettingRow {
    const SettingInfo* info;
    bool isNew;    // false: a switch a new row needs, shown so it can be turned on there
    bool showHelp; // its help under it: a new row, unless its switch is new too
};

struct NewSettingGroup {
    const SettingGroup* group;
    std::string heading; // "<section> > <group>", or the group's name alone
    std::vector<NewSettingRow> rows;
};

// The New tab's groups in the Settings tab's order, each row once. The switches above a new row that aren't new come
// right before the first new row that needs them, also when the Settings tab has them in another group.
std::vector<NewSettingGroup> ArrangeNewSettings(const ModSettings& p_Mod, const std::vector<const SettingInfo*>& p_New);

// "1 new setting", "2 new settings".
std::string NewSettingsCount(size_t p_Count);

} // namespace fr
