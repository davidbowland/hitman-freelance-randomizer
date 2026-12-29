#pragma once

// The mod's editions (Freelancer Randomizer, Freelancer Essentials, Backup Investigations and Loud Footsteps) and the
// feature groups each holds. Every per-edition decision (which settings rows a DLL shows, its names and files) reads
// this registry; the edition lists in Edition.cpp are the only place that says which edition has which feature.

#include "SettingsTable.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace fr {

// Backup and Footsteps are the small editions (IsSmallEdition): one Randomizer feature each, outside Freelancer too.
enum class Edition : uint8_t { Randomizer, Essentials, Backup, Footsteps };
constexpr size_t kEditionCount = 4;

enum class FeatureKind : uint8_t {
    Core,          // the mod itself: Mod enabled, the updater, the log switches more than one edition has
    Place,         // where a small edition runs: both small editions, never the Randomizer or Essentials
    QualityOfLife, // Randomizer and Essentials
    Essentials,    // Essentials only
    Guards,        // Randomizer and one small edition
    Randomizer,    // Randomizer only
};

enum class FeatureGroup : uint8_t {
    // Core kind
    Core,        // enabled, check_for_updates, update_channel, auto_update; every edition
    QolLogs,     // the log switches only the QOL features, Essentials' gear slots and the Randomizer write to;
                 // Randomizer and Essentials
    MissionLogs, // log_missions; every edition
    AiLogs,      // log_ai_difficulty; every edition but Backup
    // Place kind
    Places, // where_campaign, where_escalations, where_freelancer
    // Quality of life
    PickupNotice,       // pickup_notice
    NpcItemLabels,      // npc_item_labels, npc_item_labels_range, npc_item_labels_keys, probe_npc_item_labels_all
    SuspectLooks,       // suspect_look_marks
    ArrangeMeetingFix,  // arrange_meeting_fix
    SafehouseCoin,      // safehouse_coin
    SupplyCrateCoin,    // supply_crate_coin
    DeathPenaltyWaiver, // waive_death_penalty
    HolsterLongMelee,   // holster_long_melee
    ConcealableMace,    // concealable_mace
    BriefcaseMelee,     // long_melee_briefcase
    LegalSniper,        // legal_sniper_rifles
    SupplierSmallZone,  // supplier_small_zone
    FishingScript,      // fishing_script
    SickSpots,          // sick_spot_kills, sick_spot_kill_boost, new_york_toilet_fix
    ItemGrants,         // grant_coin, grant_fish, grant_lethal_poison, grant_makeshift_explosive
    LockpickGrant,      // lockpick_grant, lockpick_nails
    GearReturn,         // put_gear_away
    // Essentials kind
    GearSlots, // gear_slots (the Randomizer has a number per campaign instead)
    // Guards kind
    Footsteps, // the gait switches and ranges, footsteps_investigate, footsteps_investigate_chance
    Backup,    // backup_guard_chance, backup_guard_delay_min, backup_guard_delay_max, backup_guard_notice
    // Randomizer kind: every row no other group lists, by its SettingGroup (FeatureOfSetting).
    Loadout,
    Briefcases,
    Supplier,
    Crates,
    Rarity,
    WeaponsMisc,
    Variants,
    Starts,
    Doors,
    Targets,
    Enforcers,
    Dials,
    Senses,
    FootstepVariation, // footsteps, footsteps_sigma, footsteps_lean, footsteps_min, footsteps_max
    BackupSwitch,      // backup_guard
    ClientReqs,
    Prestige,
    Money,
    Loot,
    RandomizerLogs,   // SettingGroup::Logs rows no Core group lists
    RandomizerProbes, // SettingGroup::Testing rows NpcItemLabels doesn't list
    RandomizerOther,  // a General, Free items, Showdowns, Safehouse or Sick NPCs row no other group lists (none today)
    Count,
};

struct FeatureGroupInfo {
    FeatureGroup group;
    std::string_view name; // "Pickup notice", for logs and test messages
    FeatureKind kind;
    std::span<const std::string_view> keys; // the [settings] keys it owns (empty: a Randomizer group's come from
                                            // its SettingGroup, FeatureOfSetting)
    const SettingGroup* essentialsGroup;    // QOL and Essentials groups: the group Essentials shows them in
};

struct EditionInfo {
    Edition edition;
    std::string_view displayName;  // "Freelancer Essentials": menu button, window title, notices, bug report
    std::string_view modName;      // "FreelancerEssentials": DLL stem, SDK section, log and file names
    std::string_view manifestName; // "essentials-manifest.json"
    std::span<const FeatureGroup> groups;
};

std::span<const FeatureGroupInfo> FeatureGroups();
const FeatureGroupInfo& FeatureGroupOf(FeatureGroup group);
const EditionInfo& EditionOf(Edition edition);
bool EditionHas(Edition edition, FeatureGroup group);
// Runs the quality-of-life features: Randomizer and Essentials.
bool EditionRunsQol(Edition edition);
// Backup and Footsteps: one Randomizer feature alone, in the mission types the player picks (Places.h).
bool IsSmallEdition(Edition edition);
// The feature group owning a [settings] key: the group listing it, else the group its SettingGroup maps to.
FeatureGroup FeatureOfSetting(const SettingInfo& info);
// "Retail/mods/freelanceressentials.ini": the SDK's settings file, named after the lowercased modName.
std::string SettingsFilePath(Edition edition);
// Whether a loaded peer Randomizer runs its features: not loaded, false; loaded with the export missing (a release
// from before Essentials), true; else the export's answer.
bool PeerRandomizerActive(bool p_Loaded, std::optional<bool> p_Export);

// Whether the built edition's update card may show in the scene now playing: the Randomizer and Essentials in the
// Freelancer safehouse; a small edition at the main menu, or in a mission it runs in (p_RunsHere: its place verdict is
// Run). So the safehouse never shows a small edition's card, nor a mission the other two's.
bool IsUpdateCardScene(Edition built, bool p_Safehouse, bool p_MainMenu, bool p_RunsHere);

// How long each edition's update card, and the Randomizer's settings-copy notice card, show.
inline constexpr double kNoticeCardSeconds = 12.0;
// The gap between one edition's card going away and the next one's showing.
inline constexpr double kUpdateCardGapSeconds = 2.0;

// How long the built edition waits, from picking its update notice, before showing its card, beside these loaded
// editions: every edition's card is in the same place. p_CardSeconds: every card's display time.
// - A small edition: the small editions show theirs in the same scenes, so each loaded one earlier in the enum goes
//   first, for p_CardSeconds plus kUpdateCardGapSeconds.
// - Essentials beside an active Randomizer (p_RandomizerActive; Essentials is paused): both show theirs in the
//   safehouse, and the Randomizer's settings-copy notice card, then its update card, go first:
//   2 × (p_CardSeconds + kUpdateCardGapSeconds). Only the fallback for a Randomizer that can't say when its cards are
//   done (UpdateCardWait).
// - Otherwise zero: the Randomizer's and Essentials' cards show only where a small edition's never does.
double UpdateCardDelaySeconds(Edition built, std::span<const Edition> loadedPeers, double p_CardSeconds,
                              bool p_RandomizerActive);

// An edition's notice cards of this session, for SessionCardsDone.
struct SessionCards {
    bool shown = true;               // it shows cards this session (the Randomizer: on this session)
    bool editionCardPicked = false;  // its own card's turn came (the Randomizer's settings-copy notice), shown or not
    bool editionCardVisible = false; // ... and it is on screen
    bool updatePicked = false;       // its update notice was picked (none to show counts)
    bool updateWaiting = false;      // ... and its card waits for its turn
    bool updateVisible = false;      // ... or is on screen
};
// Whether every card the edition shows this session is over: none shown, or each picked and gone. Until then a later
// card may still come (an updater not settled yet, an install downloading, the copy still at work).
bool SessionCardsDone(const SessionCards& p_Cards);

// A picked update card waiting for its turn, on ImGui's clock (seconds).
class UpdateCardWait {
public:
    // p_Delay: UpdateCardDelaySeconds' answer.
    UpdateCardWait(double p_PickedAt, double p_Delay) : m_PickedAt(p_PickedAt), m_Delay(p_Delay) {}

    // Each frame; true once the card may show. p_PeerDone: the active Randomizer's SessionCardsDone, asked by a paused
    // Essentials (empty: not asked, or a Randomizer from before the answer, so the fixed delay counts). With an
    // answer, the card shows kUpdateCardGapSeconds after it was last seen turning true. p_CardScene: a scene the card
    // shows in is playing; a turn that comes outside one waits for the next. A clock that went back (a new ImGui
    // context) shows it at once.
    bool Due(double p_Now, std::optional<bool> p_PeerDone, bool p_CardScene);

private:
    double m_PickedAt;
    double m_Delay;
    std::optional<double> m_PeerDoneAt;
};

// Defined once per DLL (src/editions/*.cpp); the host tests define it as Randomizer.
Edition BuiltEdition();

} // namespace fr
