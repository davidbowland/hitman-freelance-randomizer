#pragma once

// The pure part of the Randomizer's migration from Freelancer Essentials: reading Essentials' settings file,
// deciding which of its values to copy, and the notice the Randomizer's [migration] section stores. The Randomizer
// (RandomizerParts) reads the files, writes the copied values and renames Essentials' DLL (fr::RetireDll).

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fr {

struct SettingInfo;

// One [section]'s key = value pairs from an ini text, as the SDK's mINI reads them: section and key names
// lowercased, surrounding whitespace trimmed, lines starting with ';' or '#' skipped (mINI keeps '#' lines as keys,
// but no row key starts with '#'), a later duplicate wins.
// Empty when the section is missing.
std::map<std::string, std::string, std::less<>> IniSection(std::string_view p_Text, std::string_view p_Section);

struct SettingsCopyPlan {
    std::vector<std::pair<std::string, std::string>> write; // key, value: valid, not the default, in both tables
    std::vector<std::string> unknown;                       // keys this build doesn't have (a newer Essentials)
    std::vector<std::string> invalid;                       // values the row can't parse (key names only)
    std::optional<std::string> lastActive;                  // [essentials] last_active; empty text: absent
};
// Copies every key in SettingsTableFor(Essentials) except `enabled` that p_EssentialsIni's [settings] has, whose
// value SettingValueLoads, and whose value isn't the row's default (IsDefaultSetting: "True" is "true", "20.0" is
// "20"). Essentials writes a default for every key it reads, so only a value differing from it is the player's
// choice; copying the rest would overwrite the Randomizer's own. Values are written as Essentials had them.
SettingsCopyPlan PlanSettingsCopy(std::string_view p_EssentialsIni);

// Whether the mod would load p_Value for the row: ParseSettingBool, ParseSettingInt (32-bit), ParseSettingNumber or
// SettingChoiceIndex by its type. A List row: false, since no Essentials row is a List and the copy never needs one.
bool SettingValueLoads(const SettingInfo& p_Info, std::string_view p_Value);

// Whether to copy: last_active is present and differs from the value recorded at the last copy.
bool ShouldCopySettings(const std::optional<std::string>& p_LastActive, const std::optional<std::string>& p_Copied);

// The migration notice, as [migration] stores it.
enum class MigrationNotice : uint8_t { None, TurnedOff, RenameFailed, CouldNotRead };
std::string_view MigrationNoticeKey(MigrationNotice p_Notice); // "", "turned_off", "rename_failed", "could_not_read"
MigrationNotice ParseMigrationNotice(std::string_view p_Text); // unknown text: None

// The notice after a start-up check. Essentials not loaded: a RenameFailed or CouldNotRead notice is cleared (None),
// since Essentials is gone and nothing is left to do; TurnedOff stays until seen. Essentials loaded: unchanged, as
// the migration attempt that follows overwrites it.
MigrationNotice NoticeAtStart(MigrationNotice p_Current, bool p_EssentialsLoaded);

// The notice's words, as the Randomizer's window callout and safehouse card show them (the Randomizer adds the icon
// and color by tone).
enum class MigrationTone : uint8_t {
    Paused, // Essentials is still installed (paused)
    Done,   // Essentials was turned off
};
struct MigrationNoticeCopy {
    MigrationTone tone = MigrationTone::Paused;
    std::string_view title;
    std::string body;
};
// p_UnknownKeys: some Essentials settings this build doesn't have weren't copied (known only once the settings were
// read, so never added to CouldNotRead). p_Copied: Essentials' settings were copied (this session or an earlier one).
MigrationNoticeCopy MigrationNoticeText(MigrationNotice p_Notice, bool p_UnknownKeys, bool p_Copied);

} // namespace fr
