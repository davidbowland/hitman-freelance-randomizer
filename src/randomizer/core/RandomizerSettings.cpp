#include "RandomizerSettings.h"

#include "BackupSettings.h"
#include "CaseModels.h"
#include "ClientReqs.h"
#include "CoreSettings.h"
#include "DialInfo.h"
#include "Edition.h"
#include "FootstepsSettings.h"
#include "LootAmounts.h"
#include "ParamNames.h"
#include "PrestigeCards.h"
#include "QolLogTopics.h"
#include "QolSettings.h"
#include "RandomizerConfig.h"
#include "RandomizerLogTopics.h"
#include "RandomizerRows.h"
#include "SensorDials.h"

#include <algorithm>
#include <array>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace fr {

namespace {

std::string Join(const std::set<std::string>& values) {
    std::string out;

    for (const std::string& value : values)
        out += (out.empty() ? "" : ",") + value;

    return out;
}

std::string OffNames(const std::set<int32_t>& params) {
    std::string out;

    for (const int32_t param : params)
        out += (out.empty() ? "" : ",") + std::string(ParamName(param));

    return out;
}

constexpr size_t Loot(MoneyKind kind) {
    return static_cast<size_t>(kind);
}

// A setting's value in the Randomizer's config, as ini text.
struct Start {
    std::string_view key;
    std::string (*value)(const RandomizerConfig&);
};

// The accessor of a RandomizerConfig field as ini text.
#define FR_GET(expr) +[](const RandomizerConfig& c) { return SettingText(expr); }
// The accessor of a share or chance (a fraction in RandomizerConfig) as the ini's percent.
#define FR_PCT(expr) +[](const RandomizerConfig& c) { return SettingText(FractionToPercent(expr)); }

// In RandomizerRows' order: every row there but the log switches.
// clang-format off
constexpr std::array kStarts = {
    Start {"random_loadout", FR_GET(c.randomLoadout)},
    Start {"random_loadout_holsterable_only", FR_GET(c.randomLoadoutHolsterableOnly)},
    Start {"random_loadout_objective_items", FR_GET(c.randomLoadoutObjectiveItems)},
    Start {"random_loadout_lockpick_first", FR_GET(c.randomLoadoutLockpickFirst)},
    Start {"random_loadout_briefcase_chance", FR_PCT(c.randomLoadoutBriefcaseChance)},
    Start {"random_loadout_briefcase_exclude",
        +[](const RandomizerConfig& c) { return FormatClientReqIds(c.randomLoadoutBriefcaseExclude); }},
    Start {"random_gear_slots", FR_GET(c.randomGearSlots)},
    Start {"random_gear_slots_min", FR_GET(c.randomGearSlotsMin)},
    Start {"random_gear_slots_max", FR_GET(c.randomGearSlotsMax)},
    Start {"supplier_steer", FR_GET(c.supplierSteer)},
    Start {"supplier_steer_gear", FR_GET(c.supplierSteerGear)},
    Start {"supplier_force_pick", FR_GET(c.supplierForcePick)},
    Start {"crate_guns", FR_GET(c.crateGuns.on)},
    Start {"crate_gun_chance", FR_PCT(c.crateGuns.poolChance)},
    Start {"crate_guns_share", FR_PCT(c.crateGuns.gunShare)},
    Start {"crate_guns_mult_common", FR_GET(c.crateGuns.rarityMult[0])},
    Start {"crate_guns_mult_rare", FR_GET(c.crateGuns.rarityMult[1])},
    Start {"crate_guns_mult_epic", FR_GET(c.crateGuns.rarityMult[2])},
    Start {"crate_guns_mult_legendary", FR_GET(c.crateGuns.rarityMult[3])},
    Start {"crate_items", FR_GET(c.crateItems.on)},
    Start {"crate_all_tools_chance", FR_PCT(c.crateItems.toolsChance)},
    Start {"crate_merces_chance", FR_PCT(c.crateItems.mercesChance)},
    Start {"crate_level_items", FR_GET(c.crateItems.levelItems)},
    Start {"crate_items_unloaded", FR_GET(c.crateItems.unloaded)},
    Start {"crate_even_boxes", FR_GET(c.crateItems.evenBoxes)},
    Start {"weapon_rarity", FR_GET(c.weaponRarity)},
    Start {"weapon_rarity_keep_min", FR_PCT(c.weaponRarityKeepMin)},
    Start {"weapon_rarity_keep_max", FR_PCT(c.weaponRarityKeepMax)},
    Start {"weapon_rarity_capacity", FR_GET(c.weaponRarityCapacity)},
    Start {"guard_weapons", FR_GET(c.guardWeapons)},
    Start {"variants", FR_GET(c.variants)},
    Start {"variant_force", +[](const RandomizerConfig& c) { return c.variantForce; }},
    Start {"full_map_variants", FR_GET(c.fullMapVariants)},
    Start {"variant_chance_the_mutiny", FR_GET(ChanceOf(c.variantChances, kTheMutiny))},
    Start {"variant_chance_the_ex_dictator", FR_GET(ChanceOf(c.variantChances, kTheExDictator))},
    Start {"variant_chance_the_food_critic", FR_GET(ChanceOf(c.variantChances, kTheFoodCritic))},
    Start {"variant_chance_the_infiltrator", FR_GET(ChanceOf(c.variantChances, kTheInfiltrator))},
    Start {"variant_chance_the_source", FR_GET(ChanceOf(c.variantChances, kTheSource))},
    Start {"variant_chance_the_veteran", FR_GET(ChanceOf(c.variantChances, kTheVeteran))},
    Start {"variant_chance_the_warlord", FR_GET(ChanceOf(c.variantChances, kTheWarlord))},
    Start {"variant_chance_lust", FR_GET(ChanceOf(c.variantChances, kLust))},
    Start {"variant_chance_the_drop", FR_GET(ChanceOf(c.variantChances, kTheDrop))},
    Start {"variant_chance_liability", FR_GET(ChanceOf(c.variantChances, kLiability))},
    Start {"variant_chance_gluttony", FR_GET(ChanceOf(c.variantChances, kGluttony))},
    Start {"variant_chance_the_rage", FR_GET(ChanceOf(c.variantChances, kTheRage))},
    Start {"variant_chance_the_splitter", FR_GET(ChanceOf(c.variantChances, kTheSplitter))},
    Start {"variant_chance_the_bookkeeper", FR_GET(ChanceOf(c.variantChances, kTheBookkeeper))},
    Start {"variant_chance_the_chameleon", FR_GET(ChanceOf(c.variantChances, kTheChameleon))},
    Start {"variant_chance_the_mercenary", FR_GET(ChanceOf(c.variantChances, kTheMercenary))},
    Start {"variant_chance_garden_show", FR_GET(ChanceOf(c.variantChances, kGardenShow))},
    Start {"variant_chance_sloth", FR_GET(ChanceOf(c.variantChances, kSloth))},
    Start {"variant_chance_collector", FR_GET(ChanceOf(c.variantChances, kCollector))},
    Start {"variant_chance_harbinger", FR_GET(ChanceOf(c.variantChances, kHarbinger))},
    Start {"variant_chance_procurers", FR_GET(ChanceOf(c.variantChances, kProcurers))},
    Start {"variant_chance_the_ascensionist", FR_GET(ChanceOf(c.variantChances, kTheAscensionist))},
    Start {"variant_chance_herbalist_party", FR_GET(ChanceOf(c.variantChances, kHerbalistParty))},
    Start {"variant_chance_patient_zero", FR_GET(ChanceOf(c.variantChances, kPatientZero))},
    Start {"variant_chance_snow_festival", FR_GET(ChanceOf(c.variantChances, kSnowFestival))},
    Start {"variant_chance_the_controller", FR_GET(ChanceOf(c.variantChances, kTheController))},
    Start {"variant_chance_the_fugitive", FR_GET(ChanceOf(c.variantChances, kTheFugitive))},
    Start {"variant_chance_reflection", FR_GET(ChanceOf(c.variantChances, kReflection))},
    Start {"variant_chance_the_surgeons", FR_GET(ChanceOf(c.variantChances, kTheSurgeons))},
    Start {"variant_chance_appraiser", FR_GET(ChanceOf(c.variantChances, kAppraiser))},
    Start {"variant_chance_stowaway", FR_GET(ChanceOf(c.variantChances, kStowaway))},
    Start {"variant_chance_the_wizard", FR_GET(ChanceOf(c.variantChances, kTheWizard))},
    Start {"variant_chance_the_angel_of_death", FR_GET(ChanceOf(c.variantChances, kTheAngelOfDeath))},
    Start {"variant_chance_the_entertainer", FR_GET(ChanceOf(c.variantChances, kTheEntertainer))},
    Start {"variant_chance_the_extractor", FR_GET(ChanceOf(c.variantChances, kTheExtractor))},
    Start {"variant_chance_the_fixer", FR_GET(ChanceOf(c.variantChances, kTheFixer))},
    Start {"variant_chance_the_gunrunner", FR_GET(ChanceOf(c.variantChances, kTheGunrunner))},
    Start {"variant_chance_envy", FR_GET(ChanceOf(c.variantChances, kEnvy))},
    Start {"variant_chance_heartbreaker", FR_GET(ChanceOf(c.variantChances, kHeartbreaker))},
    Start {"variant_chance_iconoclast", FR_GET(ChanceOf(c.variantChances, kIconoclast))},
    Start {"variant_chance_a_silver_tongue", FR_GET(ChanceOf(c.variantChances, kASilverTongue))},
    Start {"variant_chance_the_undying", FR_GET(ChanceOf(c.variantChances, kTheUndying))},
    Start {"variant_chance_the_undying_returns", FR_GET(ChanceOf(c.variantChances, kTheUndyingReturns))},
    Start {"variant_chance_illusions_of_grandeur", FR_GET(ChanceOf(c.variantChances, kIllusionsOfGrandeur))},
    Start {"variant_chance_holiday_hoarders", FR_GET(ChanceOf(c.variantChances, kHolidayHoarders))},
    Start {"variant_chance_the_banker", FR_GET(ChanceOf(c.variantChances, kTheBanker))},
    Start {"variant_chance_the_black_hat", FR_GET(ChanceOf(c.variantChances, kTheBlackHat))},
    Start {"variant_chance_the_blackmailer", FR_GET(ChanceOf(c.variantChances, kTheBlackmailer))},
    Start {"variant_chance_the_broker", FR_GET(ChanceOf(c.variantChances, kTheBroker))},
    Start {"variant_chance_the_chef", FR_GET(ChanceOf(c.variantChances, kTheChef))},
    Start {"variant_chance_the_director", FR_GET(ChanceOf(c.variantChances, kTheDirector))},
    Start {"variant_chance_the_forger", FR_GET(ChanceOf(c.variantChances, kTheForger))},
    Start {"variant_chance_the_identity_thief", FR_GET(ChanceOf(c.variantChances, kTheIdentityThief))},
    Start {"variant_chance_the_paparazzo", FR_GET(ChanceOf(c.variantChances, kThePaparazzo))},
    Start {"variant_chance_the_pharmacist", FR_GET(ChanceOf(c.variantChances, kThePharmacist))},
    Start {"variant_chance_the_sensation", FR_GET(ChanceOf(c.variantChances, kTheSensation))},
    Start {"variant_chance_embrace_of_the_serpent", FR_GET(ChanceOf(c.variantChances, kEmbraceOfTheSerpent))},
    Start {"variant_chance_revolutionary", FR_GET(ChanceOf(c.variantChances, kRevolutionary))},
    Start {"variant_chance_landslide", FR_GET(ChanceOf(c.variantChances, kLandslide))},
    Start {"variant_chance_tod_ebola_night", FR_GET(ChanceOf(c.variantChances, kTodEbolaNight))},
    Start {"variant_chance_the_bad_boy", FR_GET(ChanceOf(c.variantChances, kTheBadBoy))},
    Start {"variant_chance_the_congressman", FR_GET(ChanceOf(c.variantChances, kTheCongressman))},
    Start {"variant_chance_the_deceivers", FR_GET(ChanceOf(c.variantChances, kTheDeceivers))},
    Start {"variant_chance_the_enforcer", FR_GET(ChanceOf(c.variantChances, kTheEnforcer))},
    Start {"variant_chance_the_guru", FR_GET(ChanceOf(c.variantChances, kTheGuru))},
    Start {"variant_chance_lighting_copperhead", FR_GET(ChanceOf(c.variantChances, kLightingCopperhead))},
    Start {"variant_chance_the_prince", FR_GET(ChanceOf(c.variantChances, kThePrince))},
    Start {"variant_chance_the_twin", FR_GET(ChanceOf(c.variantChances, kTheTwin))},
    Start {"variant_chance_the_wildcard", FR_GET(ChanceOf(c.variantChances, kTheWildcard))},
    Start {"variant_chance_a_bitter_pill", FR_GET(ChanceOf(c.variantChances, kABitterPill))},
    Start {"variant_chance_serial_killer", FR_GET(ChanceOf(c.variantChances, kSerialKiller))},
    Start {"even_starting_locations", FR_GET(c.evenStartingLocations)},
    Start {"blend_starts", FR_GET(c.blendStarts)},
    Start {"blend_start_chance", FR_PCT(c.blendStartChance)},
    Start {"door_locks", FR_GET(c.doorLocks)},
    Start {"door_locks_share_min", FR_PCT(c.doorLocksShareMin)},
    Start {"door_locks_share_max", FR_PCT(c.doorLocksShareMax)},
    Start {"target_pool", FR_GET(c.targetPool)},
    Start {"target_pool_swap_min", FR_PCT(c.targetPoolSwapMin)},
    Start {"target_pool_swap_max", FR_PCT(c.targetPoolSwapMax)},
    Start {"target_pool_any_guard", FR_GET(c.targetPoolAnyGuard)},
    Start {"enforcers", FR_GET(c.enforcers)},
    Start {"enforcers_share_min", FR_PCT(c.enforcersShareMin)},
    Start {"enforcers_share_max", FR_PCT(c.enforcersShareMax)},
    Start {"enforcers_include_late", FR_GET(c.enforcersIncludeLate)},
    Start {"enforcers_include_targets", FR_GET(c.enforcersIncludeTargets)},
    Start {"enforcers_include_sentries", FR_GET(c.enforcersIncludeSentries)},
    Start {"enforcers_any_brick", FR_GET(c.enforcersAnyBrick)},
    Start {"dials", FR_GET(c.dials)},
    Start {"dials_sigma", FR_GET(c.roll.sigma)},
    Start {"dials_lean", FR_GET(c.roll.lean)},
    Start {"dials_min", FR_GET(c.roll.clampMin)},
    Start {"dials_max", FR_GET(c.roll.clampMax)},
    Start {"dials_off", +[](const RandomizerConfig& c) { return OffNames(c.off); }},
    Start {"sensor_dials", FR_GET(c.sensorDials)},
    Start {"sensor_dials_off", +[](const RandomizerConfig& c) { return Join(c.sensorOff); }},
    Start {"footsteps", FR_GET(c.footsteps.on)},
    Start {"footsteps_sigma", FR_GET(c.footsteps.roll.sigma)},
    Start {"footsteps_lean", FR_GET(c.footsteps.roll.lean)},
    Start {"footsteps_min", FR_GET(c.footsteps.roll.clampMin)},
    Start {"footsteps_max", FR_GET(c.footsteps.roll.clampMax)},
    Start {"backup_guard", FR_GET(c.investigations.backupGuard)},
    Start {"client_reqs", FR_GET(c.clientReqs)},
    Start {"client_reqs_mode",
        +[](const RandomizerConfig& c) { return std::string(ClientReqModeName(c.clientReqsMode)); }},
    Start {"client_reqs_exclude",
        +[](const RandomizerConfig& c) { return FormatClientReqIds(c.clientReqsExclude); }},
    Start {"prestige_shuffle", FR_GET(c.prestigeShuffle)},
    Start {"prestige_exclude",
        +[](const RandomizerConfig& c) { return FormatClientReqIds(c.prestigeExclude); }},
    Start {"showdown_prestige_shuffle", FR_GET(c.showdownPrestigeShuffle)},
    Start {"showdown_prestige_exclude",
        +[](const RandomizerConfig& c) { return FormatClientReqIds(c.showdownPrestigeExclude); }},
    Start {"timed_random", FR_GET(c.timedRandom.on)},
    Start {"timed_random_seconds", FR_GET(c.timedRandom.amount)},
    Start {"payouts", FR_GET(c.payouts)},
    Start {"payout_same_base", FR_GET(c.payoutScale.sameBase)},
    Start {"payout_sigma", FR_GET(c.payoutScale.sigma)},
    Start {"payout_lean", FR_GET(c.payoutScale.lean)},
    Start {"payout_min", FR_GET(c.payoutScale.min)},
    Start {"payout_max", FR_GET(c.payoutScale.max)},
    Start {"payout_jackpot_chance", FR_PCT(c.payoutScale.jackpotChance)},
    Start {"payout_jackpot_bonus", FR_GET(c.payoutScale.jackpotBonus)},
    Start {"loot_amounts", FR_GET(c.lootAmounts)},
    Start {"loot_amount_vault_min", FR_GET(c.lootBounds[Loot(MoneyKind::Vault)].min)},
    Start {"loot_amount_vault_max", FR_GET(c.lootBounds[Loot(MoneyKind::Vault)].max)},
    Start {"loot_amount_safe_min", FR_GET(c.lootBounds[Loot(MoneyKind::Safe)].min)},
    Start {"loot_amount_safe_max", FR_GET(c.lootBounds[Loot(MoneyKind::Safe)].max)},
    Start {"loot_amount_crate_min", FR_GET(c.lootBounds[Loot(MoneyKind::Crate)].min)},
    Start {"loot_amount_crate_max", FR_GET(c.lootBounds[Loot(MoneyKind::Crate)].max)},
    Start {"loot_amount_mule_min", FR_GET(c.lootBounds[Loot(MoneyKind::Mule)].min)},
    Start {"loot_amount_mule_max", FR_GET(c.lootBounds[Loot(MoneyKind::Mule)].max)},
    Start {"probe_roles", FR_GET(c.probeRoles)},
    Start {"probe_blend_start", FR_GET(c.probeBlendStart)},
    Start {"probe_hero_spawn", FR_GET(c.probeHeroSpawn)},
    Start {"probe_effective_values", FR_GET(c.probeEffectiveValues)},
};
// clang-format on

#undef FR_GET
#undef FR_PCT

std::optional<std::string> StartValue(std::string_view p_Key) {
    for (const Start& row : kStarts) {
        if (row.key == p_Key)
            return row.value(RandomizerConfig {});
    }

    return std::nullopt;
}

// --- The checklists ---

std::vector<SettingListOption> ClientReqOptions() {
    std::vector<SettingListOption> out;

    for (const int32_t id : ClientReqIds())
        out.push_back({id, std::string(ClientReqName(id))});

    return out;
}

std::vector<SettingListOption> PrestigeOptions(std::span<const int32_t> ids) {
    std::vector<SettingListOption> out;

    for (const int32_t id : ids)
        out.push_back({id, PrestigeChoiceByObjective(id)->name});

    return out;
}

std::vector<SettingListOption> DialOptions() {
    std::vector<SettingListOption> out;

    for (const DialInfo& dial : DialInfoTable())
        out.push_back({dial.param, std::string(dial.name)});

    return out;
}

// A guard sense's id is its index in SensorDialTable.
std::vector<SettingListOption> SensorDialOptions() {
    std::vector<SettingListOption> out;
    const std::span<const SensorDial> dials = SensorDialTable();

    for (size_t i = 0; i < dials.size(); ++i)
        out.push_back({static_cast<int32_t>(i), std::string(dials[i].info.name)});

    return out;
}

std::vector<SettingListOption> CaseModelOptions() {
    std::vector<SettingListOption> out;

    for (const CaseModel& model : CaseModels())
        out.push_back({model.settingId, std::string(model.info.name)});

    return out;
}

std::set<int32_t> ClientReqIdsIn(std::string_view text) {
    std::vector<std::string> bad;
    return ParseClientReqIds(text, bad);
}

std::set<int32_t> DialsIn(std::string_view text) {
    std::vector<std::string> bad;
    return ParseOffList(text, bad);
}

std::set<int32_t> SensorDialsIn(std::string_view text) {
    std::vector<std::string> bad;
    const std::span<const SensorDial> dials = SensorDialTable();
    std::set<int32_t> ids;

    for (const std::string& key : ParseSensorOffList(text, bad)) {
        for (size_t i = 0; i < dials.size(); ++i) {
            if (dials[i].key == key)
                ids.insert(static_cast<int32_t>(i));
        }
    }

    return ids;
}

std::set<int32_t> CaseModelsIn(std::string_view text) {
    std::vector<std::string> bad;
    return ParseCaseModelIds(text, bad);
}

// The never-changed lists keep their names in the ini.
template <typename NameOf>
std::string JoinNames(const std::set<int32_t>& ids, NameOf nameOf) {
    std::string out;

    for (const int32_t id : ids)
        out += (out.empty() ? "" : ", ") + std::string(nameOf(id));

    return out;
}

std::string DialsText(const std::set<int32_t>& ids) {
    return JoinNames(ids, [](int32_t id) { return ParamName(id); });
}

std::string SensorDialsText(const std::set<int32_t>& ids) {
    return JoinNames(ids, [](int32_t id) { return SensorDialTable()[static_cast<size_t>(id)].key; });
}

std::vector<SettingListRules> Checklists() {
    using Ids = std::set<int32_t>;
    std::vector<SettingListRules> lists {
        {.key = "client_reqs_exclude",
         .options = ClientReqOptions,
         .ids = ClientReqIdsIn,
         .text = FormatClientReqIds,
         .leavesEnough = +[](const Ids& ids, const Ids*) { return ClientReqExcludeLeavesEnough(ids); }},
        {.key = "prestige_exclude",
         .options = +[] { return PrestigeOptions(PrestigeExcludeOptions()); },
         .ids = ClientReqIdsIn,
         .text = FormatClientReqIds,
         .leavesEnough = +[](const Ids& ids, const Ids*) { return PrestigeExcludeLeavesEnough(ids); }},
        // A showdown pick's card A also takes what prestige_exclude leaves: its ids count too.
        {.key = "showdown_prestige_exclude",
         .options = +[] { return PrestigeOptions(ShowdownPrestigeExcludeOptions()); },
         .ids = ClientReqIdsIn,
         .text = FormatClientReqIds,
         .leavesEnough =
             +[](const Ids& ids, const Ids* prestigeExclude) {
                 return ShowdownPrestigeExcludeLeavesEnough(ids, prestigeExclude ? *prestigeExclude
                                                                                 : DefaultPrestigeExclude());
             },
         .dependsOn = "prestige_exclude"},
        {.key = "dials_off", .options = DialOptions, .ids = DialsIn, .text = DialsText},
        {.key = "sensor_dials_off", .options = SensorDialOptions, .ids = SensorDialsIn, .text = SensorDialsText},
        {.key = "random_loadout_briefcase_exclude",
         .options = CaseModelOptions,
         .ids = CaseModelsIn,
         .text = FormatClientReqIds,
         .leavesEnough = +[](const Ids& ids, const Ids*) { return !CaseModelIdsOn(ids).empty(); },
         .lockedTip = "Uncheck another first: at least one stays unchecked.",
         .lockedFooter = "The dimmed one stays unchecked: at least one must be."},
    };

    for (SettingListRules& list : lists) {
        if (list.lockedTip.empty())
            list.lockedTip = "Uncheck another first: the shuffle needs enough left to pick from.";

        if (list.lockedFooter.empty())
            list.lockedFooter = "The dimmed ones must stay unchecked: the shuffle needs enough left to pick from.";
    }

    return lists;
}

// --- Choices ---

// variant_force's variants are named as their chance rows are.
std::vector<SettingChoiceName> ChoiceNames(const ModSettings& mod) {
    std::vector<SettingChoiceName> names {
        {"variant_force", "", "Off: the chances decide"},
        {"variant_force", "none", "Every map stays normal"},
        {"client_reqs_mode", "campaign", "A list per syndicate"},
        {"client_reqs_mode", "mission", "Every allowed objective"},
    };

    constexpr std::string_view kChance = "variant_chance_";

    for (const SettingInfo* info : mod.rows) {
        if (info->key.starts_with(kChance))
            names.push_back({"variant_force", info->key.substr(kChance.size()), info->label});
    }

    return names;
}

// The tab, section by section. A group that holds only the Randomizer's own rows lists no keys: they are
// RandomizerRows' of that group, in order. Any other lists every row it shows, in order, whoever owns it. A row not
// listed is not in the mod (gear_slots: the Randomizer has Random gear slots).
struct GroupRows {
    const SettingGroup* group;
    std::vector<std::string_view> keys;
};

struct SectionRows {
    const SettingSection* section;
    std::vector<GroupRows> groups;
};

std::vector<SectionRows> Tab() {
    return {
        {&sections::General,
         {
             {&groups::General,
              {
                  "enabled",
                  "check_for_updates",
                  "update_channel",
                  "auto_update",
              }},
         }},
        {&sections::WeaponsGear,
         {
             {&groups::Loadout,
              {
                  "random_loadout",
                  "random_loadout_holsterable_only",
                  "random_loadout_objective_items",
                  "random_loadout_lockpick_first",
                  "npc_item_labels",
                  "npc_item_labels_range",
                  "npc_item_labels_keys",
                  "pickup_notice",
              }},
             {&groups::Briefcases,
              {
                  "random_loadout_briefcase_chance",
                  "random_loadout_briefcase_exclude",
                  "long_melee_briefcase",
              }},
             {&groups::GearSlots, {}},
             {&groups::FreeItems,
              {
                  "grant_coin",
                  "grant_fish",
                  "grant_lethal_poison",
                  "grant_makeshift_explosive",
                  "lockpick_grant",
                  "lockpick_nails",
              }},
             {&groups::Supplier,
              {
                  "supplier_steer",
                  "supplier_steer_gear",
                  "supplier_force_pick",
                  "supplier_small_zone",
              }},
             {&groups::Crates, {}},
             {&groups::Rarity, {}},
             {&groups::WeaponsMisc,
              {
                  "holster_long_melee",
                  "concealable_mace",
                  "guard_weapons",
                  "legal_sniper_rifles",
              }},
         }},
        {&sections::Maps,
         {
             {&groups::Variants, {}},
             {&groups::Starts, {}},
             {&groups::Doors, {}},
             {&groups::Targets, {}},
             {&groups::Enforcers, {}},
         }},
        {&sections::Guards,
         {
             {&groups::Dials, {}},
             {&groups::Senses, {}},
             {&groups::Footsteps,
              {
                  "footsteps",
                  "footsteps_investigate",
                  "footsteps_investigate_chance",
                  "footsteps_crouch_run",
                  "footsteps_crouch_walk",
                  "footsteps_run",
                  "footsteps_crouch_walk_slow",
                  "footsteps_walk_slow",
                  "footsteps_walk",
                  "footsteps_walk_range",
                  "footsteps_walk_slow_range",
                  "footsteps_run_range",
                  "footsteps_crouch_walk_range",
                  "footsteps_crouch_walk_slow_range",
                  "footsteps_crouch_run_range",
                  "footsteps_sigma",
                  "footsteps_lean",
                  "footsteps_min",
                  "footsteps_max",
              }},
             {&groups::Backup,
              {
                  "backup_guard",
                  "backup_guard_chance",
                  "backup_guard_delay_min",
                  "backup_guard_delay_max",
                  "backup_guard_notice",
              }},
             {&groups::SickNpcs,
              {
                  "new_york_toilet_fix",
                  "sick_spot_kills",
                  "sick_spot_kill_boost",
              }},
         }},
        {&sections::ObjectivesMoney,
         {
             {&groups::ClientReqs, {}},
             {&groups::Prestige,
              {
                  "prestige_shuffle",
                  "prestige_exclude",
                  "showdown_prestige_shuffle",
                  "showdown_prestige_exclude",
                  // After the shuffle switches on purpose, though checkboxes go A-Z.
                  "arrange_meeting_fix",
              }},
             {&groups::TimedObjectives,
              {
                  "timed_objectives",
                  "timed_trial_base",
                  "timed_trial_per_target",
                  "timed_trial_pace",
                  "timed_trial_pace_percent",
                  "timed_get_disguises",
                  "timed_hide_and_seek",
                  "timed_silent_takedown",
                  "timed_pacify_suspects",
                  "timed_random",
                  "timed_random_seconds",
              }},
             {&groups::Showdowns,
              {
                  "suspect_look_marks",
              }},
             {&groups::Money,
              {
                  "payouts",
                  "payout_same_base",
                  "payout_sigma",
                  "payout_lean",
                  "payout_min",
                  "payout_max",
                  "payout_jackpot_chance",
                  "payout_jackpot_bonus",
                  "waive_death_penalty",
              }},
             {&groups::Loot, {}},
         }},
        {&sections::Safehouse,
         {
             {&groups::Safehouse,
              {
                  "safehouse_coin",
                  "supply_crate_coin",
                  "fishing_script",
                  "put_gear_away",
              }},
         }},
        {&sections::Advanced,
         {
             {&groups::Logs,
              {
                  "log_ai_difficulty",
                  "log_common_objectives",
                  "log_door_locks",
                  "log_missions",
                  "log_loadout",
                  "log_map_variants",
                  "log_money",
                  "log_prestige_cards",
                  "log_safehouse",
                  "log_supplier_crates",
                  "log_targets",
                  "log_weapons",
                  "log_safe_spots",
              }},
             {&groups::Testing,
              {
                  "probe_npc_item_labels_all",
                  "probe_roles",
                  "probe_blend_start",
                  "probe_hero_spawn",
                  "probe_effective_values",
              }},
         }},
    };
}

// The Randomizer's words for rows other owners define: its features add to what they do or log.
std::vector<SettingOverride> Words() {
    return {
        {.key = "check_for_updates", .help = kQolUpdateHelp},
        {.key = "log_ai_difficulty",
         .label = "Log: AI difficulty rolls",
         .help = "Logs the AI difficulty values, guard senses and footstep ranges the mod rolls for each mission, and "
                 "where "
                 "poisoned NPCs go to throw up."},
        {.key = "log_missions",
         .label = "Log: level loads and syndicate seeds",
         .help =
             "Logs each level load (with the bricks the game loads for it), the syndicate seed and which of the mod's "
             "features run in it."},
        {.key = "footsteps_walk_range",
         .help = "How far away guards hear 47 walking, before each mission's random change.",
         .parent = "footsteps"},
        {.key = "footsteps_walk_slow_range",
         .help = "How far away guards hear 47 walking slowly, before each mission's random change.",
         .parent = "footsteps"},
        {.key = "footsteps_run_range",
         .help = "How far away guards hear 47 running, before each mission's random change.",
         .parent = "footsteps"},
        {.key = "footsteps_crouch_walk_range",
         .help = "How far away guards hear 47 crouch walking, before each mission's random change.",
         .parent = "footsteps"},
        {.key = "footsteps_crouch_walk_slow_range",
         .help = "How far away guards hear 47 crouch walking slowly, before each mission's random change.",
         .parent = "footsteps"},
        {.key = "footsteps_crouch_run_range",
         .help = "How far away guards hear 47 crouch running, before each mission's random change.",
         .parent = "footsteps"},
        {.key = "log_loadout",
         .label = "Log: loadout and free items",
         .help = "Logs the random loadout's plan, the items 47 gets, the gear wall items the mission lends him, and "
                 "the gear "
                 "put away after missions."},
        {.key = "log_money",
         .label = "Log: payouts and loot amounts",
         .help = "Logs the payout the mod sets for each objective, the merces it puts in each safe, crate, courier "
                 "and bank "
                 "vault, what each one pays, every gain of merces in a mission, and whether each bystander's death "
                 "costs merces."},
        {.key = "log_prestige_cards",
         .label = "Log: prestige card picks",
         .help = "Logs the prestige cards the laptop offers and how they were drawn."},
        {.key = "log_supplier_crates",
         .label = "Log: supplier and supply crates",
         .help = "Logs how the mod changes the supplier's odds and picks, what each supply crate offers (its items and "
                 "guns) "
                 "and what you take, and why any of it was left as the game made it."},
        {.key = "log_weapons",
         .label = "Log: weapon rarities, holstering, briefcases and sniper rifles",
         .help = "Logs the shuffled weapon rarities, the long melee weapons and the mace 47 can now holster, the "
                 "briefcases "
                 "long melee weapons now fit in and the disguises where sniper rifles were made legal."},
        {.key = "probe_npc_item_labels_all",
         .help = "Labels every gun, tool and key the NPCs near 47 carry, including ones 47 already owns or carries, to "
                 "check "
                 "the NPC item labels. Shows the labels even with \"Label NPCs carrying items you don't own\" off (at "
                 "its Label "
                 "range). The \"npc labels:\" lines written to the log (Log: loadout and free items) mark the items "
                 "only this "
                 "shows. Off for normal play."},
    };
}

// The row's entry in p_Overrides, added if it has none, gets the group.
void ShowUnder(std::vector<SettingOverride>& p_Overrides, std::string_view p_Key, const SettingGroup& p_Group) {
    auto at = std::find_if(p_Overrides.begin(), p_Overrides.end(),
                           [p_Key](const SettingOverride& entry) { return entry.key == p_Key; });

    if (at == p_Overrides.end())
        at = p_Overrides.insert(at, {.key = p_Key});

    at->group = &p_Group;
}

ModSettings Make() {
    ModSettings mod;
    const std::vector<const SettingInfo*> owned =
        SettingRows({CoreRows(), AiLogRows(), QolRows(), FootstepsRows(), BackupRows(), RandomizerRows()});
    mod.overrides = Words();

    for (const SectionRows& section : Tab()) {
        SettingSectionLayout layout {section.section, {}};

        for (const GroupRows& group : section.groups) {
            layout.groups.push_back(group.group);

            if (group.keys.empty()) {
                for (const SettingInfo& info : RandomizerRows()) {
                    if (info.group == group.group)
                        mod.rows.push_back(&info);
                }
            }

            for (const std::string_view key : group.keys) {
                const auto at = std::find_if(owned.begin(), owned.end(),
                                             [key](const SettingInfo* info) { return info->key == key; });

                // A key no owner has: the tests find it missing.
                if (at == owned.end())
                    continue;

                mod.rows.push_back(*at);

                if ((*at)->group != group.group)
                    ShowUnder(mod.overrides, key, *group.group);
            }
        }

        mod.sections.push_back(std::move(layout));
    }

    mod.foldsLoneGroups = true;
    mod.intros = {QolLogsIntro(EditionOf(Edition::Randomizer).modName,
                               "items, loadouts, objectives, win times, syndicate seeds and file paths on your PC"),
                  {&groups::TimedObjectives,
                   std::string(groups::TimedObjectives.intro) +
                       " By default, none of these objectives are offered: uncheck them in the Never pick lists under "
                       "Prestige objectives first. The first list is for normal missions and showdowns. Pacify "
                       "Suspects - Silent is in the second, for showdowns only."}};
    mod.choiceNames = ChoiceNames(mod);

    for (const std::vector<SettingChoiceName>& names : {CoreChoiceNames(), QolChoiceNames()})
        mod.choiceNames.insert(mod.choiceNames.end(), names.begin(), names.end());

    mod.timings = {
        QolLoadWords(),
        {SettingApplies::NextSyndicate, "with the next syndicate you choose", "the next syndicate you choose",
         "next syndicate", "the common objectives, which change with the next syndicate you choose"},
    };
    mod.lists = Checklists();
    // Built, then moved in, as Essentials' is.
    mod.notes = std::vector<SettingNote> {
        {"timed_trial_per_target",
         +[](const SettingLookup& value) {
             const TimedRandom random = ReadTimedRandom(value);
             return SetTimesText(ReadTimedSettings(value), random.on ? random.amount : 0);
         }},
    };
    // log_safe_spots is read with its feature, not here.
    mod.topicsToLoad = {
        &topics::Missions,      &topics::Loadout,     &topics::SupplierCrates, &topics::CommonObjectives,
        &topics::PrestigeCards, &topics::MapVariants, &topics::Targets,        &topics::DoorLocks,
        &topics::Weapons,       &topics::Money,       &topics::AiDifficulty,   &topics::Safehouse,
    };
    mod.topicsToShow = {
        &topics::Missions,     &topics::Loadout,          &topics::SupplierCrates, &topics::Weapons,
        &topics::MapVariants,  &topics::SafeSpots,        &topics::DoorLocks,      &topics::Targets,
        &topics::AiDifficulty, &topics::CommonObjectives, &topics::PrestigeCards,  &topics::Money,
        &topics::Safehouse,
    };
    mod.startValues = {CoreStartValue, QolStartValue, FootstepsStartValue, BackupStartValue, StartValue};
    IndexSettings(mod);
    return mod;
}

} // namespace

TimedRandom ReadTimedRandom(const SettingLookup& p_Value) {
    return {ReadSettingBool(RandomizerRows(), "timed_random", p_Value),
            ReadSettingInt(RandomizerRows(), "timed_random_seconds", p_Value)};
}

TimedRandom ReadTimedRandom(const std::map<std::string, std::string>& p_Texts) {
    return ReadTimedRandom(LookupIn(p_Texts));
}

const ModSettings& RandomizerSettings() {
    static const ModSettings s_Mod = Make();
    return s_Mod;
}

} // namespace fr
