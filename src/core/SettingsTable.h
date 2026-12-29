#pragma once

// A [settings] key of a mod's ini (freelancerrandomizer.ini, freelanceressentials.ini, ...) as a row: what the
// overlay's Settings tab draws (group, label, help, widget, range) and what the host tests check the mod against (each
// row's default is what the mod's config starts with). Each row is defined once, by the code that owns the setting, and
// its address identifies it. Which rows a mod has, and its own words for them, is in its ModSettings (ModSettings.h).

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

enum class SettingType : uint8_t {
    Bool,   // checkbox; written as true / false
    Int,    // slider; whole numbers
    Number, // slider; snapped to step when step > 0
    Choice, // combo of SettingInfo::choices
    List,   // comma-separated ids or names; text input
};

// A top-level section of the Settings tab: a heading (never folded) over its groups. Each is a constant its owner
// defines, and its address is what identifies it.
struct SettingSection {
    std::string_view name;
    std::string_view intro; // a sentence or two under the heading, or empty
};

// A sub-section, which folds (SettingGroupIsSection says when not). Defined and identified as a section is. A setting
// that refines a switch sits in its switch's section, after it (right under it in the same group).
struct SettingGroup {
    std::string_view name;
    std::string_view intro; // a sentence or two under the opened heading, or empty
};

namespace sections {

// Mod enabled and the updater's switches: drawn at the top, without a heading.
inline constexpr SettingSection General {"General", {}};
// The logs and testing tools: every mod's last.
inline constexpr SettingSection Advanced {"Advanced",
                                          "For troubleshooting and testing: most players never need to change these."};

} // namespace sections

namespace groups {

inline constexpr SettingGroup General {"General", {}};
// Each mod gives it an intro that names its log file (ModSettings::intros).
inline constexpr SettingGroup Logs {"Logs", {}};

} // namespace groups

// When a changed value is used. The mod re-reads the whole ini at the next
// scene load (a mission start, a restart or the safehouse) after a change made
// in the menu; only `enabled` decides whether the mod hooks anything at all.
enum class SettingApplies : uint8_t {
    NextLoad,
    Restart,
    // With the next syndicate chosen, without a scene load in between; the one
    // under way keeps what it was chosen with.
    NextSyndicate,
    // The plugin acts on the change as it is written (the updater's switches),
    // even while the mod is off; never marked as waiting.
    Now,
};

struct SettingInfo {
    std::string_view key;
    const SettingGroup* group; // a mod may show it under another (DisplayGroup)
    std::string_view label;    // short, plain English
    std::string_view help;     // what it does, for the Settings tab's help mark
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
    // The key of a Bool row in the same group that, while on, sets this row: the menu draws it disabled, with
    // lockedNote under it ("Set by Even starting locations"). Empty: never locked.
    std::string_view lockedBy;
    std::string_view lockedNote;
    // Choice: the menu draws the row as a checkbox (SettingIsCheckbox): its choices are "off" and one other value,
    // written when checked.
    bool checkbox = false;
    // Int: the value is seconds, shown as m:ss (FormatClock) in the menu; the ini keeps plain seconds.
    bool clock = false;
    // The key of a number row in the same group: the two may not both be 0. When the menu writes 0 to one while the
    // other is 0, the other goes to its first step above 0 (NotBothZeroPartnerText). Each names the other. Empty: may
    // be 0 whatever the other rows hold.
    std::string_view notBothZero;
};

// The menu draws the row as a checkbox: every Bool, and a Choice with checkbox set.
bool SettingIsCheckbox(const SettingInfo& info);
// A checkbox row's state for its ini text: a Bool's word (SettingBoolOr); a Choice's choice as ResolveChoice reads it
// (text that is none of its choices is the default) is not "off".
bool SettingChecked(const SettingInfo& info, std::string_view text);
// The ini text a checkbox row writes for a state: "true" / "false"; a Choice's other choice / "off".
std::string SettingCheckedValue(const SettingInfo& info, bool on);
// When a change to a row with this timing is used while the mod is live or
// off: with the mod off, everything but Now waits for a game restart.
SettingApplies SettingAppliesWhile(SettingApplies applies, bool live);

// The values a Choice offers, in order (its choices).
std::vector<std::string_view> SettingChoices(const SettingInfo& info);
// The index of text among the row's choices (case-insensitive, trimmed), or -1.
int SettingChoiceIndex(const SettingInfo& info, std::string_view text);
// The choice a Choice row's ini text resolves to: the matching choice as the row spells it, or the row's default
// when the text is none of its choices (fellBack set).
struct ResolvedChoice {
    std::string value;
    bool fellBack = false;
};
ResolvedChoice ResolveChoice(const SettingInfo& info, std::string_view text);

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
// Seconds as m:ss: 150 is "2:30", 600 is "10:00", -12 is "-0:12".
std::string FormatClock(int seconds);

// Share and chance settings (keys such as ..._share_min and ..._chance): the
// ini and the menu hold whole percents (33), the mod's config the fraction (0.33).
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
// A number row's text as the menu shows it: a clock row's seconds as m:ss, another row's number with its unit ("25 m").
std::string SettingNumberLabel(const SettingInfo& info, std::string_view text);
// The text to write to partner (the row info.notBothZero names, now holding partnerText) when text is written to info:
// partner's step when both would load as 0, else empty (partner stays as it is).
std::optional<std::string> NotBothZeroPartnerText(const SettingInfo& info, std::string_view text,
                                                  const SettingInfo& partner, std::string_view partnerText);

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

// An entry of a List drawn as checkboxes (SettingListRules), with its plain name.
struct SettingListOption {
    int32_t id;
    std::string name;
};
// Sorts options by name ignoring ASCII case; names equal but for case by id.
void SortSettingListOptions(std::vector<SettingListOption>& options);

// A config value as ini text, for the owners' start values (SettingStartValue).
std::string SettingText(bool value);
std::string SettingText(int32_t value);
std::string SettingText(double value);

} // namespace fr
