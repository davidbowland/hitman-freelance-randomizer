#include "ModSettings.h"

#include "TextNoCase.h"

#include <algorithm>
#include <array>

namespace fr {

namespace {

// The mod's override of a row; null when it has none.
const SettingOverride* OverrideOf(const ModSettings& p_Mod, std::string_view p_Key) {
    const auto s_It = std::find_if(p_Mod.overrides.begin(), p_Mod.overrides.end(),
                                   [p_Key](const SettingOverride& p_Override) { return p_Override.key == p_Key; });
    return s_It != p_Mod.overrides.end() ? &*s_It : nullptr;
}

// The override's text, or the row's own when the mod gives none.
std::string_view WordsOf(const ModSettings& p_Mod, const SettingInfo& p_Info,
                         std::string_view SettingOverride::* p_Member, std::string_view p_Own) {
    const SettingOverride* s_Override = OverrideOf(p_Mod, p_Info.key);
    return s_Override && !(s_Override->*p_Member).empty() ? s_Override->*p_Member : p_Own;
}

const SettingListRules* RulesOf(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    const auto s_It = std::find_if(p_Mod.lists.begin(), p_Mod.lists.end(),
                                   [&](const SettingListRules& p_Rules) { return p_Rules.key == p_Info.key; });
    return s_It != p_Mod.lists.end() ? &*s_It : nullptr;
}

} // namespace

std::vector<const SettingInfo*> SettingRows(std::initializer_list<std::span<const SettingInfo>> p_Owners) {
    std::vector<const SettingInfo*> s_Rows;

    for (const std::span<const SettingInfo> s_Owner : p_Owners) {
        for (const SettingInfo& s_Info : s_Owner)
            s_Rows.push_back(&s_Info);
    }

    return s_Rows;
}

std::vector<const SettingInfo*> ArrangeSettings(const ModSettings& p_Mod, const std::vector<const SettingInfo*>& p_Held,
                                                std::string_view p_First) {
    std::vector<const SettingInfo*> s_Out;

    const auto s_Arrange = [&](const SettingGroup& p_Group) {
        std::vector<const SettingInfo*> s_Rows;

        for (const SettingInfo* s_Info : p_Held) {
            if (&DisplayGroup(p_Mod, *s_Info) == &p_Group)
                s_Rows.push_back(s_Info);
        }

        if (&p_Group == &groups::General) {
            s_Out.insert(s_Out.end(), s_Rows.begin(), s_Rows.end());
            return;
        }

        const auto s_InGroup = [&s_Rows](std::string_view p_Key) {
            return std::any_of(s_Rows.begin(), s_Rows.end(),
                               [p_Key](const SettingInfo* p_Row) { return p_Row->key == p_Key; });
        };
        std::vector<const SettingInfo*> s_Tops;

        for (const SettingInfo* s_Row : s_Rows) {
            const std::string_view s_Parent = SettingParent(p_Mod, *s_Row);

            if (s_Parent.empty() || !s_InGroup(s_Parent))
                s_Tops.push_back(s_Row);
        }

        // The rows that are no checkbox keep their places, and the checkboxes are sorted among theirs.
        std::vector<size_t> s_Places;
        std::vector<const SettingInfo*> s_Sorted;

        for (size_t i = 0; i < s_Tops.size(); ++i) {
            if (SettingIsCheckbox(*s_Tops[i])) {
                s_Places.push_back(i);
                s_Sorted.push_back(s_Tops[i]);
            }
        }

        std::stable_sort(s_Sorted.begin(), s_Sorted.end(), [&](const SettingInfo* a, const SettingInfo* b) {
            const bool s_AFirst = a->key == p_First;
            const bool s_BFirst = b->key == p_First;

            if (s_AFirst || s_BFirst)
                return s_AFirst && !s_BFirst;

            return LessNoCase(SettingLabel(p_Mod, *a), SettingLabel(p_Mod, *b));
        });

        for (size_t i = 0; i < s_Places.size(); ++i)
            s_Tops[s_Places[i]] = s_Sorted[i];

        // A row, then its refinements (each followed by its own).
        const auto s_Append = [&](const auto& p_Self, const SettingInfo* p_Row) -> void {
            s_Out.push_back(p_Row);

            for (const SettingInfo* s_Child : s_Rows) {
                if (SettingParent(p_Mod, *s_Child) == p_Row->key)
                    p_Self(p_Self, s_Child);
            }
        };

        for (const SettingInfo* s_Top : s_Tops)
            s_Append(s_Append, s_Top);
    };

    for (const SettingSectionLayout& s_Section : p_Mod.sections) {
        for (const SettingGroup* s_Group : s_Section.groups)
            s_Arrange(*s_Group);
    }

    return s_Out;
}

const SettingInfo* FindSetting(const ModSettings& p_Mod, std::string_view p_Key) {
    for (const SettingInfo* s_Info : p_Mod.rows) {
        if (s_Info->key == p_Key)
            return s_Info;
    }

    return nullptr;
}

const SettingInfo* FindSetting(std::string_view p_Key) {
    return FindSetting(BuiltSettings(), p_Key);
}

const SettingGroup& DisplayGroup(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    const SettingOverride* s_Override = OverrideOf(p_Mod, p_Info.key);
    return s_Override && s_Override->group ? *s_Override->group : *p_Info.group;
}

std::string_view SettingParent(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    return WordsOf(p_Mod, p_Info, &SettingOverride::parent, p_Info.parent);
}

std::string_view SettingLabel(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    return WordsOf(p_Mod, p_Info, &SettingOverride::label, p_Info.label);
}

std::string_view SettingHelp(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    return WordsOf(p_Mod, p_Info, &SettingOverride::help, p_Info.help);
}

const SettingSection* SettingSectionOf(const ModSettings& p_Mod, const SettingGroup& p_Group) {
    for (const SettingSectionLayout& s_Section : p_Mod.sections) {
        if (std::find(s_Section.groups.begin(), s_Section.groups.end(), &p_Group) != s_Section.groups.end())
            return s_Section.section;
    }

    return nullptr;
}

std::vector<const SettingGroup*> SettingSectionGroups(const ModSettings& p_Mod, const SettingSection& p_Section) {
    std::vector<const SettingGroup*> s_Out;

    for (const SettingSectionLayout& s_Section : p_Mod.sections) {
        if (s_Section.section != &p_Section)
            continue;

        for (const SettingGroup* s_Group : s_Section.groups) {
            if (std::any_of(p_Mod.rows.begin(), p_Mod.rows.end(),
                            [&](const SettingInfo* p_Info) { return &DisplayGroup(p_Mod, *p_Info) == s_Group; }))
                s_Out.push_back(s_Group);
        }
    }

    return s_Out;
}

std::vector<const SettingInfo*> SettingGroupRows(const ModSettings& p_Mod, const SettingGroup& p_Group) {
    std::vector<const SettingInfo*> s_Rows;

    for (const SettingInfo* s_Info : p_Mod.rows) {
        if (&DisplayGroup(p_Mod, *s_Info) == &p_Group)
            s_Rows.push_back(s_Info);
    }

    return s_Rows;
}

std::string_view SettingGroupIntro(const ModSettings& p_Mod, const SettingGroup& p_Group) {
    for (const SettingIntroOverride& s_Intro : p_Mod.intros) {
        if (s_Intro.group == &p_Group)
            return s_Intro.intro;
    }

    return p_Group.intro;
}

bool SettingGroupIsSection(const ModSettings& p_Mod, const SettingGroup& p_Group) {
    const SettingSection* s_Section = SettingSectionOf(p_Mod, p_Group);

    if (!s_Section || SettingSectionGroups(p_Mod, *s_Section).size() != 1)
        return false;

    return !p_Mod.foldsLoneGroups || p_Group.name == s_Section->name;
}

const SettingTimingWords& SettingTimingWordsOf(const ModSettings& p_Mod, SettingApplies p_Applies) {
    for (const SettingTimingWords& s_Words : p_Mod.timings) {
        if (s_Words.applies == p_Applies)
            return s_Words;
    }

    static constexpr SettingTimingWords kNow {SettingApplies::Now, "at once", {}, {}, {}};
    static constexpr SettingTimingWords kRestart {
        SettingApplies::Restart, "after restarting the game", "a game restart", "game restart", {}};
    // Any other timing the mod has no words for: no row of it has that timing.
    static constexpr SettingTimingWords kNextLoad {
        SettingApplies::NextLoad, "at the next mission start", "the next mission", "next mission", {}};

    switch (p_Applies) {
        case SettingApplies::Now: return kNow;
        case SettingApplies::Restart: return kRestart;
        case SettingApplies::NextLoad:
        case SettingApplies::NextSyndicate: break;
    }

    return kNextLoad;
}

std::string_view SettingAppliesText(const ModSettings& p_Mod, SettingApplies p_Applies) {
    return SettingTimingWordsOf(p_Mod, p_Applies).when;
}

std::string SettingChoiceLabel(const ModSettings& p_Mod, const SettingInfo& p_Info, std::string_view p_Choice) {
    for (const SettingChoiceName& s_Name : p_Mod.choiceNames) {
        if (s_Name.key == p_Info.key && s_Name.choice == p_Choice)
            return std::string(s_Name.label);
    }

    return p_Choice.empty() ? std::string("(off)") : std::string(p_Choice);
}

std::vector<SettingListOption> SettingListOptions(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    const SettingListRules* s_Rules = RulesOf(p_Mod, p_Info);

    if (!s_Rules)
        return {};

    std::vector<SettingListOption> s_Options = s_Rules->options();
    SortSettingListOptions(s_Options);
    return s_Options;
}

std::set<int32_t> SettingListIds(const ModSettings& p_Mod, const SettingInfo& p_Info, std::string_view p_Text) {
    const SettingListRules* s_Rules = RulesOf(p_Mod, p_Info);
    return s_Rules ? s_Rules->ids(p_Text) : std::set<int32_t> {};
}

std::string SettingListToggle(const ModSettings& p_Mod, const SettingInfo& p_Info, std::string_view p_Text,
                              int32_t p_Id, bool p_On) {
    const SettingListRules* s_Rules = RulesOf(p_Mod, p_Info);

    if (!s_Rules)
        return std::string(p_Text);

    std::set<int32_t> s_Ids = s_Rules->ids(p_Text);

    if (p_On)
        s_Ids.insert(p_Id);
    else
        s_Ids.erase(p_Id);

    return s_Rules->text(s_Ids);
}

std::string_view SettingListDependsOn(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    const SettingListRules* s_Rules = RulesOf(p_Mod, p_Info);
    return s_Rules ? s_Rules->dependsOn : std::string_view {};
}

bool SettingListLeavesEnough(const ModSettings& p_Mod, const SettingInfo& p_Info, const std::set<int32_t>& p_Ids,
                             const std::set<int32_t>* p_Other) {
    const SettingListRules* s_Rules = RulesOf(p_Mod, p_Info);
    return !s_Rules || !s_Rules->leavesEnough || s_Rules->leavesEnough(p_Ids, p_Other);
}

bool SettingListMustClear(const ModSettings& p_Mod, const SettingInfo& p_Info, const std::set<int32_t>& p_Ids,
                          const std::set<int32_t>* p_Other) {
    return !SettingListLeavesEnough(p_Mod, p_Info, p_Ids, p_Other) &&
           SettingListLeavesEnough(p_Mod, p_Info, {}, p_Other);
}

std::string_view SettingListLockedTip(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    const SettingListRules* s_Rules = RulesOf(p_Mod, p_Info);
    return s_Rules && !s_Rules->lockedTip.empty()
               ? s_Rules->lockedTip
               : "Uncheck another first: the shuffle needs enough left to pick from.";
}

std::string_view SettingListLockedFooter(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    const SettingListRules* s_Rules = RulesOf(p_Mod, p_Info);
    return s_Rules && !s_Rules->lockedFooter.empty()
               ? s_Rules->lockedFooter
               : "The dimmed ones must stay unchecked: the shuffle needs enough left to pick from.";
}

std::optional<std::string> SettingStartValueOf(const ModSettings& p_Mod, std::string_view p_Key) {
    for (const SettingStartValue s_StartValue : p_Mod.startValues) {
        if (std::optional<std::string> s_Value = s_StartValue(p_Key))
            return s_Value;
    }

    return std::nullopt;
}

} // namespace fr
