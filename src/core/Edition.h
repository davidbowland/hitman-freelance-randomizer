#pragma once

// The mod's editions (Freelancer Randomizer and Freelancer Essentials) and the feature groups each holds. Every
// per-edition decision (which settings rows a DLL shows, its names and files) reads this registry; the two edition
// lists in Edition.cpp are the only place that says which edition has which feature.

#include "SettingsTable.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace fr {

enum class Edition : uint8_t { Randomizer, Essentials };

enum class FeatureKind : uint8_t {
    Core,          // the mod itself: Mod enabled, the updater, the QOL features' log switches (QolLogs)
    QualityOfLife, // in every edition
    Randomizer,    // Randomizer only
};

enum class FeatureGroup : uint8_t {
    // Core kind
    Core,    // enabled, check_for_updates, update_channel, auto_update
    QolLogs, // the log switches the QOL features write to (below)
    // Quality of life
    PickupNotice,       // pickup_notice
    NpcItemLabels,      // npc_item_labels, npc_item_labels_range, npc_item_labels_keys, probe_npc_item_labels_all
    SuspectLooks,       // suspect_look_marks
    ArrangeMeetingFix,  // arrange_meeting_fix
    SafehouseCoin,      // safehouse_coin
    DeathPenaltyWaiver, // waive_death_penalty
    ConcealableMace,    // concealable_mace
    BriefcaseMelee,     // long_melee_briefcase
    LegalSniper,        // legal_sniper_rifles
    SupplierSmallZone,  // supplier_small_zone
    FishingScript,      // fishing_script
    SickSpots,          // sick_spot_kills, sick_spot_kill_boost
    ItemGrants,         // grant_coin, grant_fish, grant_lethal_poison, grant_makeshift_explosive
    LockpickGrant,      // lockpick_grant, lockpick_nails
    // Randomizer kind: every row no Core or QOL group lists, by its SettingGroup (FeatureOfSetting).
    Loadout,
    Briefcases,
    FreeItems, // the slow lockpick's lockpick_slow_picks (the rest of SettingGroup::FreeItems is QOL)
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
    Footsteps,
    Backup,
    ClientReqs,
    Prestige,
    Money,
    Loot,
    RandomizerLogs,   // SettingGroup::Logs rows QolLogs doesn't list
    RandomizerProbes, // SettingGroup::Testing rows NpcItemLabels doesn't list
    RandomizerOther,  // a row in General, Showdowns or Safehouse that no Core or QOL group lists (none today)
    Count,
};

struct FeatureGroupInfo {
    FeatureGroup group;
    std::string_view name; // "Pickup notice", for logs and test messages
    FeatureKind kind;
    std::span<const std::string_view> keys; // the [settings] keys it owns (Core, QolLogs and QOL groups only)
    SettingGroup essentialsGroup;           // QOL groups: EssentialsWeapons, EssentialsMissions or Safehouse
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
// The edition that isn't this one: Randomizer for Essentials, Essentials for Randomizer.
Edition OtherEdition(Edition edition);
bool EditionHas(Edition edition, FeatureGroup group);
// The feature group owning a [settings] key: the Core, QolLogs or QOL group listing it, else the Randomizer group
// of its SettingGroup (the map above).
FeatureGroup FeatureOfSetting(const SettingInfo& info);
// "Retail/mods/freelanceressentials.ini": the SDK's settings file, named after the lowercased modName.
std::string SettingsFilePath(Edition edition);
// Whether a loaded peer Randomizer runs its features: not loaded, false; loaded with the export missing (a release
// from before Essentials), true; else the export's answer.
bool PeerRandomizerActive(bool p_Loaded, std::optional<bool> p_Export);

// Defined once per DLL (src/editions/*.cpp); the host tests define it as Randomizer.
Edition BuiltEdition();

} // namespace fr
