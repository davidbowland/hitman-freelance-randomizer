#include "Edition.h"
#include "Scene.h"

#include <algorithm>
#include <array>

namespace fr {

namespace {

using FG = FeatureGroup;
using K = FeatureKind;
using SG = SettingGroup;

constexpr size_t kGroupCount = static_cast<size_t>(FG::Count);

// The [settings] keys of the groups that list theirs. Every other row belongs to a Randomizer group through its
// SettingGroup, so a new row left out of these stays hidden from the other editions.
constexpr std::array<std::string_view, 4> kCoreKeys {"enabled", "check_for_updates", "update_channel", "auto_update"};
// The log switches whose topics the QOL features write to, and no small edition does.
constexpr std::array<std::string_view, 6> kQolLogKeys {
    "log_loadout",         // pickup notice, NPC item labels, suspect marks, free items, lockpick grant, gear put away
    "log_weapons",         // holsterable long melee weapons and mace, long melee briefcases, legal sniper rifles
    "log_supplier_crates", // small supplier zone
    "log_prestige_cards",  // Arrange Meeting fix
    "log_money",           // death penalty waiver
    "log_safehouse",       // bird's nest coin, supply crate coin, fishing script, gear slots
};
constexpr std::array<std::string_view, 1> kMissionLogKeys {"log_missions"}; // level loads, which features run
// AI difficulty rolls, footsteps, emetic poison spots, New York toilet fix.
constexpr std::array<std::string_view, 1> kAiLogKeys {"log_ai_difficulty"};
constexpr std::array<std::string_view, 3> kPlacesKeys {"where_campaign", "where_escalations", "where_freelancer"};
constexpr std::array<std::string_view, 1> kPickupNoticeKeys {"pickup_notice"};
constexpr std::array<std::string_view, 4> kNpcItemLabelsKeys {"npc_item_labels", "npc_item_labels_range",
                                                              "npc_item_labels_keys", "probe_npc_item_labels_all"};
constexpr std::array<std::string_view, 1> kSuspectLooksKeys {"suspect_look_marks"};
constexpr std::array<std::string_view, 1> kArrangeMeetingFixKeys {"arrange_meeting_fix"};
constexpr std::array<std::string_view, 1> kSafehouseCoinKeys {"safehouse_coin"};
constexpr std::array<std::string_view, 1> kSupplyCrateCoinKeys {"supply_crate_coin"};
constexpr std::array<std::string_view, 1> kDeathPenaltyWaiverKeys {"waive_death_penalty"};
constexpr std::array<std::string_view, 1> kHolsterLongMeleeKeys {"holster_long_melee"};
constexpr std::array<std::string_view, 1> kConcealableMaceKeys {"concealable_mace"};
constexpr std::array<std::string_view, 1> kBriefcaseMeleeKeys {"long_melee_briefcase"};
constexpr std::array<std::string_view, 1> kLegalSniperKeys {"legal_sniper_rifles"};
constexpr std::array<std::string_view, 1> kSupplierSmallZoneKeys {"supplier_small_zone"};
constexpr std::array<std::string_view, 1> kFishingScriptKeys {"fishing_script"};
constexpr std::array<std::string_view, 3> kSickSpotsKeys {"sick_spot_kills", "sick_spot_kill_boost",
                                                          "new_york_toilet_fix"};
constexpr std::array<std::string_view, 4> kItemGrantsKeys {"grant_coin", "grant_fish", "grant_lethal_poison",
                                                           "grant_makeshift_explosive"};
constexpr std::array<std::string_view, 2> kLockpickGrantKeys {"lockpick_grant", "lockpick_nails"};
constexpr std::array<std::string_view, 1> kGearReturnKeys {"put_gear_away"};
constexpr std::array<std::string_view, 1> kGearSlotsKeys {"gear_slots"};
// What Loud Footsteps shows: not the feature's switch (its Mod enabled is that) or the per-mission variation.
constexpr std::array<std::string_view, 14> kFootstepsKeys {"footsteps_walk",
                                                           "footsteps_walk_slow",
                                                           "footsteps_run",
                                                           "footsteps_crouch_walk",
                                                           "footsteps_crouch_walk_slow",
                                                           "footsteps_crouch_run",
                                                           "footsteps_walk_range",
                                                           "footsteps_walk_slow_range",
                                                           "footsteps_run_range",
                                                           "footsteps_crouch_walk_range",
                                                           "footsteps_crouch_walk_slow_range",
                                                           "footsteps_crouch_run_range",
                                                           "footsteps_investigate",
                                                           "footsteps_investigate_chance"};
// What Backup Investigations shows: not the feature's switch.
constexpr std::array<std::string_view, 4> kBackupKeys {"backup_guard_chance", "backup_guard_delay_min",
                                                       "backup_guard_delay_max", "backup_guard_notice"};
constexpr std::array<std::string_view, 5> kFootstepVariationKeys {"footsteps", "footsteps_sigma", "footsteps_lean",
                                                                  "footsteps_min", "footsteps_max"};
constexpr std::array<std::string_view, 1> kBackupSwitchKeys {"backup_guard"};

// In enum order (checked below), so FeatureGroupOf indexes it. Only the QOL and Essentials groups have an
// Essentials group (SettingGroup::Count, unused, in the others).
constexpr std::array<FeatureGroupInfo, kGroupCount> kGroups {{
    {FG::Core, "Core", K::Core, kCoreKeys, SG::Count},
    {FG::QolLogs, "QOL logs", K::Core, kQolLogKeys, SG::Count},
    {FG::MissionLogs, "Mission logs", K::Core, kMissionLogKeys, SG::Count},
    {FG::AiLogs, "AI logs", K::Core, kAiLogKeys, SG::Count},
    {FG::Places, "Where it works", K::Place, kPlacesKeys, SG::Count},
    {FG::PickupNotice, "Pickup notice", K::QualityOfLife, kPickupNoticeKeys, SG::EssentialsUnowned},
    {FG::NpcItemLabels, "NPC item labels", K::QualityOfLife, kNpcItemLabelsKeys, SG::EssentialsUnowned},
    {FG::SuspectLooks, "Suspect looks", K::QualityOfLife, kSuspectLooksKeys, SG::EssentialsMissions},
    {FG::ArrangeMeetingFix, "Arrange Meeting fix", K::QualityOfLife, kArrangeMeetingFixKeys, SG::EssentialsMissions},
    {FG::SafehouseCoin, "Safehouse coin", K::QualityOfLife, kSafehouseCoinKeys, SG::Safehouse},
    {FG::SupplyCrateCoin, "Supply crate coin", K::QualityOfLife, kSupplyCrateCoinKeys, SG::Safehouse},
    {FG::DeathPenaltyWaiver, "Death penalty waiver", K::QualityOfLife, kDeathPenaltyWaiverKeys, SG::EssentialsMissions},
    {FG::HolsterLongMelee, "Holster long melee", K::QualityOfLife, kHolsterLongMeleeKeys, SG::EssentialsWeapons},
    {FG::ConcealableMace, "Holsterable mace", K::QualityOfLife, kConcealableMaceKeys, SG::EssentialsWeapons},
    {FG::BriefcaseMelee, "Briefcase melee", K::QualityOfLife, kBriefcaseMeleeKeys, SG::EssentialsWeapons},
    {FG::LegalSniper, "Legal sniper rifles", K::QualityOfLife, kLegalSniperKeys, SG::EssentialsWeapons},
    {FG::SupplierSmallZone, "Small supplier zone", K::QualityOfLife, kSupplierSmallZoneKeys, SG::EssentialsMissions},
    {FG::FishingScript, "Fishing script", K::QualityOfLife, kFishingScriptKeys, SG::Safehouse},
    {FG::SickSpots, "Emetic poison spots", K::QualityOfLife, kSickSpotsKeys, SG::EssentialsMissions},
    {FG::ItemGrants, "Free items", K::QualityOfLife, kItemGrantsKeys, SG::FreeItems},
    {FG::LockpickGrant, "Lockpick grant", K::QualityOfLife, kLockpickGrantKeys, SG::FreeItems},
    {FG::GearReturn, "Put gear away", K::QualityOfLife, kGearReturnKeys, SG::Safehouse},
    {FG::GearSlots, "Gear slots", K::Essentials, kGearSlotsKeys, SG::Safehouse},
    {FG::Footsteps, "Footsteps", K::Guards, kFootstepsKeys, SG::Count},
    {FG::Backup, "Backup guards", K::Guards, kBackupKeys, SG::Count},
    {FG::Loadout, "Loadout", K::Randomizer, {}, SG::Count},
    {FG::Briefcases, "Briefcases", K::Randomizer, {}, SG::Count},
    {FG::Supplier, "Supplier", K::Randomizer, {}, SG::Count},
    {FG::Crates, "Supply crates", K::Randomizer, {}, SG::Count},
    {FG::Rarity, "Weapon rarity", K::Randomizer, {}, SG::Count},
    {FG::WeaponsMisc, "Weapons miscellany", K::Randomizer, {}, SG::Count},
    {FG::Variants, "Map variants", K::Randomizer, {}, SG::Count},
    {FG::Starts, "Starting locations", K::Randomizer, {}, SG::Count},
    {FG::Doors, "Door locks", K::Randomizer, {}, SG::Count},
    {FG::Targets, "Possible targets", K::Randomizer, {}, SG::Count},
    {FG::Enforcers, "Enforcers", K::Randomizer, {}, SG::Count},
    {FG::Dials, "AI difficulty", K::Randomizer, {}, SG::Count},
    {FG::Senses, "Guard senses", K::Randomizer, {}, SG::Count},
    {FG::FootstepVariation, "Footstep variation", K::Randomizer, kFootstepVariationKeys, SG::Count},
    {FG::BackupSwitch, "Backup guards switch", K::Randomizer, kBackupSwitchKeys, SG::Count},
    {FG::ClientReqs, "Common objectives", K::Randomizer, {}, SG::Count},
    {FG::Prestige, "Prestige cards", K::Randomizer, {}, SG::Count},
    {FG::Money, "Payouts", K::Randomizer, {}, SG::Count},
    {FG::Loot, "Loot money", K::Randomizer, {}, SG::Count},
    {FG::RandomizerLogs, "Randomizer logs", K::Randomizer, {}, SG::Count},
    {FG::RandomizerProbes, "Randomizer probes", K::Randomizer, {}, SG::Count},
    {FG::RandomizerOther, "Randomizer other", K::Randomizer, {}, SG::Count},
}};

static_assert([] {
    for (size_t i = 0; i < kGroupCount; ++i) {
        if (kGroups[i].group != static_cast<FG>(i))
            return false;
    }

    return true;
}());

constexpr bool RandomizerHas(const FeatureGroupInfo& info) {
    return info.kind != K::Place && info.kind != K::Essentials;
}

constexpr size_t kRandomizerGroupCount =
    static_cast<size_t>(std::count_if(kGroups.begin(), kGroups.end(), RandomizerHas));

// The Randomizer has every group but the small editions' places (it runs in Freelancer only) and Essentials' own (it
// has a random version of them).
constexpr std::array<FG, kRandomizerGroupCount> kRandomizerGroups = [] {
    std::array<FG, kRandomizerGroupCount> out {};
    size_t at = 0;

    for (const FeatureGroupInfo& info : kGroups) {
        if (RandomizerHas(info))
            out[at++] = info.group;
    }

    return out;
}();

// Essentials: the mod itself, every QOL feature, its own gear slots and the log switches they write to.
constexpr std::array kEssentialsGroups {FG::Core,
                                        FG::QolLogs,
                                        FG::MissionLogs,
                                        FG::AiLogs,
                                        FG::PickupNotice,
                                        FG::NpcItemLabels,
                                        FG::SuspectLooks,
                                        FG::ArrangeMeetingFix,
                                        FG::SafehouseCoin,
                                        FG::SupplyCrateCoin,
                                        FG::DeathPenaltyWaiver,
                                        FG::HolsterLongMelee,
                                        FG::ConcealableMace,
                                        FG::BriefcaseMelee,
                                        FG::LegalSniper,
                                        FG::SupplierSmallZone,
                                        FG::FishingScript,
                                        FG::SickSpots,
                                        FG::ItemGrants,
                                        FG::LockpickGrant,
                                        FG::GearReturn,
                                        FG::GearSlots};

constexpr std::array kBackupGroups {FG::Core, FG::Places, FG::Backup, FG::MissionLogs};
constexpr std::array kFootstepsGroups {FG::Core, FG::Places, FG::Footsteps, FG::MissionLogs, FG::AiLogs};

// In enum order (checked below), so EditionOf indexes it.
constexpr std::array<EditionInfo, kEditionCount> kEditions {{
    {Edition::Randomizer, "Freelancer Randomizer", "FreelancerRandomizer", "manifest.json", kRandomizerGroups},
    {Edition::Essentials, "Freelancer Essentials", "FreelancerEssentials", "essentials-manifest.json",
     kEssentialsGroups},
    {Edition::Backup, "Backup Investigations", "BackupInvestigations", "backup-manifest.json", kBackupGroups},
    {Edition::Footsteps, "Loud Footsteps", "LoudFootsteps", "footsteps-manifest.json", kFootstepsGroups},
}};

static_assert([] {
    for (size_t i = 0; i < kEditionCount; ++i) {
        if (kEditions[i].edition != static_cast<Edition>(i))
            return false;
    }

    return true;
}());

} // namespace

std::span<const FeatureGroupInfo> FeatureGroups() {
    return kGroups;
}

const FeatureGroupInfo& FeatureGroupOf(FeatureGroup group) {
    const size_t index = static_cast<size_t>(group);
    return kGroups[index < kGroupCount ? index : static_cast<size_t>(FG::RandomizerOther)];
}

const EditionInfo& EditionOf(Edition edition) {
    const size_t index = static_cast<size_t>(edition);
    return kEditions[index < kEditionCount ? index : 0];
}

bool EditionHas(Edition edition, FeatureGroup group) {
    const std::span<const FeatureGroup> groups = EditionOf(edition).groups;
    return std::find(groups.begin(), groups.end(), group) != groups.end();
}

bool EditionRunsQol(Edition edition) {
    return edition == Edition::Randomizer || edition == Edition::Essentials;
}

bool IsSmallEdition(Edition edition) {
    return edition == Edition::Backup || edition == Edition::Footsteps;
}

FeatureGroup FeatureOfSetting(const SettingInfo& info) {
    for (const FeatureGroupInfo& group : kGroups) {
        if (std::find(group.keys.begin(), group.keys.end(), info.key) != group.keys.end())
            return group.group;
    }

    switch (info.group) {
        case SG::Loadout:
        case SG::GearSlots: return FG::Loadout;
        case SG::Briefcases: return FG::Briefcases;
        case SG::Supplier: return FG::Supplier;
        case SG::Crates: return FG::Crates;
        case SG::Rarity: return FG::Rarity;
        case SG::WeaponsMisc: return FG::WeaponsMisc;
        case SG::Variants: return FG::Variants;
        case SG::Starts: return FG::Starts;
        case SG::Doors: return FG::Doors;
        case SG::Targets: return FG::Targets;
        case SG::Enforcers: return FG::Enforcers;
        case SG::Dials: return FG::Dials;
        case SG::Senses: return FG::Senses;
        case SG::Footsteps: return FG::FootstepVariation;
        case SG::Backup: return FG::BackupSwitch;
        case SG::ClientReqs: return FG::ClientReqs;
        case SG::Prestige: return FG::Prestige;
        case SG::Money: return FG::Money;
        case SG::Loot: return FG::Loot;
        case SG::Logs: return FG::RandomizerLogs;
        case SG::Testing: return FG::RandomizerProbes;
        case SG::Places: return FG::Places;
        case SG::General:
        case SG::FreeItems:
        case SG::Showdowns:
        case SG::Safehouse:
        case SG::SickNpcs:
        case SG::EssentialsUnowned:
        case SG::EssentialsWeapons:
        case SG::EssentialsMissions:
        case SG::Count: break;
    }

    return FG::RandomizerOther;
}

std::string SettingsFilePath(Edition edition) {
    return "Retail/mods/" + ToLower(EditionOf(edition).modName) + ".ini";
}

bool PeerRandomizerActive(bool p_Loaded, std::optional<bool> p_Export) {
    return p_Loaded && p_Export.value_or(true);
}

bool IsUpdateCardScene(Edition built, bool p_Safehouse, bool p_MainMenu, bool p_RunsHere) {
    if (!IsSmallEdition(built))
        return p_Safehouse;

    return !p_Safehouse && (p_MainMenu || p_RunsHere);
}

double UpdateCardDelaySeconds(Edition built, std::span<const Edition> loadedPeers, double p_CardSeconds,
                              bool p_RandomizerActive) {
    if (built == Edition::Essentials && p_RandomizerActive)
        return 2.0 * (p_CardSeconds + kUpdateCardGapSeconds);

    if (!IsSmallEdition(built))
        return 0.0;

    const auto s_Before = std::count_if(loadedPeers.begin(), loadedPeers.end(),
                                        [built](Edition peer) { return IsSmallEdition(peer) && peer < built; });
    return static_cast<double>(s_Before) * (p_CardSeconds + kUpdateCardGapSeconds);
}

bool SessionCardsDone(const SessionCards& p_Cards) {
    if (!p_Cards.shown)
        return true;

    return p_Cards.editionCardPicked && !p_Cards.editionCardVisible && p_Cards.updatePicked && !p_Cards.updateWaiting &&
           !p_Cards.updateVisible;
}

bool UpdateCardWait::Due(double p_Now, std::optional<bool> p_PeerDone, bool p_CardScene) {
    if (p_Now < m_PickedAt)
        return true;

    bool s_Turn = false;

    if (p_PeerDone) {
        if (!*p_PeerDone)
            m_PeerDoneAt.reset();
        else if (!m_PeerDoneAt)
            m_PeerDoneAt = p_Now;

        s_Turn = m_PeerDoneAt && p_Now >= *m_PeerDoneAt + kUpdateCardGapSeconds;
    }
    else {
        s_Turn = p_Now >= m_PickedAt + m_Delay;
    }

    return s_Turn && p_CardScene;
}

} // namespace fr
