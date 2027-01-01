#pragma once

// The pure part of the Randomizer's settings copies from the other mods, and the notice about them. The Randomizer keeps
// what it needs to know in its own [migration] section.
// At each game start, the values that changed since the last copy, against a snapshot per mod: from Freelancer
// Essentials, from Backup Investigations or Loud Footsteps while that one is off, and from Personalized Timers, on or
// off (the three small editions).
// The Randomizer (RandomizerMod) reads the files and writes the copied values, the notice and the snapshots. No mod
// writes, renames or deletes another's files.

#include "Edition.h"
#include "ModSettings.h"

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fr {

// One [section]'s key = value pairs from an ini text, as the SDK's mINI reads them: a UTF-8 BOM at the start
// skipped, CRLF and LF line ends both read (the '\r' is trimmed as whitespace), section and key names lowercased,
// values kept as written (case included), surrounding whitespace trimmed, lines starting with ';' or '#' skipped
// (mINI keeps '#' lines as keys, but no row key starts with '#'), a later duplicate wins.
// Empty when the section is missing.
std::map<std::string, std::string, std::less<>> IniSection(std::string_view p_Text, std::string_view p_Section);

// The Essentials rows the copy considers: EssentialsSettings' rows without `enabled` and the log rows, in their order.
// A log key covers fewer features in Essentials than in the Randomizer, so copying it could turn off Randomizer logging
// the player never chose to drop. The Randomizer has each row under the same key, except the gear slot number
// (gear_slots), which PlanSettingsCopy converts.
std::vector<const SettingInfo*> CopyableSettings();
// The [migration] key holding an Essentials setting's snapshot line: "essentials_" + key.
std::string SnapshotKey(std::string_view p_SettingKey);
// A snapshot as the Randomizer read it: setting key (not the [migration] key) -> value, for the rows that have a line.
using SettingsSnapshot = std::map<std::string, std::string, std::less<>>;

struct SettingsCopyPlan {
    bool essentialsOn = true;                                       // Essentials' own [settings] enabled
    std::vector<std::pair<std::string, std::string>> write;         // [settings] key, value to copy
    std::vector<std::pair<std::string, std::string>> snapshotWrite; // [migration] SnapshotKey(key), value
    std::vector<std::string> unknown;                               // keys this build doesn't have (a newer Essentials)
    std::vector<std::string> invalid;                               // values the row can't parse (key names only)
};
// essentialsOn: [settings] enabled as ParseSettingBool reads it; absent or unparseable is the default, on. When it is
// off, the plan has no write and no snapshotWrite (unknown and invalid are still filled, for the log).
// For each CopyableSettings row whose key p_EssentialsIni's [settings] has, a number outside its row's range, in the
// settings or in the snapshot, standing for the nearest end (LoadSettingNumber):
// - its value doesn't load (SettingValueLoads): `invalid`; not copied, its snapshot line stays as it is;
// - else, when it isn't SameSettingValue as the snapshot's value (the row's default when the snapshot has no line or
//   a line that doesn't load): `write` (key, value as Essentials would load it: its own text, or the end it stands for)
//   and `snapshotWrite` (SnapshotKey(key), same value);
// - else, when the snapshot has no line for it or one that doesn't load: `snapshotWrite` only, so every present row
//   has a line after a plan's lines are written (a row with none compares with the default, and a later release's
//   new default would make the old default Essentials' ini still holds look like the player's change);
// - else: nothing (a plan against the snapshot its own lines made writes nothing).
// The update switches (SettingApplies::Now) only while p_Snapshot is empty (the first copy: the player moving from
// Essentials to the Randomizer); after it they are left out, so each mod keeps its own.
// The gear slot number (gear_slots) is compared and snapshotted as any other row, but its `write` is the Randomizer's
// settings instead of its own key:
// - kGearSlotsGameOwn: random_gear_slots false alone (the player's range stays);
// - any other number: random_gear_slots_min and random_gear_slots_max both the number (ClampGearSlots), then
//   random_gear_slots true, so the Randomizer never gives a random number in place of the flat one.
// A row Essentials' [settings] lacks is skipped (no change known). [settings] keys no mod has
// are `unknown`; keys of rows the copy leaves out are ignored. Other sections are ignored.
SettingsCopyPlan PlanSettingsCopy(std::string_view p_EssentialsIni, const SettingsSnapshot& p_Snapshot);

// The [migration] flag an earlier release set once it had copied a small edition's settings, its only copy:
// "backup_copied" or "footsteps_copied". Empty for the other editions, Personalized Timers included: no release set one
// for it, and an empty key is never read, written or removed. PlanSmallCopy reads it, then the Randomizer removes it.
std::string_view CopiedFlagKey(Edition p_Small);

// The Randomizer's own switch for a small edition's feature, which the copy never writes: "backup_guard", "footsteps"
// or "timed_objectives". Empty for the other editions.
std::string_view RandomizerSwitchOf(Edition p_Small);

// The small edition's rows the copy considers: its feature's rows (BackupRows, FootstepsRows or
// TimedRows), in its tab's order.
// Never `enabled`, where it works, the logs or the updater's keys; the Randomizer's own switches (RandomizerSwitchOf)
// are not among a small edition's rows.
std::vector<const SettingInfo*> SmallCopyableSettings(Edition p_Small);
// The [migration] key holding a small edition's snapshot line: "backup_", "footsteps_" or "timers_" + key. Empty
// for the other editions.
std::string SmallSnapshotKey(Edition p_Small, std::string_view p_SettingKey);

struct SmallCopyPlan {
    bool modOn = true;                                              // its own [settings] enabled
    bool copies = false;                                            // its settings move over (see below)
    std::vector<std::pair<std::string, std::string>> write;         // [settings] key, value as the small mod loads it
    std::vector<std::pair<std::string, std::string>> snapshotWrite; // [migration] SmallSnapshotKey(key), value
    std::vector<std::string> invalid;                               // values the row can't parse (key names only)
    bool dropFlag = false;                                          // remove CopiedFlagKey's line (see below)
};
// The copy from a small edition, p_Small, given its settings file's text and its snapshot. Settings live in one place
// at a time: while the mod runs (p_Loaded and its own enabled on, modOn as PlanSettingsCopy's essentialsOn) it keeps
// them and nothing is copied (copies false). Once it is off (not loaded, or enabled off), copies is true and the plan
// is PlanSettingsCopy's, for SmallCopyableSettings' rows alone (no `unknown`). Personalized Timers never runs beside an
// active Randomizer (WorksOutsideFreelancer is false), so its copies is always true.
// p_CopiedBefore (CopiedFlagKey is true: an earlier release copied once, with no snapshot), on or off: a row with no
// loadable snapshot line is seeded, a snapshotWrite of the small mod's value and no write, so what that copy took (or
// the player changed in the Randomizer since) isn't copied again. dropFlag: p_CopiedBefore, and every row its
// [settings] has holds a loadable line or gets one from this plan (a value that doesn't load keeps the flag).
// p_Randomizer: the Randomizer's [settings] now (empty text: no value, so the row's default). Two rows that may not both
// be 0 (SettingInfo::notBothZero): when a copied 0 would meet the Randomizer's own 0, the small mod's value of the other
// row (its default when absent or not loadable) is written too, ahead of the 0. Otherwise the Randomizer's other value
// stays. That extra write adds no snapshot line: the lines hold the small mod's own values, which it doesn't change.
SmallCopyPlan PlanSmallCopy(Edition p_Small, std::string_view p_Ini, const SettingsSnapshot& p_Snapshot,
                            bool p_CopiedBefore, bool p_Loaded, const SettingLookup& p_Randomizer);
// Every [migration] line the small mod's copies keep: its snapshot lines and CopiedFlagKey. The Randomizer removes
// them all once the small mod's settings file is gone, so a reinstall starts afresh.
std::vector<std::string> SmallCopyLines(Edition p_Small);

// Whether the mod would load p_Value for the row, not its default: ParseSettingBool, ParseSettingNumber (any number;
// one outside the row's range loads as the nearest end) or SettingChoiceIndex by its type. A List row: false, since no
// Essentials row is a List and the copy never needs one.
bool SettingValueLoads(const SettingInfo& p_Info, std::string_view p_Value);

// When the copied values are used, for the copy's log line: the updater's keys (SettingApplies::Now) at once, every
// other key at the next scene load's re-read.
std::string_view CopiedSettingsTiming(const std::vector<std::pair<std::string, std::string>>& p_Write);

// The notice, as [migration] stores it: Essentials' kinds, then the small mods', which name the mods in notice_mods.
enum class MigrationNotice : uint8_t { None, Copied, CouldNotRead, CopiedSmall, CouldNotReadSmall };
// "", "copied", "could_not_read", "copied_small", "could_not_read_small"
std::string_view MigrationNoticeKey(MigrationNotice p_Notice);
MigrationNotice ParseMigrationNotice(std::string_view p_Text); // unknown text: None
// Copied and CouldNotRead: gone with Essentials.
bool IsEssentialsNotice(MigrationNotice p_Notice);

struct MigrationNoticeState {
    MigrationNotice notice = MigrationNotice::None;
    bool seen = false;
    // The small mods a small notice is about, in enum order; empty for any other notice.
    std::vector<Edition> mods = {};
    // CopiedSmall: those of mods whose Randomizer switch (RandomizerSwitchOf) was off when the notice was made.
    std::vector<Edition> switchedOff = {};

    bool operator==(const MigrationNoticeState&) const = default;
};
// notice_mods and notice_off (switchedOff): the mods' modNames, "BackupInvestigations, LoudFootsteps".
std::string NoticeModsText(std::span<const Edition> p_Mods);
// The notice from [migration]'s notice, notice_seen, notice_mods and notice_off. Names that aren't
// a small edition's are skipped; a small notice left with no mod is None.
MigrationNoticeState LoadedMigrationNotice(std::string_view p_Notice, bool p_Seen, std::string_view p_Mods,
                                           std::string_view p_Off);

// What a start-up check of Freelancer Essentials found.
enum class CopyOutcome : uint8_t {
    EssentialsGone, // FreelancerEssentials.dll isn't on disk (uninstalled): the snapshot and its notice go
    CouldNotRead,   // its settings file exists but couldn't be read
    NothingToCopy,  // no file, Essentials' own Mod enabled off, or no value changed since the last copy
    Copied,         // at least one value was copied
};
// What one start's checks found so far.
struct StartResults {
    std::optional<CopyOutcome> essentials; // empty: not checked, or no answer (its notice stays)
    std::vector<Edition> smallCopied;      // at least one value was copied
    std::vector<Edition> smallOff;         // those copied whose Randomizer switch is off
    std::vector<Edition> smallUnread;      // its settings file couldn't be read
    bool smallDone = false;                // every small mod was checked
};
// The one notice a start posts (not seen), the first of: Essentials could not be read, Essentials copied, the small mods
// that could not be read, the small mods copied. None: nothing copied and nothing failed.
MigrationNoticeState StartNotice(const StartResults& p_Results);
// The stored notice after a start's results: StartNotice's when it has one. Otherwise p_Current, cleared when it no
// longer holds: an Essentials notice when Essentials is gone, CouldNotRead when Essentials was read, CouldNotReadSmall
// when smallDone. Any other stays until seen.
MigrationNoticeState NextMigrationNotice(const MigrationNoticeState& p_Current, const StartResults& p_Results);

// The notice's words, as the Randomizer's window callout and safehouse card show them (the Randomizer adds the icon
// and color by tone).
enum class MigrationTone : uint8_t {
    Done,      // Copied, CopiedSmall
    Attention, // CouldNotRead, CouldNotReadSmall
};
struct MigrationNoticeCopy {
    MigrationTone tone = MigrationTone::Done;
    std::string title;
    std::string body;
};
// CopiedSmall says the mods are off, unless Personalized Timers, which may be on, is among them. It adds a sentence for
// each switched-off mod, naming the switch by its label in the Settings tab. None: empty title and body.
MigrationNoticeCopy MigrationNoticeText(const MigrationNoticeState& p_State);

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

    // Both came: every start-up mod has loaded, so the other mods can be looked for.
    bool BothSeen() const { return m_EngineInitialized && m_LoadSceneSeen; }
    // The game is starting: decided by the first of the two calls, then fixed for the session. False before either.
    bool Starting() const { return m_Starting; }
    // A LoadScene came before OnEngineInitialized (for the log).
    bool LoadSceneCameFirst() const { return m_LoadSceneFirst; }

private:
    bool m_EngineInitialized = false;
    bool m_LoadSceneSeen = false;
    bool m_LoadSceneFirst = false;
    bool m_Starting = false;
};

} // namespace fr
