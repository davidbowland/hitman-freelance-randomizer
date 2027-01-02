#include "NewSettings.h"

#include <algorithm>
#include <set>
#include <utility>

namespace fr {

namespace {

bool IsAdvanced(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    return SettingSectionOf(p_Mod, DisplayGroup(p_Mod, p_Info)) == &sections::Advanced;
}

std::set<std::string_view> KeysIn(std::string_view p_Stored) {
    constexpr std::string_view kSpaces = " \t";
    std::set<std::string_view> s_Keys;

    while (!p_Stored.empty()) {
        const size_t s_Comma = std::min(p_Stored.find(','), p_Stored.size());
        std::string_view s_Key = p_Stored.substr(0, s_Comma);
        p_Stored.remove_prefix(std::min(s_Comma + 1, p_Stored.size()));
        s_Key.remove_prefix(std::min(s_Key.find_first_not_of(kSpaces), s_Key.size()));
        s_Keys.insert(s_Key.substr(0, s_Key.find_last_not_of(kSpaces) + 1));
    }

    return s_Keys;
}

bool Contains(const std::vector<const SettingInfo*>& p_Rows, const SettingInfo* p_Info) {
    return std::find(p_Rows.begin(), p_Rows.end(), p_Info) != p_Rows.end();
}

// The switch the row refines, or null when it has none in this mod.
const SettingInfo* ParentOf(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    const std::string_view s_Key = SettingParent(p_Mod, p_Info);
    return s_Key.empty() ? nullptr : FindSetting(p_Mod, s_Key);
}

} // namespace

std::vector<const SettingInfo*> StoredNewSettings(const ModSettings& p_Mod, std::string_view p_Stored) {
    const std::set<std::string_view> s_Keys = KeysIn(p_Stored);
    std::vector<const SettingInfo*> s_New;

    for (const SettingInfo* s_Info : p_Mod.rows) {
        if (s_Keys.contains(s_Info->key) && !IsAdvanced(p_Mod, *s_Info))
            s_New.push_back(s_Info);
    }

    return s_New;
}

std::vector<const SettingInfo*> FindNewSettings(const ModSettings& p_Mod, bool p_ExistingInstall,
                                                const std::function<bool(std::string_view)>& p_InIni,
                                                std::string_view p_Stored) {
    const std::vector<const SettingInfo*> s_Stored = StoredNewSettings(p_Mod, p_Stored);
    const bool s_ConfigWasLoaded =
        p_ExistingInstall && std::any_of(p_Mod.rows.begin(), p_Mod.rows.end(), [&](const SettingInfo* p_Info) {
            return IsAdvanced(p_Mod, *p_Info) && p_InIni(p_Info->key);
        });

    if (!s_ConfigWasLoaded)
        return s_Stored;

    std::vector<const SettingInfo*> s_New;

    for (const SettingInfo* s_Info : p_Mod.rows) {
        if (Contains(s_Stored, s_Info) || (!IsAdvanced(p_Mod, *s_Info) && !p_InIni(s_Info->key)))
            s_New.push_back(s_Info);
    }

    return s_New;
}

std::string NewSettingsText(const std::vector<const SettingInfo*>& p_New) {
    std::string s_Out;

    for (const SettingInfo* s_Info : p_New) {
        if (!s_Out.empty())
            s_Out += ',';

        s_Out += s_Info->key;
    }

    return s_Out;
}

std::vector<NewSettingGroup> ArrangeNewSettings(const ModSettings& p_Mod,
                                                const std::vector<const SettingInfo*>& p_New) {
    std::vector<NewSettingGroup> s_Out;
    std::vector<const SettingInfo*> s_Context; // the switches placed so far

    for (const SettingSectionLayout& s_Section : p_Mod.sections) {
        for (const SettingGroup* s_Group : SettingSectionGroups(p_Mod, *s_Section.section)) {
            NewSettingGroup s_Shown {s_Group, {}, {}};

            for (const SettingInfo* s_Info : SettingGroupRows(p_Mod, *s_Group)) {
                if (!Contains(p_New, s_Info))
                    continue;

                // Every switch above the row: one that is off disables it, or disables the switch under it.
                std::vector<const SettingInfo*> s_Above;

                for (const SettingInfo* s_Switch = ParentOf(p_Mod, *s_Info); s_Switch && !Contains(s_Above, s_Switch);
                     s_Switch = ParentOf(p_Mod, *s_Switch))
                    s_Above.push_back(s_Switch);

                for (auto s_It = s_Above.rbegin(); s_It != s_Above.rend(); ++s_It) {
                    if (Contains(p_New, *s_It) || Contains(s_Context, *s_It))
                        continue;

                    s_Context.push_back(*s_It);
                    s_Shown.rows.push_back({*s_It, false, false});
                }

                s_Shown.rows.push_back({s_Info, true, s_Above.empty() || !Contains(p_New, s_Above.front())});
            }

            if (s_Shown.rows.empty())
                continue;

            s_Shown.heading = s_Group->name;

            if (s_Section.section != &sections::General && !SettingGroupIsSection(p_Mod, *s_Group))
                s_Shown.heading = std::string(s_Section.section->name) + " > " + s_Shown.heading;

            s_Out.push_back(std::move(s_Shown));
        }
    }

    return s_Out;
}

std::string NewSettingsCount(size_t p_Count) {
    return std::to_string(p_Count) + (p_Count == 1 ? " new setting" : " new settings");
}

} // namespace fr
