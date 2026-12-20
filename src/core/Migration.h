#pragma once

// The pure part of the Randomizer's settings copy from Freelancer Essentials: reading Essentials' settings file,
// deciding which of its values changed since the last copy (against the snapshot the Randomizer keeps in its own
// [migration] section), and the notice that section stores. The Randomizer (RandomizerParts) reads the files and
// writes the copied values, the notice and the snapshot. Neither mod writes, renames or deletes the other's files.

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fr {

struct SettingInfo;

// One [section]'s key = value pairs from an ini text, as the SDK's mINI reads them: a UTF-8 BOM at the start
// skipped, CRLF and LF line ends both read (the '\r' is trimmed as whitespace), section and key names lowercased,
// values kept as written (case included), surrounding whitespace trimmed, lines starting with ';' or '#' skipped
// (mINI keeps '#' lines as keys, but no row key starts with '#'), a later duplicate wins.
// Empty when the section is missing.
std::map<std::string, std::string, std::less<>> IniSection(std::string_view p_Text, std::string_view p_Section);

// The Essentials rows the copy considers: SettingsTableFor(Essentials) without `enabled` and the QolLogs rows, in that
// table's order. A QolLogs key covers fewer features in Essentials than in the Randomizer, so copying it could turn
// off Randomizer logging the player never chose to drop.
std::vector<const SettingInfo*> CopyableSettings();
// The [migration] key holding a setting's snapshot line: "essentials_" + key.
std::string SnapshotKey(std::string_view p_SettingKey);
// The snapshot as the Randomizer read it: setting key (not SnapshotKey) -> value, for the rows that have a line.
using EssentialsSnapshot = std::map<std::string, std::string, std::less<>>;

struct SettingsCopyPlan {
    bool essentialsOn = true;                                       // Essentials' own [settings] enabled
    std::vector<std::pair<std::string, std::string>> write;         // [settings] key, value to copy
    std::vector<std::pair<std::string, std::string>> snapshotWrite; // [migration] SnapshotKey(key), value
    std::vector<std::string> unknown;                               // keys this build doesn't have (a newer Essentials)
    std::vector<std::string> invalid;                               // values the row can't parse (key names only)
};
// essentialsOn: [settings] enabled as ParseSettingBool reads it; absent or unparseable is the default, on. When it is
// off, the plan has no write and no snapshotWrite (unknown and invalid are still filled, for the log).
// For each CopyableSettings row whose key p_EssentialsIni's [settings] has:
// - its value doesn't load (SettingValueLoads): `invalid`; not copied, its snapshot line stays as it is;
// - else, when it isn't SameSettingValue as the snapshot's value (the row's default when the snapshot has no line or
//   a line that doesn't load): `write` (key, value as Essentials had it) and `snapshotWrite` (SnapshotKey(key), same
//   value);
// - else, when the snapshot has no line for it or one that doesn't load: `snapshotWrite` only, so every present row
//   has a line after a plan's lines are written (a row with none compares with the default, and a later release's
//   new default would make the old default Essentials' ini still holds look like the player's change);
// - else: nothing (a plan against the snapshot its own lines made writes nothing).
// A row Essentials' [settings] lacks is skipped (no change known). [settings] keys no edition's table has
// (AllSettings) are `unknown`; keys of Randomizer-only rows are ignored. Other sections are ignored.
SettingsCopyPlan PlanSettingsCopy(std::string_view p_EssentialsIni, const EssentialsSnapshot& p_Snapshot);

// Whether the mod would load p_Value for the row: ParseSettingBool, ParseSettingInt (32-bit, as the mod loads an
// Int row), ParseSettingNumber or SettingChoiceIndex by its type. A Choice checks the Randomizer's choices (the
// copy's destination), even where Essentials offers fewer (lockpick_grant's slow_lockpick). A List row: false, since
// no Essentials row is a List and the copy never needs one.
bool SettingValueLoads(const SettingInfo& p_Info, std::string_view p_Value);

// When the copied values are used, for the copy's log line: the updater's keys (SettingApplies::Now) at once, every
// other key at the next scene load's re-read.
std::string_view CopiedSettingsTiming(const std::vector<std::pair<std::string, std::string>>& p_Write);

// The notice, as [migration] stores it.
enum class MigrationNotice : uint8_t { None, Copied, CouldNotRead };
std::string_view MigrationNoticeKey(MigrationNotice p_Notice); // "", "copied", "could_not_read"
MigrationNotice ParseMigrationNotice(std::string_view p_Text); // unknown text: None

struct MigrationNoticeState {
    MigrationNotice notice = MigrationNotice::None;
    bool seen = false;
};
// What a start-up check found.
enum class CopyOutcome : uint8_t {
    EssentialsGone, // FreelancerEssentials.dll isn't on disk (uninstalled): the snapshot and notice state go
    CouldNotRead,   // its settings file exists but couldn't be read
    NothingToCopy,  // no file, Essentials' own Mod enabled off, or no value changed since the last copy
    Copied,         // at least one value was copied
};
// The notice after a start-up check: EssentialsGone -> none (not seen); CouldNotRead -> CouldNotRead, not seen;
// NothingToCopy -> a CouldNotRead notice cleared, any other kept as it was; Copied -> Copied, not seen.
MigrationNoticeState NextMigrationNotice(MigrationNoticeState p_Current, CopyOutcome p_Outcome);

// The notice's words, as the Randomizer's window callout and safehouse card show them (the Randomizer adds the icon
// and color by tone).
enum class MigrationTone : uint8_t {
    Done,      // Copied
    Attention, // CouldNotRead
};
struct MigrationNoticeCopy {
    MigrationTone tone = MigrationTone::Done;
    std::string_view title;
    std::string_view body;
};
MigrationNoticeCopy MigrationNoticeText(MigrationNotice p_Notice); // None: empty title and body

// Whether the game is starting, so the settings copy may run (assumption A5). At a normal start the game's first
// LoadScene (the main menu) can come before OnEngineInitialized; a mod loaded from the SDK's mod list mid-session
// gets OnEngineInitialized right after Init, with a scene loaded and no LoadScene seen first. So the game is starting
// when a LoadScene came before OnEngineInitialized, or when OnEngineInitialized finds no scene loaded. Game thread.
class GameStartWatch {
public:
    // At the start of every LoadScene. One before OnEngineInitialized means the game is starting.
    void OnLoadScene();
    // At OnEngineInitialized. p_SceneLoaded: the scene context has a scene.
    void OnEngineInitialized(bool p_SceneLoaded);

    // The game is starting: decided by the first of the two calls, then fixed for the session. False before either.
    bool Starting() const { return m_Starting; }
    // A LoadScene came before OnEngineInitialized (for the log).
    bool LoadSceneCameFirst() const { return m_LoadSceneFirst; }

private:
    bool m_EngineInitialized = false;
    bool m_LoadSceneFirst = false;
    bool m_Starting = false;
};

} // namespace fr
