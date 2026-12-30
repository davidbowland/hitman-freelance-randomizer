#pragma once

// What one mod's Settings tab holds: which rows (SettingsTable.h) it shows, in which order and groups, and its own
// words where a row's don't fit it. Each mod builds its ModSettings from the rows, groups and words their owners
// define, so a setting is in a mod exactly when its ModSettings lists the row: the mod reads, writes, shows and reports
// no other.

#include "SettingsTable.h"

#include <array>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace fr {

class LogTopic; // LogTopics.h

// A section of the tab and the groups under it, both in the order shown.
struct SettingSectionLayout {
    const SettingSection* section;
    std::vector<const SettingGroup*> groups;
};

// What a mod shows differently from the row itself; an empty (or null) member leaves the row's own.
struct SettingOverride {
    std::string_view key;
    const SettingGroup* group = nullptr;
    std::string_view label {};
    std::string_view help {};
    std::string_view parent {}; // the switch the row refines in this mod
};

// A group's intro in this mod, in place of the group's own.
struct SettingIntroOverride {
    const SettingGroup* group;
    std::string intro;
};

// The menu's plain name for one value of a Choice (the ini keeps the value).
struct SettingChoiceName {
    std::string_view key;
    std::string_view choice;
    std::string_view label;
};

// The menu's words for one timing.
struct SettingTimingWords {
    SettingApplies applies;
    std::string_view when;     // "A change takes effect <at the next mission start>."
    std::string_view waitsFor; // "2 changes wait for <the next mission>."
    std::string_view mark;     // after a changed row's label: "next mission"
    std::string_view
        exception; // the settings that don't wait for the next load, for the tab's first line: "Changes ...
                   // take effect <when>, except <the common objectives, which change with ...> and the
                   // update switches"; empty: not named there
};

// A List whose entries the menu draws as checkboxes (a checked box: the id is in the list).
struct SettingListRules {
    std::string_view key;
    std::vector<SettingListOption> (*options)();         // every entry, each with its plain name
    std::set<int32_t> (*ids)(std::string_view p_Text);   // entries that are no id are dropped
    std::string (*text)(const std::set<int32_t>& p_Ids); // the ini text of these ids
    // Whether these ids in the list leave enough to pick from. p_Other: dependsOn's ids, or null for its default.
    // Null: any ids do.
    bool (*leavesEnough)(const std::set<int32_t>& p_Ids, const std::set<int32_t>* p_Other) = nullptr;
    std::string_view dependsOn {}; // the key of the list whose ids leavesEnough also needs, or empty
    // The words for a locked box (SettingListLockedTip, SettingListLockedFooter): a list with leavesEnough needs them.
    std::string_view lockedTip {};
    std::string_view lockedFooter {};
};

// The ini text of one of the mod's keys now (its row's default when the ini has none); empty for a key the mod doesn't
// have.
using SettingLookup = std::function<std::string(std::string_view p_Key)>;

// p_Values as a lookup; empty for a key it doesn't have. Holds p_Values by reference.
SettingLookup LookupIn(const std::map<std::string, std::string>& p_Values);
// What the config load reads for one of p_Rows from its ini text: a number in its range and rounded, or a boolean; the
// row's default for text that is neither, empty text included. 0 or false for a key p_Rows doesn't have.
int32_t ReadSettingInt(std::span<const SettingInfo> p_Rows, std::string_view p_Key, const SettingLookup& p_Value);
bool ReadSettingBool(std::span<const SettingInfo> p_Rows, std::string_view p_Key, const SettingLookup& p_Value);

// A line the menu shows under a row, worked out from the settings' current values.
struct SettingNote {
    std::string_view key;                              // the row it goes under
    std::string (*text)(const SettingLookup& p_Value); // the line; empty text: none
};

// The value the mod starts with for a key before it reads the ini, as ini text; empty for a key the function's owner
// doesn't have, and for a log switch, which starts as its topic does (SettingStartValueOf). The tests compare it with
// each row's default.
using SettingStartValue = std::optional<std::string> (*)(std::string_view p_Key);

// A row as the mod shows it: its overrides, or the row's own.
struct SettingShown {
    const SettingGroup* group;
    std::string_view label;
    std::string_view help;
    std::string_view parent;
};

// What most of the lookups below answer from, worked out once (IndexSettings), since the menu asks for every row and
// group each frame. Keyed by address, so a lookup compares no keys.
struct SettingsIndex {
    struct Group {
        std::vector<const SettingInfo*> rows;
        bool isSection = false; // SettingGroupIsSection
    };

    std::unordered_map<const SettingInfo*, SettingShown> rows;
    std::unordered_map<const SettingGroup*, Group> groups;
    std::unordered_map<const SettingSection*, std::vector<const SettingGroup*>> sectionGroups;
    std::unordered_map<const SettingInfo*, std::vector<SettingChoiceName>> choiceNames;
    std::unordered_map<const SettingInfo*, SettingListRules> lists;
    std::unordered_map<const SettingInfo*, SettingNote> notes;
    std::array<SettingTimingWords, 4> timings {}; // by SettingApplies
};

struct ModSettings {
    std::vector<const SettingInfo*> rows; // in the order the tab shows them
    std::vector<SettingSectionLayout> sections;
    // A section's only group folds under a heading of its own unless it is named as its section; false: it never does.
    bool foldsLoneGroups = false;
    std::vector<SettingOverride> overrides;
    std::vector<SettingIntroOverride> intros;
    std::vector<SettingChoiceName> choiceNames;
    std::vector<SettingTimingWords> timings; // those the mod has words of its own for, in the order the tab counts them
    std::vector<SettingListRules> lists;
    std::vector<SettingNote> notes;             // at most one per row
    std::vector<LogTopic*> topicsToLoad;        // in the order the mod reads their switches (LoadLogTopics)
    std::vector<LogTopic*> topicsToShow;        // every topic, in the order the "log switches off" line lists them
    std::vector<SettingStartValue> startValues; // one per owner of the mod's rows
    SettingsIndex index;                        // of the members above (IndexSettings)
};

// Fills p_Mod's index. Call it last, once every other member is set, and again after changing one: the lookups below
// read the index, all but FindSetting, SettingGroupIntro and SettingStartValueOf, which read the members.
void IndexSettings(ModSettings& p_Mod);

// The settings of the mod this code is built into. Defined once per DLL (src/editions/*.cpp); the host tests define it
// as the Randomizer's.
const ModSettings& BuiltSettings();

// The owners' rows as one list, in order.
std::vector<const SettingInfo*> SettingRows(std::initializer_list<std::span<const SettingInfo>> p_Owners);

// p_Held in display order, for a mod that doesn't list its order row by row: section by section, group by group. The
// General group keeps p_Held's order. In every other group, the checkboxes go A-Z by label (p_First, a key, ahead of
// them), the other rows keep their places, and a row's refinements come right under it in p_Held's order. A row whose
// switch (SettingParent) the mod doesn't have stands on its own. Reads p_Mod's sections and overrides, so set them
// first, and clear the index of a mod already indexed (p_Mod.index = {}): the switch is looked up in it.
std::vector<const SettingInfo*> ArrangeSettings(const ModSettings& p_Mod, const std::vector<const SettingInfo*>& p_Held,
                                                std::string_view p_First = {});

// The mod's row for a key, or null; the second form looks in the built mod.
const SettingInfo* FindSetting(const ModSettings& p_Mod, std::string_view p_Key);
const SettingInfo* FindSetting(std::string_view p_Key);

// The group the mod shows the row under. This and the three below also take a row the mod doesn't have.
const SettingGroup& DisplayGroup(const ModSettings& p_Mod, const SettingInfo& p_Info);
// The key of the switch the row refines in the mod, or empty. The mod may not have that switch (FindSetting is null):
// the row then stands on its own, never disabled for it.
std::string_view SettingParent(const ModSettings& p_Mod, const SettingInfo& p_Info);
// The row's switch, or one that switch refines in turn, that is off: the row is then disabled. The outermost one, which
// is the first to turn on; null when all are on. p_Value: the ini's text per key, empty for a key with none.
const SettingInfo* SettingOffSwitch(const ModSettings& p_Mod, const SettingInfo& p_Info, const SettingLookup& p_Value);
// How many switches the row is drawn under: its own and those above it, as far as they show in its group.
size_t SettingDepth(const ModSettings& p_Mod, const SettingInfo& p_Info);
// The row's label and help as the mod shows them.
std::string_view SettingLabel(const ModSettings& p_Mod, const SettingInfo& p_Info);
std::string_view SettingHelp(const ModSettings& p_Mod, const SettingInfo& p_Info);

// The section's groups that hold at least one of the mod's rows, in order.
const std::vector<const SettingGroup*>& SettingSectionGroups(const ModSettings& p_Mod, const SettingSection& p_Section);
// The mod's rows under the group, in order.
const std::vector<const SettingInfo*>& SettingGroupRows(const ModSettings& p_Mod, const SettingGroup& p_Group);
// A sentence or two the tab shows under an opened group's heading, or empty.
std::string_view SettingGroupIntro(const ModSettings& p_Mod, const SettingGroup& p_Group);
// The tab shows no sub-heading for the group, only the section's: it is its section's only one, and either the mod
// folds no such group or it is named as the section (foldsLoneGroups). Groups of a section with several always fold.
bool SettingGroupIsSection(const ModSettings& p_Mod, const SettingGroup& p_Group);

// The mod's words for a timing; shared ones for Restart and Now.
const SettingTimingWords& SettingTimingWordsOf(const ModSettings& p_Mod, SettingApplies p_Applies);
// "at the next mission start, ..." / "after restarting the game" / "at once", in the mod's words.
std::string_view SettingAppliesText(const ModSettings& p_Mod, SettingApplies p_Applies);

// What the menu shows for a choice (the ini keeps the choice itself): its plain name when the mod gives it one
// (choiceNames), "(off)" for an empty choice, else the choice as it is.
std::string SettingChoiceLabel(const ModSettings& p_Mod, const SettingInfo& p_Info, std::string_view p_Choice);

// The entries of a List drawn as checkboxes, in the order the menu shows them: by name ignoring case. Empty for any
// other setting (a text field).
std::vector<SettingListOption> SettingListOptions(const ModSettings& p_Mod, const SettingInfo& p_Info);
// The ids in the List's text; empty for any other setting.
std::set<int32_t> SettingListIds(const ModSettings& p_Mod, const SettingInfo& p_Info, std::string_view p_Text);
// The List's text with an id added (on) or removed; the text unchanged for any other setting.
std::string SettingListToggle(const ModSettings& p_Mod, const SettingInfo& p_Info, std::string_view p_Text,
                              int32_t p_Id, bool p_On);
// The key of the list whose ids p_Other must hold in the two functions below, or empty.
std::string_view SettingListDependsOn(const ModSettings& p_Mod, const SettingInfo& p_Info);
// Whether these ids in the list still leave enough to pick from; true for any other setting.
bool SettingListLeavesEnough(const ModSettings& p_Mod, const SettingInfo& p_Info, const std::set<int32_t>& p_Ids,
                             const std::set<int32_t>* p_Other = nullptr);
// Whether a saved never-pick list is to be cleared, so that everything is allowed: these ids leave too few to pick from
// (a hand-edited ini, or a minimum raised by an update) and an empty list leaves enough.
bool SettingListMustClear(const ModSettings& p_Mod, const SettingInfo& p_Info, const std::set<int32_t>& p_Ids,
                          const std::set<int32_t>* p_Other = nullptr);
// The mod's words for a locked box (an unchecked one that checking would leave too few): its tooltip, and the line
// under the list. Empty for a list that gives none.
std::string_view SettingListLockedTip(const ModSettings& p_Mod, const SettingInfo& p_Info);
std::string_view SettingListLockedFooter(const ModSettings& p_Mod, const SettingInfo& p_Info);

// Whether the row has a line under it (notes).
bool SettingHasNote(const ModSettings& p_Mod, const SettingInfo& p_Info);
// The line under the row (notes) for the ini's text per key, or empty for a row without one.
std::string SettingNoteText(const ModSettings& p_Mod, const SettingInfo& p_Info,
                            const std::map<std::string, std::string>& p_Values);

// A log switch's value from its topic (topicsToShow), any other key's from the first of the mod's startValues that has
// it; empty when none does.
std::optional<std::string> SettingStartValueOf(const ModSettings& p_Mod, std::string_view p_Key);

} // namespace fr
