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

// One [section]'s key = value pairs from an ini text, as the SDK's mINI reads them: section and key names
// lowercased, surrounding whitespace trimmed, lines starting with ';' or '#' skipped, a later duplicate wins.
// Empty when the section is missing.
std::map<std::string, std::string, std::less<>> IniSection(std::string_view p_Text, std::string_view p_Section);

struct SettingsCopyPlan {
    std::vector<std::pair<std::string, std::string>> write; // key, value: valid, and in both editions' tables
    std::vector<std::string> unknown;                       // keys this build doesn't have (a newer Essentials)
    std::vector<std::string> invalid;                       // values the row can't parse (key names only)
    std::optional<std::string> lastActive;                  // [essentials] last_active
};
// Copies every key in SettingsTableFor(Essentials) except `enabled` that p_EssentialsIni's [settings] has and whose
// value its row parses (ParseSettingBool / ParseSettingNumber / SettingChoiceIndex; a List as is). Values are
// written as Essentials had them.
SettingsCopyPlan PlanSettingsCopy(std::string_view p_EssentialsIni);

// Whether to copy: last_active is present and differs from the value recorded at the last copy.
bool ShouldCopySettings(const std::optional<std::string>& p_LastActive, const std::optional<std::string>& p_Copied);

// The migration notice, as [migration] stores it.
enum class MigrationNotice : uint8_t { None, TurnedOff, RenameFailed, CouldNotRead };
std::string_view MigrationNoticeKey(MigrationNotice p_Notice); // "", "turned_off", "rename_failed", "could_not_read"
MigrationNotice ParseMigrationNotice(std::string_view p_Text); // unknown text: None

} // namespace fr
