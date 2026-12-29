#include "Edition.h"
#include "Scene.h"
#include "SettingGroups.h"

#include <algorithm>
#include <array>
#include <utility>

namespace fr {

namespace {

using FG = FeatureGroup;
using K = FeatureKind;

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
// Essentials group (null in the others).
constexpr std::array<FeatureGroupInfo, kGroupCount> kGroups {{
    {FG::Core, "Core", K::Core, kCoreKeys, nullptr},
    {FG::QolLogs, "QOL logs", K::Core, kQolLogKeys, nullptr},
    {FG::MissionLogs, "Mission logs", K::Core, kMissionLogKeys, nullptr},
    {FG::AiLogs, "AI logs", K::Core, kAiLogKeys, nullptr},
    {FG::Places, "Where it works", K::Place, kPlacesKeys, nullptr},
    {FG::PickupNotice, "Pickup notice", K::QualityOfLife, kPickupNoticeKeys, &groups::UnownedItems},
    {FG::NpcItemLabels, "NPC item labels", K::QualityOfLife, kNpcItemLabelsKeys, &groups::UnownedItems},
    {FG::SuspectLooks, "Suspect looks", K::QualityOfLife, kSuspectLooksKeys, &groups::MissionsObjectives},
    {FG::ArrangeMeetingFix, "Arrange Meeting fix", K::QualityOfLife, kArrangeMeetingFixKeys,
     &groups::MissionsObjectives},
    {FG::SafehouseCoin, "Safehouse coin", K::QualityOfLife, kSafehouseCoinKeys, &groups::Safehouse},
    {FG::SupplyCrateCoin, "Supply crate coin", K::QualityOfLife, kSupplyCrateCoinKeys, &groups::Safehouse},
    {FG::DeathPenaltyWaiver, "Death penalty waiver", K::QualityOfLife, kDeathPenaltyWaiverKeys,
     &groups::MissionsObjectives},
    {FG::HolsterLongMelee, "Holster long melee", K::QualityOfLife, kHolsterLongMeleeKeys, &groups::Weapons},
    {FG::ConcealableMace, "Holsterable mace", K::QualityOfLife, kConcealableMaceKeys, &groups::Weapons},
    {FG::BriefcaseMelee, "Briefcase melee", K::QualityOfLife, kBriefcaseMeleeKeys, &groups::Weapons},
    {FG::LegalSniper, "Legal sniper rifles", K::QualityOfLife, kLegalSniperKeys, &groups::Weapons},
    {FG::SupplierSmallZone, "Small supplier zone", K::QualityOfLife, kSupplierSmallZoneKeys,
     &groups::MissionsObjectives},
    {FG::FishingScript, "Fishing script", K::QualityOfLife, kFishingScriptKeys, &groups::Safehouse},
    {FG::SickSpots, "Emetic poison spots", K::QualityOfLife, kSickSpotsKeys, &groups::MissionsObjectives},
    {FG::ItemGrants, "Free items", K::QualityOfLife, kItemGrantsKeys, &groups::FreeItems},
    {FG::LockpickGrant, "Lockpick grant", K::QualityOfLife, kLockpickGrantKeys, &groups::FreeItems},
    {FG::GearReturn, "Put gear away", K::QualityOfLife, kGearReturnKeys, &groups::Safehouse},
    {FG::GearSlots, "Gear slots", K::Essentials, kGearSlotsKeys, &groups::Safehouse},
    {FG::Footsteps, "Footsteps", K::Guards, kFootstepsKeys, nullptr},
    {FG::Backup, "Backup guards", K::Guards, kBackupKeys, nullptr},
    {FG::Loadout, "Loadout", K::Randomizer, {}, nullptr},
    {FG::Briefcases, "Briefcases", K::Randomizer, {}, nullptr},
    {FG::Supplier, "Supplier", K::Randomizer, {}, nullptr},
    {FG::Crates, "Supply crates", K::Randomizer, {}, nullptr},
    {FG::Rarity, "Weapon rarity", K::Randomizer, {}, nullptr},
    {FG::WeaponsMisc, "Weapons miscellany", K::Randomizer, {}, nullptr},
    {FG::Variants, "Map variants", K::Randomizer, {}, nullptr},
    {FG::Starts, "Starting locations", K::Randomizer, {}, nullptr},
    {FG::Doors, "Door locks", K::Randomizer, {}, nullptr},
    {FG::Targets, "Possible targets", K::Randomizer, {}, nullptr},
    {FG::Enforcers, "Enforcers", K::Randomizer, {}, nullptr},
    {FG::Dials, "AI difficulty", K::Randomizer, {}, nullptr},
    {FG::Senses, "Guard senses", K::Randomizer, {}, nullptr},
    {FG::FootstepVariation, "Footstep variation", K::Randomizer, kFootstepVariationKeys, nullptr},
    {FG::BackupSwitch, "Backup guards switch", K::Randomizer, kBackupSwitchKeys, nullptr},
    {FG::ClientReqs, "Common objectives", K::Randomizer, {}, nullptr},
    {FG::Prestige, "Prestige cards", K::Randomizer, {}, nullptr},
    {FG::Money, "Payouts", K::Randomizer, {}, nullptr},
    {FG::Loot, "Loot money", K::Randomizer, {}, nullptr},
    {FG::RandomizerLogs, "Randomizer logs", K::Randomizer, {}, nullptr},
    {FG::RandomizerProbes, "Randomizer probes", K::Randomizer, {}, nullptr},
    {FG::RandomizerOther, "Randomizer other", K::Randomizer, {}, nullptr},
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

    static constexpr std::pair<const SettingGroup*, FG> kByGroup[] = {
        {&groups::Loadout, FG::Loadout},
        {&groups::GearSlots, FG::Loadout},
        {&groups::Briefcases, FG::Briefcases},
        {&groups::Supplier, FG::Supplier},
        {&groups::Crates, FG::Crates},
        {&groups::Rarity, FG::Rarity},
        {&groups::WeaponsMisc, FG::WeaponsMisc},
        {&groups::Variants, FG::Variants},
        {&groups::Starts, FG::Starts},
        {&groups::Doors, FG::Doors},
        {&groups::Targets, FG::Targets},
        {&groups::Enforcers, FG::Enforcers},
        {&groups::Dials, FG::Dials},
        {&groups::Senses, FG::Senses},
        {&groups::Footsteps, FG::FootstepVariation},
        {&groups::Backup, FG::BackupSwitch},
        {&groups::ClientReqs, FG::ClientReqs},
        {&groups::Prestige, FG::Prestige},
        {&groups::Money, FG::Money},
        {&groups::Loot, FG::Loot},
        {&groups::Logs, FG::RandomizerLogs},
        {&groups::Testing, FG::RandomizerProbes},
        {&groups::Places, FG::Places},
    };

    for (const auto& [group, feature] : kByGroup) {
        if (group == info.group)
            return feature;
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
