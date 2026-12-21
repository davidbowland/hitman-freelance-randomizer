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

// The [settings] keys of the Core, QolLogs and QOL groups. Every other row belongs to a Randomizer group through
// its SettingGroup, so a new QOL row left out of these stays hidden from Essentials.
constexpr std::array<std::string_view, 4> kCoreKeys {"enabled", "check_for_updates", "update_channel", "auto_update"};
// The log switches whose topics the QOL features write to.
constexpr std::array<std::string_view, 8> kQolLogKeys {
    "log_ai_difficulty",   // emetic poison spots
    "log_loadout",         // pickup notice, NPC item labels, suspect marks, free items, lockpick grant
    "log_weapons",         // holsterable long melee weapons and mace, long melee briefcases, legal sniper rifles
    "log_supplier_crates", // small supplier zone
    "log_prestige_cards",  // Arrange Meeting fix
    "log_money",           // death penalty waiver
    "log_safehouse",       // bird's nest coin, fishing script
    "log_missions",        // level loads, which features run
};
constexpr std::array<std::string_view, 1> kPickupNoticeKeys {"pickup_notice"};
constexpr std::array<std::string_view, 4> kNpcItemLabelsKeys {"npc_item_labels", "npc_item_labels_range",
                                                              "npc_item_labels_keys", "probe_npc_item_labels_all"};
constexpr std::array<std::string_view, 1> kSuspectLooksKeys {"suspect_look_marks"};
constexpr std::array<std::string_view, 1> kArrangeMeetingFixKeys {"arrange_meeting_fix"};
constexpr std::array<std::string_view, 1> kSafehouseCoinKeys {"safehouse_coin"};
constexpr std::array<std::string_view, 1> kDeathPenaltyWaiverKeys {"waive_death_penalty"};
constexpr std::array<std::string_view, 1> kHolsterLongMeleeKeys {"holster_long_melee"};
constexpr std::array<std::string_view, 1> kConcealableMaceKeys {"concealable_mace"};
constexpr std::array<std::string_view, 1> kBriefcaseMeleeKeys {"long_melee_briefcase"};
constexpr std::array<std::string_view, 1> kLegalSniperKeys {"legal_sniper_rifles"};
constexpr std::array<std::string_view, 1> kSupplierSmallZoneKeys {"supplier_small_zone"};
constexpr std::array<std::string_view, 1> kFishingScriptKeys {"fishing_script"};
constexpr std::array<std::string_view, 2> kSickSpotsKeys {"sick_spot_kills", "sick_spot_kill_boost"};
constexpr std::array<std::string_view, 4> kItemGrantsKeys {"grant_coin", "grant_fish", "grant_lethal_poison",
                                                           "grant_makeshift_explosive"};
constexpr std::array<std::string_view, 2> kLockpickGrantKeys {"lockpick_grant", "lockpick_nails"};

// In enum order (checked below), so FeatureGroupOf indexes it. Core, QolLogs and the Randomizer groups have no
// Essentials group of their own (SettingGroup::Count, unused).
constexpr std::array<FeatureGroupInfo, kGroupCount> kGroups {{
    {FG::Core, "Core", K::Core, kCoreKeys, SG::Count},
    {FG::QolLogs, "QOL logs", K::Core, kQolLogKeys, SG::Count},
    {FG::PickupNotice, "Pickup notice", K::QualityOfLife, kPickupNoticeKeys, SG::EssentialsUnowned},
    {FG::NpcItemLabels, "NPC item labels", K::QualityOfLife, kNpcItemLabelsKeys, SG::EssentialsUnowned},
    {FG::SuspectLooks, "Suspect looks", K::QualityOfLife, kSuspectLooksKeys, SG::EssentialsMissions},
    {FG::ArrangeMeetingFix, "Arrange Meeting fix", K::QualityOfLife, kArrangeMeetingFixKeys, SG::EssentialsMissions},
    {FG::SafehouseCoin, "Safehouse coin", K::QualityOfLife, kSafehouseCoinKeys, SG::Safehouse},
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
    {FG::Footsteps, "Footsteps", K::Randomizer, {}, SG::Count},
    {FG::Backup, "Backup guards", K::Randomizer, {}, SG::Count},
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

// The Randomizer has every group.
constexpr std::array<FG, kGroupCount> kRandomizerGroups = [] {
    std::array<FG, kGroupCount> out {};

    for (size_t i = 0; i < kGroupCount; ++i)
        out[i] = static_cast<FG>(i);

    return out;
}();

// Essentials: the mod itself, the QOL log switches and every QOL feature.
constexpr std::array kEssentialsGroups {FG::Core,
                                        FG::QolLogs,
                                        FG::PickupNotice,
                                        FG::NpcItemLabels,
                                        FG::SuspectLooks,
                                        FG::ArrangeMeetingFix,
                                        FG::SafehouseCoin,
                                        FG::DeathPenaltyWaiver,
                                        FG::HolsterLongMelee,
                                        FG::ConcealableMace,
                                        FG::BriefcaseMelee,
                                        FG::LegalSniper,
                                        FG::SupplierSmallZone,
                                        FG::FishingScript,
                                        FG::SickSpots,
                                        FG::ItemGrants,
                                        FG::LockpickGrant};

constexpr std::array<EditionInfo, 2> kEditions {{
    {Edition::Randomizer, "Freelancer Randomizer", "FreelancerRandomizer", "manifest.json", kRandomizerGroups},
    {Edition::Essentials, "Freelancer Essentials", "FreelancerEssentials", "essentials-manifest.json",
     kEssentialsGroups},
}};

} // namespace

std::span<const FeatureGroupInfo> FeatureGroups() {
    return kGroups;
}

const FeatureGroupInfo& FeatureGroupOf(FeatureGroup group) {
    const size_t index = static_cast<size_t>(group);
    return kGroups[index < kGroupCount ? index : static_cast<size_t>(FG::RandomizerOther)];
}

const EditionInfo& EditionOf(Edition edition) {
    return edition == Edition::Essentials ? kEditions[1] : kEditions[0];
}

bool EditionHas(Edition edition, FeatureGroup group) {
    const std::span<const FeatureGroup> groups = EditionOf(edition).groups;
    return std::find(groups.begin(), groups.end(), group) != groups.end();
}

FeatureGroup FeatureOfSetting(const SettingInfo& info) {
    for (const FeatureGroupInfo& group : kGroups) {
        if (std::find(group.keys.begin(), group.keys.end(), info.key) != group.keys.end())
            return group.group;
    }

    switch (info.group) {
        case SG::Loadout: return FG::Loadout;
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
        case SG::Footsteps: return FG::Footsteps;
        case SG::Backup: return FG::Backup;
        case SG::ClientReqs: return FG::ClientReqs;
        case SG::Prestige: return FG::Prestige;
        case SG::Money: return FG::Money;
        case SG::Loot: return FG::Loot;
        case SG::Logs: return FG::RandomizerLogs;
        case SG::Testing: return FG::RandomizerProbes;
        case SG::General:
        case SG::FreeItems:
        case SG::Showdowns:
        case SG::Safehouse:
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

} // namespace fr
