#include "ModSettings.h"

#include "LogTopics.h"
#include "TextNoCase.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace fr {

namespace {

// The mod's override of a row; null when it has none.
const SettingOverride* OverrideOf(const ModSettings& p_Mod, std::string_view p_Key) {
    const auto s_It = std::find_if(p_Mod.overrides.begin(), p_Mod.overrides.end(),
                                   [p_Key](const SettingOverride& p_Override) { return p_Override.key == p_Key; });
    return s_It != p_Mod.overrides.end() ? &*s_It : nullptr;
}

// The row as the mod shows it, from the index; a row the mod doesn't have, or one asked about before the index is built
// (ArrangeSettings), is worked out here.
SettingShown ShownOf(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    if (const auto s_It = p_Mod.index.rows.find(&p_Info); s_It != p_Mod.index.rows.end())
        return s_It->second;

    SettingShown s_Shown {p_Info.group, p_Info.label, p_Info.help, p_Info.parent};

    if (const SettingOverride* s_Override = OverrideOf(p_Mod, p_Info.key)) {
        if (s_Override->group)
            s_Shown.group = s_Override->group;

        if (!s_Override->label.empty())
            s_Shown.label = s_Override->label;

        if (!s_Override->help.empty())
            s_Shown.help = s_Override->help;

        if (!s_Override->parent.empty())
            s_Shown.parent = s_Override->parent;
    }

    return s_Shown;
}

const SettingsIndex::Group* IndexedGroup(const ModSettings& p_Mod, const SettingGroup& p_Group) {
    const auto s_It = p_Mod.index.groups.find(&p_Group);
    return s_It != p_Mod.index.groups.end() ? &s_It->second : nullptr;
}

const SettingListRules* RulesOf(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    const auto s_It = p_Mod.index.lists.find(&p_Info);
    return s_It != p_Mod.index.lists.end() ? &s_It->second : nullptr;
}

size_t TimingIndex(SettingApplies p_Applies) {
    return static_cast<size_t>(p_Applies);
}

const SettingInfo* RowIn(std::span<const SettingInfo> p_Rows, std::string_view p_Key) {
    const auto s_It =
        std::find_if(p_Rows.begin(), p_Rows.end(), [p_Key](const SettingInfo& p_Info) { return p_Info.key == p_Key; });
    return s_It != p_Rows.end() ? &*s_It : nullptr;
}

} // namespace

SettingLookup LookupIn(const std::map<std::string, std::string>& p_Values) {
    return [&p_Values](std::string_view p_Key) {
        const auto s_It = p_Values.find(std::string(p_Key));
        return s_It != p_Values.end() ? s_It->second : std::string();
    };
}

int32_t ReadSettingInt(std::span<const SettingInfo> p_Rows, std::string_view p_Key, const SettingLookup& p_Value) {
    const SettingInfo* s_Info = RowIn(p_Rows, p_Key);
    return s_Info ? static_cast<int32_t>(std::round(LoadSettingNumber(*s_Info, p_Value(p_Key)).value)) : 0;
}

bool ReadSettingBool(std::span<const SettingInfo> p_Rows, std::string_view p_Key, const SettingLookup& p_Value) {
    const SettingInfo* s_Info = RowIn(p_Rows, p_Key);
    return s_Info && SettingBoolOr(*s_Info, p_Value(p_Key));
}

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

void IndexSettings(ModSettings& p_Mod) {
    // ShownOf answers from an index the mod already has: without one it works each row out again.
    p_Mod.index = {};
    SettingsIndex s_Index;

    for (const SettingInfo* s_Info : p_Mod.rows) {
        const SettingShown s_Shown = ShownOf(p_Mod, *s_Info);
        s_Index.rows.emplace(s_Info, s_Shown);
        s_Index.groups[s_Shown.group].rows.push_back(s_Info);
    }

    for (const SettingSectionLayout& s_Section : p_Mod.sections) {
        std::vector<const SettingGroup*>& s_Held = s_Index.sectionGroups[s_Section.section];

        for (const SettingGroup* s_Group : s_Section.groups) {
            if (!s_Index.groups[s_Group].rows.empty())
                s_Held.push_back(s_Group);
        }

        if (s_Held.size() != 1)
            continue;

        for (const SettingGroup* s_Group : s_Section.groups)
            s_Index.groups[s_Group].isSection = !p_Mod.foldsLoneGroups || s_Group->name == s_Section.section->name;
    }

    for (const SettingChoiceName& s_Name : p_Mod.choiceNames) {
        if (const SettingInfo* s_Info = FindSetting(p_Mod, s_Name.key))
            s_Index.choiceNames[s_Info].push_back(s_Name);
    }

    for (const SettingListRules& s_Rules : p_Mod.lists) {
        if (const SettingInfo* s_Info = FindSetting(p_Mod, s_Rules.key))
            s_Index.lists.emplace(s_Info, s_Rules);
    }

    for (const SettingNote& s_Note : p_Mod.notes) {
        if (const SettingInfo* s_Info = FindSetting(p_Mod, s_Note.key))
            s_Index.notes.emplace(s_Info, s_Note);
    }

    const auto s_SetTiming = [&s_Index](const SettingTimingWords& p_Words) {
        s_Index.timings[TimingIndex(p_Words.applies)] = p_Words;
    };
    const SettingTimingWords s_NextLoad {
        SettingApplies::NextLoad, "at the next mission start", "the next mission", "next mission", {}};
    s_SetTiming(s_NextLoad);
    s_SetTiming({SettingApplies::Restart, "after restarting the game", "a game restart", "game restart", {}});
    s_SetTiming({SettingApplies::Now, "at once", {}, {}, {}});
    // A mod with no words for it has no row with that timing; it counts as the next load.
    s_Index.timings[TimingIndex(SettingApplies::NextSyndicate)] = s_NextLoad;

    for (const SettingTimingWords& s_Words : p_Mod.timings)
        s_SetTiming(s_Words);

    p_Mod.index = std::move(s_Index);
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
    return *ShownOf(p_Mod, p_Info).group;
}

std::string_view SettingParent(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    return ShownOf(p_Mod, p_Info).parent;
}

const SettingInfo* SettingOffSwitch(const ModSettings& p_Mod, const SettingInfo& p_Info, const SettingLookup& p_Value) {
    const SettingInfo* s_Off = nullptr;

    for (const SettingInfo* s_Switch = FindSetting(p_Mod, SettingParent(p_Mod, p_Info)); s_Switch;
         s_Switch = FindSetting(p_Mod, SettingParent(p_Mod, *s_Switch))) {
        if (!SettingChecked(*s_Switch, p_Value(s_Switch->key)))
            s_Off = s_Switch;
    }

    return s_Off;
}

size_t SettingDepth(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    size_t s_Depth = 0;

    for (const SettingInfo* s_Switch = FindSetting(p_Mod, SettingParent(p_Mod, p_Info));
         s_Switch && &DisplayGroup(p_Mod, *s_Switch) == &DisplayGroup(p_Mod, p_Info);
         s_Switch = FindSetting(p_Mod, SettingParent(p_Mod, *s_Switch)))
        ++s_Depth;

    return s_Depth;
}

std::string_view SettingLabel(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    return ShownOf(p_Mod, p_Info).label;
}

std::string_view SettingHelp(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    return ShownOf(p_Mod, p_Info).help;
}

const std::vector<const SettingGroup*>& SettingSectionGroups(const ModSettings& p_Mod,
                                                             const SettingSection& p_Section) {
    static const std::vector<const SettingGroup*> s_None;
    const auto s_It = p_Mod.index.sectionGroups.find(&p_Section);
    return s_It != p_Mod.index.sectionGroups.end() ? s_It->second : s_None;
}

const std::vector<const SettingInfo*>& SettingGroupRows(const ModSettings& p_Mod, const SettingGroup& p_Group) {
    static const std::vector<const SettingInfo*> s_None;
    const SettingsIndex::Group* s_Group = IndexedGroup(p_Mod, p_Group);
    return s_Group ? s_Group->rows : s_None;
}

std::string_view SettingGroupIntro(const ModSettings& p_Mod, const SettingGroup& p_Group) {
    for (const SettingIntroOverride& s_Intro : p_Mod.intros) {
        if (s_Intro.group == &p_Group)
            return s_Intro.intro;
    }

    return p_Group.intro;
}

bool SettingGroupIsSection(const ModSettings& p_Mod, const SettingGroup& p_Group) {
    const SettingsIndex::Group* s_Group = IndexedGroup(p_Mod, p_Group);
    return s_Group && s_Group->isSection;
}

const SettingTimingWords& SettingTimingWordsOf(const ModSettings& p_Mod, SettingApplies p_Applies) {
    return p_Mod.index.timings[TimingIndex(p_Applies)];
}

std::string_view SettingAppliesText(const ModSettings& p_Mod, SettingApplies p_Applies) {
    return SettingTimingWordsOf(p_Mod, p_Applies).when;
}

std::string SettingChoiceLabel(const ModSettings& p_Mod, const SettingInfo& p_Info, std::string_view p_Choice) {
    if (const auto s_Names = p_Mod.index.choiceNames.find(&p_Info); s_Names != p_Mod.index.choiceNames.end()) {
        for (const SettingChoiceName& s_Name : s_Names->second) {
            if (s_Name.choice == p_Choice)
                return std::string(s_Name.label);
        }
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
    return s_Rules ? s_Rules->lockedTip : std::string_view {};
}

std::string_view SettingListLockedFooter(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    const SettingListRules* s_Rules = RulesOf(p_Mod, p_Info);
    return s_Rules ? s_Rules->lockedFooter : std::string_view {};
}

bool SettingHasNote(const ModSettings& p_Mod, const SettingInfo& p_Info) {
    return p_Mod.index.notes.contains(&p_Info);
}

std::string SettingNoteText(const ModSettings& p_Mod, const SettingInfo& p_Info,
                            const std::map<std::string, std::string>& p_Values) {
    const auto s_Note = p_Mod.index.notes.find(&p_Info);

    if (s_Note == p_Mod.index.notes.end())
        return {};

    return s_Note->second.text([&](std::string_view p_Key) {
        if (const auto s_It = p_Values.find(std::string(p_Key)); s_It != p_Values.end())
            return s_It->second;

        const SettingInfo* s_Info = FindSetting(p_Mod, p_Key);
        return s_Info ? std::string(s_Info->def) : std::string();
    });
}

std::optional<std::string> SettingStartValueOf(const ModSettings& p_Mod, std::string_view p_Key) {
    for (const LogTopic* const s_Topic : p_Mod.topicsToShow) {
        if (s_Topic->Key() == p_Key)
            return SettingText(LogTopic::kOnByDefault);
    }

    for (const SettingStartValue s_StartValue : p_Mod.startValues) {
        if (std::optional<std::string> s_Value = s_StartValue(p_Key))
            return s_Value;
    }

    return std::nullopt;
}

} // namespace fr
