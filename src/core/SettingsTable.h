#pragma once

// The [settings] keys of the edition's ini (freelancerrandomizer.ini, freelanceressentials.ini, ...) as one table: what
// the overlay's Settings tab draws (section and group, label, help, widget, range) and what
// the host tests check the mod against (every key the mod loads is here, and
// each row's default is what fr::Config{} or fr::RandomizerConfig{} holds). To add a setting: load it in
// FreelancerMod::LoadConfig (a quality-of-life key: FreelancerMod::LoadQolConfig; a randomizer key:
// RandomizerParts::LoadConfig; a footsteps or backup key: GuardConfig.cpp; a where_* key: FreelancerMod::LoadPlaces),
// add a row in SettingsTable.cpp (with an accessor for its fr::Config field, or for a fr::RandomizerConfig field one in
// RandomizerSettings.cpp); the tests fail until both agree.

#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

struct Config;
struct RandomizerConfig;      // RandomizerConfig.h
enum class Edition : uint8_t; // Edition.h

enum class SettingType : uint8_t {
    Bool,   // checkbox; written as true / false
    Int,    // slider; whole numbers
    Number, // slider; snapped to step when step > 0
    Choice, // combo of SettingInfo::choices
    List,   // comma-separated ids or names; text input
};

// The Settings tab's top-level sections, each a heading (never folded) over
// its groups (SettingSectionOf; the groups fold), in the order the tab shows
// them: the ones a player is likeliest to change first, Advanced (logs and
// testing tools) last. General (Mod enabled, Check for updates, Install updates
// automatically) is drawn at the top, without a heading.
enum class SettingSection : uint8_t {
    General,
    WeaponsGear,     // loadout, briefcases, gear slots, free items, supplier, crates, weapon rarity
    Maps,            // map variants, starting locations, doors & locks, possible targets, enforcers
    Guards,          // AI difficulty, guard senses, footsteps, backup guards, sick NPCs
    ObjectivesMoney, // common objectives, prestige cards, showdowns, payouts, loot money
    Safehouse,
    Advanced, // logs, testing tools
    // Essentials only (SettingSectionsFor): the QOL rows by what they touch.
    FreeItems,    // item grants, lockpick grant
    UnownedItems, // NPC item labels, pickup notice
    Weapons,      // long melee weapons, mace, briefcases, sniper rifles
    // Arrange Meeting fix, suspect marks, death penalty, supplier zone, emetic poison spots, New York toilet fix
    MissionsObjectives,
    // Small editions only (Backup Investigations, Loud Footsteps).
    Places,    // "Where it works"
    Backup,    // Backup Investigations' own settings
    Footsteps, // Loud Footsteps' own settings
    Count,
};

// The sub-sections inside the sections, in the order the Settings tab shows
// them (each section's groups together, most used first). A setting that
// refines a switch sits in its switch's section, after it (right under it in
// the same group).
enum class SettingGroup : uint8_t {
    General,
    // Weapons & gear
    Loadout,
    Briefcases, // what the briefcase comes as, long melee weapons in it
    GearSlots,  // a random number of gear slots per campaign
    FreeItems,  // item grants, lockpick grant; Essentials' Free items section shows this group too
    Supplier,
    Crates,      // supply crate items and guns
    Rarity,      // weapon rarity
    WeaponsMisc, // long melee weapons, sniper rifles, mace, guard weapons
    // Maps
    Variants, // map variants (the chances drawn map by map)
    Starts,   // starting locations (blend starts)
    Doors,    // door locks
    Targets,  // target pool
    Enforcers,
    // Guards & AI
    Dials, // AI difficulty
    Senses,
    Footsteps, // heard footsteps, their investigation and ranges
    Backup,    // backup guards
    SickNpcs,  // where NPCs sick from emetic poison throw up
    // Objectives & money
    ClientReqs, // common objectives
    Prestige,   // prestige cards (regular, then showdown)
    Showdowns,  // showdown camera's suspect marks
    Money,      // payouts
    Loot,       // loot money
    Safehouse,
    // Advanced
    Logs,
    Testing, // testing tools: the probes, off by default (two change where 47 starts)
    // Essentials only (DisplayGroup): each its section's one group, under the section's name. No row has one as
    // its group; the Randomizer never shows them.
    EssentialsUnowned,
    EssentialsWeapons,
    EssentialsMissions,
    // Small editions only: the mission types the mod runs in (where_*).
    Places,
    Count,
};

// When a changed value is used. The mod re-reads the whole ini at the next
// scene load (a mission start, a restart or the safehouse) after a change made
// in the menu; only `enabled` decides whether the mod hooks anything at all.
enum class SettingApplies : uint8_t {
    NextLoad,
    Restart,
    // With the next syndicate chosen, without a scene load in between; the one
    // under way keeps what it was chosen with (the common objectives).
    NextSyndicate,
    // The plugin acts on the change as it is written (the updater's switches),
    // even while the mod is off; never marked as waiting.
    Now,
};

struct SettingInfo {
    std::string_view key;
    SettingGroup group;
    std::string_view label; // short, plain English
    std::string_view help;  // what it does, for the Settings tab's help mark
    SettingType type;
    std::string_view def; // the default as the ini holds it
    double min = 0.0;     // Int / Number: the slider's range, and the ini value's at load (LoadSettingNumber)
    double max = 0.0;
    double step = 0.0;        // Number: values snap to multiples of this (0: none)
    bool logScale = false;    // Number: logarithmic slider
    std::string_view choices; // Choice: values separated by '|'
    std::string_view parent;  // the switch this setting refines (drawn under it), or empty (SettingParent)
    SettingApplies applies = SettingApplies::NextLoad;
    std::string_view unit; // shown after a number ("m", "s"), or empty
    // The value fr::Config holds for this key, as ini text (the defaults test
    // compares Config{} with def). Null for a row whose field is in fr::RandomizerConfig (the settings extension's
    // current gives that one) and for a log switch (its topic holds it, LogTopics.h).
    std::string (*current)(const Config&) = nullptr;
    // The key of a Bool row in the same group that, while on, sets this row: the menu draws it disabled, with
    // lockedNote under it ("Set by Even starting locations"). Empty: never locked.
    std::string_view lockedBy;
    std::string_view lockedNote;
    // The label and help in every edition but the Randomizer, for a row whose own words name randomizer features (a
    // log switch, a footstep range); empty: label and help everywhere (SettingLabel, SettingHelp).
    std::string_view soloLabel;
    std::string_view soloHelp;
    // The small editions' own, where the solo words (or the row's own) don't fit them; empty: as Essentials.
    std::string_view smallLabel;
    std::string_view smallHelp;
    // The switch the row refines in the small editions, where that isn't parent; empty: parent.
    std::string_view smallParent;
    // Choice: the menu draws the row as a checkbox (SettingIsCheckbox): its choices are "off" and one other value,
    // written when checked.
    bool checkbox = false;
};

// Every row, in the Randomizer's order.
std::span<const SettingInfo> AllSettings();
// The edition's rows (EditionHas of each row's feature group), in its display order: the Randomizer's in table order;
// the others' section by section, each group's checkboxes A-Z by label (Guards investigate footsteps first) and its
// other rows in their places, a row's refinements right under it in table order. General's rows are all in table order.
// A row whose switch (SettingParent) the edition doesn't have stands on its own.
std::span<const SettingInfo* const> SettingsTableFor(Edition edition);
// SettingsTableFor(BuiltEdition()).
std::span<const SettingInfo* const> SettingsTable();
// The row in the built edition; null when it isn't in it.
const SettingInfo* FindSetting(std::string_view key);
const SettingInfo* FindSettingIn(Edition edition, std::string_view key);
// The group the edition's Settings tab shows the row under: its own group; in Essentials its feature group's
// essentialsGroup, but for General, Logs and Testing rows, which keep theirs.
SettingGroup DisplayGroup(Edition edition, const SettingInfo& info);
// The key of the switch the row refines in the edition, or empty. The edition may not have that switch
// (FindSettingIn is null): the row then stands on its own, never disabled for it.
std::string_view SettingParent(Edition edition, const SettingInfo& info);
// The row's label and help as the edition shows them.
std::string_view SettingLabel(Edition edition, const SettingInfo& info);
std::string_view SettingHelp(Edition edition, const SettingInfo& info);
// The menu draws the row as a checkbox: every Bool, and a Choice with checkbox set.
bool SettingIsCheckbox(const SettingInfo& info);
// A checkbox row's state for its ini text: a Bool's word (SettingBoolOr); a Choice's choice as ResolveChoice reads it
// (text that is none of its choices is the default) is not "off".
bool SettingChecked(const SettingInfo& info, std::string_view text);
// The ini text a checkbox row writes for a state: "true" / "false"; a Choice's other choice / "off".
std::string SettingCheckedValue(const SettingInfo& info, bool on);
// The edition's sections, in the order its tab shows them.
std::span<const SettingSection> SettingSectionsFor(Edition edition);

std::string_view SettingGroupName(SettingGroup group);
// A sentence or two the Settings tab shows under an opened group's heading,
// or empty.
std::string_view SettingGroupIntro(Edition edition, SettingGroup group);
// The section the edition shows the group in; Count for a group it never shows.
SettingSection SettingSectionOf(Edition edition, SettingGroup group);
std::string_view SettingSectionName(Edition edition, SettingSection section);
// As SettingGroupIntro, under an opened section's heading.
std::string_view SettingSectionIntro(Edition edition, SettingSection section);
// The section's groups that hold at least one of the edition's rows, in enum order.
std::vector<SettingGroup> SettingSectionGroups(Edition edition, SettingSection section);
// The tab shows no sub-heading for the group, only the section's. Every edition but the Randomizer: the group is its
// section's only one (every feature section; Essentials' Advanced has two). Randomizer: the section's only group, named
// as the section (General); Safehouse's one group, "Coin, crate, fishing and gear", keeps its fold-out. Groups of a
// section with several always fold.
bool SettingGroupIsSection(Edition edition, SettingGroup group);
// "at the next mission start, ..." / "after restarting the game" / "at once". The small editions' names no safehouse.
std::string_view SettingAppliesTextIn(Edition edition, SettingApplies applies);
// SettingAppliesTextIn(BuiltEdition()).
std::string_view SettingAppliesText(SettingApplies applies);
// When a change to a row with this timing is used while the mod is live or
// off: with the mod off, everything but Now waits for a game restart.
SettingApplies SettingAppliesWhile(SettingApplies applies, bool live);

// The values a Choice offers, in order (its choices).
std::vector<std::string_view> SettingChoices(const SettingInfo& info);
// The index of text among the row's choices (case-insensitive, trimmed), or -1.
int SettingChoiceIndex(const SettingInfo& info, std::string_view text);
// The choice a Choice row's ini text resolves to: the matching choice as the table spells it, or the row's default
// when the text is none of its choices (fellBack set).
struct ResolvedChoice {
    std::string value;
    bool fellBack = false;
};
ResolvedChoice ResolveChoice(const SettingInfo& info, std::string_view text);
// What the menu shows for a choice (the ini keeps the choice itself): plain
// names for variant_force's option ids (the label of their variant_chance_
// row) and for a few settings' choices ("Only gear you already own"), "(off)" for an empty choice, else the choice as
// it is.
std::string SettingChoiceLabel(const SettingInfo& info, std::string_view choice);

// The ini's boolean words (true, 1, yes, on, y / false, 0, no, off, n; any case).
std::optional<bool> ParseSettingBool(std::string_view text);
// The whole text as a finite number (whitespace trimmed, a leading '+' allowed); empty otherwise.
std::optional<double> ParseSettingNumber(std::string_view text);
// ParseSettingNumber rounded to the nearest whole number, as the settings
// window rounds it ("+5", "25.0" and "24.6" are 5, 25 and 25); empty outside
// the 32-bit range.
std::optional<int32_t> ParseSettingInt(std::string_view text);
// Shortest text of a number ("0.35", "5000", "-0.5").
std::string FormatSettingNumber(double value);

// Share and chance settings (door_locks_share_min, crate_gun_chance, ...): the
// ini and the menu hold whole percents (33), fr::RandomizerConfig the fraction (0.33).
double PercentToFraction(double percent);
// The percent of a fraction without float noise (0.07: 7, not 7.000000000000001).
double FractionToPercent(double fraction);
// "33%" for 0.33, for log lines.
std::string PercentText(double fraction);

// The text the menu writes for a number: clamped to [min, max], snapped to
// step, rounded for an Int.
std::string NormalizeSettingNumber(const SettingInfo& info, double value);
// A slider moves over a row's steps: the last step's index (min is step 0,
// max the last), the step nearest a value (clamped), and a step's value.
int SettingStepCount(const SettingInfo& info);
int SettingStepIndex(const SettingInfo& info, double value);
double SettingStepValue(const SettingInfo& info, int index);
// The number a row's text holds, or its default when it holds none.
double SettingNumberOr(const SettingInfo& info, std::string_view text);
bool SettingBoolOr(const SettingInfo& info, std::string_view text);

// What the config load does with a number row's ini text.
enum class SettingNumberFix : uint8_t {
    None,       // in range: the ini text kept (LoadInt may still round the value)
    Clamped,    // outside [min, max]: the nearest end
    NotANumber, // ParseSettingNumber reads no number: the row's default
};
struct LoadedSettingNumber {
    double value = 0.0;
    SettingNumberFix fix = SettingNumberFix::None;
};
// The number the config load reads from an Int or Number row's ini text: within [min, max], not snapped to the step (a
// feature may still round it).
LoadedSettingNumber LoadSettingNumber(const SettingInfo& info, std::string_view text);

// Two ini texts mean the same value for this setting: booleans and numbers
// by value, choices ignoring case, lists as sets of their entries (numbers
// by value, so "03" is "3"; order, spaces and empty entries ignored).
bool SameSettingValue(const SettingInfo& info, std::string_view a, std::string_view b);
bool IsDefaultSetting(const SettingInfo& info, std::string_view text);

// A List of ids the menu draws as checkboxes (a checked box: the id is in the list): client_reqs_exclude (every
// common objective), prestige_exclude (fr::PrestigeExcludeOptions), dials_off (every AI difficulty value,
// fr::DialInfoTable, by its EDifficultyParameter), sensor_dials_off (every guard sense, by its fr::SensorDialTable
// index) and random_loadout_briefcase_exclude (every entry of fr::CaseModels: the briefcase models, the bouquet and
// the bag, by setting id), each with its plain name. Empty for any other setting (a text field). These lists are the
// randomizer's: the four List functions below forward to the settings extension, and without one return empty,
// empty, the text unchanged and true.
struct SettingListOption {
    int32_t id;
    std::string name;
};

// The randomizer's typed parts of the table (src/randomizer/core/RandomizerSettings.cpp).
struct SettingsExtension {
    // The value RandomizerConfig holds for a row with no `current`, as ini text; empty for other keys.
    std::optional<std::string> (*current)(std::string_view p_Key, const RandomizerConfig&);
    std::vector<SettingListOption> (*listOptions)(const SettingInfo&);
    std::set<int32_t> (*listIds)(const SettingInfo&, std::string_view p_Text);
    std::string (*listToggle)(const SettingInfo&, std::string_view p_Text, int32_t p_Id, bool p_On);
    bool (*listLeavesEnough)(const SettingInfo&, const std::set<int32_t>&, const std::set<int32_t>* p_Prestige);
};
// Defined once per DLL (src/editions/*.cpp): the Randomizer's, or null in the other editions. The host tests
// define the Randomizer's.
const SettingsExtension* BuiltSettingsExtension();

// In the order the menu shows them: by name ignoring case (SortSettingListOptions). Only the menu's view:
// the tables they come from keep their own order.
std::vector<SettingListOption> SettingListOptions(const SettingInfo& info);
// Sorts options by name ignoring ASCII case; names equal but for case by id.
void SortSettingListOptions(std::vector<SettingListOption>& options);

// A List's ids (fr::ParseClientReqIds; dials_off: fr::ParseOffList; sensor_dials_off: the table indexes of
// fr::ParseSensorOffList's keys; random_loadout_briefcase_exclude: fr::ParseCaseModelIds; entries that are not one are
// dropped).
std::set<int32_t> SettingListIds(const SettingInfo& info, std::string_view text);
// The List text with id added (on) or removed: "3, 4, 18", or for the
// never-changed lists their names ("EDP_PlayerHitPointsMax, ...", "cone_combat, ...").
std::string SettingListToggle(const SettingInfo& info, std::string_view text, int32_t id, bool on);
// Whether these ids still leave the shuffle enough to pick from (fr::ClientReqExcludeLeavesEnough,
// fr::PrestigeExcludeLeavesEnough, fr::ShowdownPrestigeExcludeLeavesEnough with p_PrestigeExclude, the
// prestige_exclude ids, or its default when null; random_loadout_briefcase_exclude: at least one entry is not
// among them); true for any other setting.
bool SettingListLeavesEnough(const SettingInfo& info, const std::set<int32_t>& ids,
                             const std::set<int32_t>* p_PrestigeExclude = nullptr);
// Whether a saved never-pick list is to be cleared, so that everything is allowed: these ids leave too few to pick
// from (a hand-edited ini, or a minimum raised by an update) and an empty list leaves enough.
bool SettingListMustClear(const SettingInfo& info, const std::set<int32_t>& ids,
                          const std::set<int32_t>* p_PrestigeExclude = nullptr);
// The menu's words for a locked box (an unchecked one that checking would leave too few): its tooltip, and the
// line under the list. random_loadout_briefcase_exclude has its own.
std::string_view SettingListLockedTip(const SettingInfo& info);
std::string_view SettingListLockedFooter(const SettingInfo& info);

} // namespace fr
