#include "RandomizerSettings.h"

#include "CaseModels.h"
#include "ClientReqs.h"
#include "DialInfo.h"
#include "EditionSettings.h"
#include "LootAmounts.h"
#include "ParamNames.h"
#include "PrestigeCards.h"
#include "RandomizerConfig.h"
#include "RandomizerLogTopics.h"
#include "SensorDials.h"
#include "SettingGroups.h"

#include <array>
#include <optional>
#include <set>
#include <span>
#include <string>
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

// A row of the table whose field is in RandomizerConfig, and its accessor: the field as ini text.
struct RandomizerRow {
    std::string_view key;
    std::string (*current)(const RandomizerConfig&);
};

// The accessor of a RandomizerConfig field as ini text.
#define FR_GET(expr) +[](const RandomizerConfig& c) { return SettingText(expr); }
// The accessor of a share or chance (a fraction in RandomizerConfig) as the ini's percent.
#define FR_PCT(expr) +[](const RandomizerConfig& c) { return SettingText(FractionToPercent(expr)); }

// In the table's order (SettingsTable.cpp): every row there with no accessor of its own.
// clang-format off
const std::array kRows = {
    RandomizerRow {"random_loadout", FR_GET(c.randomLoadout)},
    RandomizerRow {"random_loadout_holsterable_only", FR_GET(c.randomLoadoutHolsterableOnly)},
    RandomizerRow {"random_loadout_objective_items", FR_GET(c.randomLoadoutObjectiveItems)},
    RandomizerRow {"random_loadout_lockpick_first", FR_GET(c.randomLoadoutLockpickFirst)},
    RandomizerRow {"random_loadout_briefcase_chance", FR_PCT(c.randomLoadoutBriefcaseChance)},
    RandomizerRow {"random_loadout_briefcase_exclude",
        +[](const RandomizerConfig& c) { return FormatClientReqIds(c.randomLoadoutBriefcaseExclude); }},
    RandomizerRow {"random_gear_slots", FR_GET(c.randomGearSlots)},
    RandomizerRow {"random_gear_slots_min", FR_GET(c.randomGearSlotsMin)},
    RandomizerRow {"random_gear_slots_max", FR_GET(c.randomGearSlotsMax)},
    RandomizerRow {"supplier_steer", FR_GET(c.supplierSteer)},
    RandomizerRow {"supplier_steer_gear", FR_GET(c.supplierSteerGear)},
    RandomizerRow {"supplier_force_pick", FR_GET(c.supplierForcePick)},
    RandomizerRow {"crate_guns", FR_GET(c.crateGuns.on)},
    RandomizerRow {"crate_gun_chance", FR_PCT(c.crateGuns.poolChance)},
    RandomizerRow {"crate_guns_share", FR_PCT(c.crateGuns.gunShare)},
    RandomizerRow {"crate_guns_mult_common", FR_GET(c.crateGuns.rarityMult[0])},
    RandomizerRow {"crate_guns_mult_rare", FR_GET(c.crateGuns.rarityMult[1])},
    RandomizerRow {"crate_guns_mult_epic", FR_GET(c.crateGuns.rarityMult[2])},
    RandomizerRow {"crate_guns_mult_legendary", FR_GET(c.crateGuns.rarityMult[3])},
    RandomizerRow {"crate_items", FR_GET(c.crateItems.on)},
    RandomizerRow {"crate_all_tools_chance", FR_PCT(c.crateItems.toolsChance)},
    RandomizerRow {"crate_merces_chance", FR_PCT(c.crateItems.mercesChance)},
    RandomizerRow {"crate_level_items", FR_GET(c.crateItems.levelItems)},
    RandomizerRow {"crate_items_unloaded", FR_GET(c.crateItems.unloaded)},
    RandomizerRow {"crate_even_boxes", FR_GET(c.crateItems.evenBoxes)},
    RandomizerRow {"weapon_rarity", FR_GET(c.weaponRarity)},
    RandomizerRow {"weapon_rarity_keep_min", FR_PCT(c.weaponRarityKeepMin)},
    RandomizerRow {"weapon_rarity_keep_max", FR_PCT(c.weaponRarityKeepMax)},
    RandomizerRow {"weapon_rarity_capacity", FR_GET(c.weaponRarityCapacity)},
    RandomizerRow {"guard_weapons", FR_GET(c.guardWeapons)},
    RandomizerRow {"variants", FR_GET(c.variants)},
    RandomizerRow {"variant_force", +[](const RandomizerConfig& c) { return c.variantForce; }},
    RandomizerRow {"full_map_variants", FR_GET(c.fullMapVariants)},
    RandomizerRow {"variant_chance_the_mutiny", FR_GET(ChanceOf(c.variantChances, kTheMutiny))},
    RandomizerRow {"variant_chance_the_ex_dictator", FR_GET(ChanceOf(c.variantChances, kTheExDictator))},
    RandomizerRow {"variant_chance_the_food_critic", FR_GET(ChanceOf(c.variantChances, kTheFoodCritic))},
    RandomizerRow {"variant_chance_the_infiltrator", FR_GET(ChanceOf(c.variantChances, kTheInfiltrator))},
    RandomizerRow {"variant_chance_the_source", FR_GET(ChanceOf(c.variantChances, kTheSource))},
    RandomizerRow {"variant_chance_the_veteran", FR_GET(ChanceOf(c.variantChances, kTheVeteran))},
    RandomizerRow {"variant_chance_the_warlord", FR_GET(ChanceOf(c.variantChances, kTheWarlord))},
    RandomizerRow {"variant_chance_lust", FR_GET(ChanceOf(c.variantChances, kLust))},
    RandomizerRow {"variant_chance_the_drop", FR_GET(ChanceOf(c.variantChances, kTheDrop))},
    RandomizerRow {"variant_chance_liability", FR_GET(ChanceOf(c.variantChances, kLiability))},
    RandomizerRow {"variant_chance_gluttony", FR_GET(ChanceOf(c.variantChances, kGluttony))},
    RandomizerRow {"variant_chance_the_rage", FR_GET(ChanceOf(c.variantChances, kTheRage))},
    RandomizerRow {"variant_chance_the_splitter", FR_GET(ChanceOf(c.variantChances, kTheSplitter))},
    RandomizerRow {"variant_chance_the_bookkeeper", FR_GET(ChanceOf(c.variantChances, kTheBookkeeper))},
    RandomizerRow {"variant_chance_the_chameleon", FR_GET(ChanceOf(c.variantChances, kTheChameleon))},
    RandomizerRow {"variant_chance_the_mercenary", FR_GET(ChanceOf(c.variantChances, kTheMercenary))},
    RandomizerRow {"variant_chance_garden_show", FR_GET(ChanceOf(c.variantChances, kGardenShow))},
    RandomizerRow {"variant_chance_sloth", FR_GET(ChanceOf(c.variantChances, kSloth))},
    RandomizerRow {"variant_chance_collector", FR_GET(ChanceOf(c.variantChances, kCollector))},
    RandomizerRow {"variant_chance_harbinger", FR_GET(ChanceOf(c.variantChances, kHarbinger))},
    RandomizerRow {"variant_chance_procurers", FR_GET(ChanceOf(c.variantChances, kProcurers))},
    RandomizerRow {"variant_chance_the_ascensionist", FR_GET(ChanceOf(c.variantChances, kTheAscensionist))},
    RandomizerRow {"variant_chance_herbalist_party", FR_GET(ChanceOf(c.variantChances, kHerbalistParty))},
    RandomizerRow {"variant_chance_patient_zero", FR_GET(ChanceOf(c.variantChances, kPatientZero))},
    RandomizerRow {"variant_chance_snow_festival", FR_GET(ChanceOf(c.variantChances, kSnowFestival))},
    RandomizerRow {"variant_chance_the_controller", FR_GET(ChanceOf(c.variantChances, kTheController))},
    RandomizerRow {"variant_chance_the_fugitive", FR_GET(ChanceOf(c.variantChances, kTheFugitive))},
    RandomizerRow {"variant_chance_reflection", FR_GET(ChanceOf(c.variantChances, kReflection))},
    RandomizerRow {"variant_chance_the_surgeons", FR_GET(ChanceOf(c.variantChances, kTheSurgeons))},
    RandomizerRow {"variant_chance_appraiser", FR_GET(ChanceOf(c.variantChances, kAppraiser))},
    RandomizerRow {"variant_chance_stowaway", FR_GET(ChanceOf(c.variantChances, kStowaway))},
    RandomizerRow {"variant_chance_the_wizard", FR_GET(ChanceOf(c.variantChances, kTheWizard))},
    RandomizerRow {"variant_chance_the_angel_of_death", FR_GET(ChanceOf(c.variantChances, kTheAngelOfDeath))},
    RandomizerRow {"variant_chance_the_entertainer", FR_GET(ChanceOf(c.variantChances, kTheEntertainer))},
    RandomizerRow {"variant_chance_the_extractor", FR_GET(ChanceOf(c.variantChances, kTheExtractor))},
    RandomizerRow {"variant_chance_the_fixer", FR_GET(ChanceOf(c.variantChances, kTheFixer))},
    RandomizerRow {"variant_chance_the_gunrunner", FR_GET(ChanceOf(c.variantChances, kTheGunrunner))},
    RandomizerRow {"variant_chance_envy", FR_GET(ChanceOf(c.variantChances, kEnvy))},
    RandomizerRow {"variant_chance_heartbreaker", FR_GET(ChanceOf(c.variantChances, kHeartbreaker))},
    RandomizerRow {"variant_chance_iconoclast", FR_GET(ChanceOf(c.variantChances, kIconoclast))},
    RandomizerRow {"variant_chance_a_silver_tongue", FR_GET(ChanceOf(c.variantChances, kASilverTongue))},
    RandomizerRow {"variant_chance_the_undying", FR_GET(ChanceOf(c.variantChances, kTheUndying))},
    RandomizerRow {"variant_chance_the_undying_returns", FR_GET(ChanceOf(c.variantChances, kTheUndyingReturns))},
    RandomizerRow {"variant_chance_illusions_of_grandeur", FR_GET(ChanceOf(c.variantChances, kIllusionsOfGrandeur))},
    RandomizerRow {"variant_chance_holiday_hoarders", FR_GET(ChanceOf(c.variantChances, kHolidayHoarders))},
    RandomizerRow {"variant_chance_the_banker", FR_GET(ChanceOf(c.variantChances, kTheBanker))},
    RandomizerRow {"variant_chance_the_black_hat", FR_GET(ChanceOf(c.variantChances, kTheBlackHat))},
    RandomizerRow {"variant_chance_the_blackmailer", FR_GET(ChanceOf(c.variantChances, kTheBlackmailer))},
    RandomizerRow {"variant_chance_the_broker", FR_GET(ChanceOf(c.variantChances, kTheBroker))},
    RandomizerRow {"variant_chance_the_chef", FR_GET(ChanceOf(c.variantChances, kTheChef))},
    RandomizerRow {"variant_chance_the_director", FR_GET(ChanceOf(c.variantChances, kTheDirector))},
    RandomizerRow {"variant_chance_the_forger", FR_GET(ChanceOf(c.variantChances, kTheForger))},
    RandomizerRow {"variant_chance_the_identity_thief", FR_GET(ChanceOf(c.variantChances, kTheIdentityThief))},
    RandomizerRow {"variant_chance_the_paparazzo", FR_GET(ChanceOf(c.variantChances, kThePaparazzo))},
    RandomizerRow {"variant_chance_the_pharmacist", FR_GET(ChanceOf(c.variantChances, kThePharmacist))},
    RandomizerRow {"variant_chance_the_sensation", FR_GET(ChanceOf(c.variantChances, kTheSensation))},
    RandomizerRow {"variant_chance_embrace_of_the_serpent", FR_GET(ChanceOf(c.variantChances, kEmbraceOfTheSerpent))},
    RandomizerRow {"variant_chance_revolutionary", FR_GET(ChanceOf(c.variantChances, kRevolutionary))},
    RandomizerRow {"variant_chance_landslide", FR_GET(ChanceOf(c.variantChances, kLandslide))},
    RandomizerRow {"variant_chance_tod_ebola_night", FR_GET(ChanceOf(c.variantChances, kTodEbolaNight))},
    RandomizerRow {"variant_chance_the_bad_boy", FR_GET(ChanceOf(c.variantChances, kTheBadBoy))},
    RandomizerRow {"variant_chance_the_congressman", FR_GET(ChanceOf(c.variantChances, kTheCongressman))},
    RandomizerRow {"variant_chance_the_deceivers", FR_GET(ChanceOf(c.variantChances, kTheDeceivers))},
    RandomizerRow {"variant_chance_the_enforcer", FR_GET(ChanceOf(c.variantChances, kTheEnforcer))},
    RandomizerRow {"variant_chance_the_guru", FR_GET(ChanceOf(c.variantChances, kTheGuru))},
    RandomizerRow {"variant_chance_lighting_copperhead", FR_GET(ChanceOf(c.variantChances, kLightingCopperhead))},
    RandomizerRow {"variant_chance_the_prince", FR_GET(ChanceOf(c.variantChances, kThePrince))},
    RandomizerRow {"variant_chance_the_twin", FR_GET(ChanceOf(c.variantChances, kTheTwin))},
    RandomizerRow {"variant_chance_the_wildcard", FR_GET(ChanceOf(c.variantChances, kTheWildcard))},
    RandomizerRow {"variant_chance_a_bitter_pill", FR_GET(ChanceOf(c.variantChances, kABitterPill))},
    RandomizerRow {"variant_chance_serial_killer", FR_GET(ChanceOf(c.variantChances, kSerialKiller))},
    RandomizerRow {"even_starting_locations", FR_GET(c.evenStartingLocations)},
    RandomizerRow {"blend_starts", FR_GET(c.blendStarts)},
    RandomizerRow {"blend_start_chance", FR_PCT(c.blendStartChance)},
    RandomizerRow {"door_locks", FR_GET(c.doorLocks)},
    RandomizerRow {"door_locks_share_min", FR_PCT(c.doorLocksShareMin)},
    RandomizerRow {"door_locks_share_max", FR_PCT(c.doorLocksShareMax)},
    RandomizerRow {"target_pool", FR_GET(c.targetPool)},
    RandomizerRow {"target_pool_swap_min", FR_PCT(c.targetPoolSwapMin)},
    RandomizerRow {"target_pool_swap_max", FR_PCT(c.targetPoolSwapMax)},
    RandomizerRow {"target_pool_any_guard", FR_GET(c.targetPoolAnyGuard)},
    RandomizerRow {"enforcers", FR_GET(c.enforcers)},
    RandomizerRow {"enforcers_share_min", FR_PCT(c.enforcersShareMin)},
    RandomizerRow {"enforcers_share_max", FR_PCT(c.enforcersShareMax)},
    RandomizerRow {"enforcers_include_late", FR_GET(c.enforcersIncludeLate)},
    RandomizerRow {"enforcers_include_targets", FR_GET(c.enforcersIncludeTargets)},
    RandomizerRow {"enforcers_include_sentries", FR_GET(c.enforcersIncludeSentries)},
    RandomizerRow {"enforcers_any_brick", FR_GET(c.enforcersAnyBrick)},
    RandomizerRow {"dials", FR_GET(c.dials)},
    RandomizerRow {"dials_sigma", FR_GET(c.roll.sigma)},
    RandomizerRow {"dials_lean", FR_GET(c.roll.lean)},
    RandomizerRow {"dials_min", FR_GET(c.roll.clampMin)},
    RandomizerRow {"dials_max", FR_GET(c.roll.clampMax)},
    RandomizerRow {"dials_off", +[](const RandomizerConfig& c) { return OffNames(c.off); }},
    RandomizerRow {"sensor_dials", FR_GET(c.sensorDials)},
    RandomizerRow {"sensor_dials_off", +[](const RandomizerConfig& c) { return Join(c.sensorOff); }},
    RandomizerRow {"footsteps", FR_GET(c.footsteps.on)},
    RandomizerRow {"footsteps_crouch_run", FR_GET(c.footsteps.enabled[5])},
    RandomizerRow {"footsteps_crouch_walk", FR_GET(c.footsteps.enabled[3])},
    RandomizerRow {"footsteps_investigate", FR_GET(c.investigations.footstepsInvestigate)},
    RandomizerRow {"footsteps_investigate_chance", FR_GET(c.investigations.footstepsInvestigateChance)},
    RandomizerRow {"footsteps_run", FR_GET(c.footsteps.enabled[2])},
    RandomizerRow {"footsteps_crouch_walk_slow", FR_GET(c.footsteps.enabled[4])},
    RandomizerRow {"footsteps_walk_slow", FR_GET(c.footsteps.enabled[1])},
    RandomizerRow {"footsteps_walk", FR_GET(c.footsteps.enabled[0])},
    RandomizerRow {"footsteps_walk_range", FR_GET(c.footsteps.range[0])},
    RandomizerRow {"footsteps_walk_slow_range", FR_GET(c.footsteps.range[1])},
    RandomizerRow {"footsteps_run_range", FR_GET(c.footsteps.range[2])},
    RandomizerRow {"footsteps_crouch_walk_range", FR_GET(c.footsteps.range[3])},
    RandomizerRow {"footsteps_crouch_walk_slow_range", FR_GET(c.footsteps.range[4])},
    RandomizerRow {"footsteps_crouch_run_range", FR_GET(c.footsteps.range[5])},
    RandomizerRow {"footsteps_sigma", FR_GET(c.footsteps.roll.sigma)},
    RandomizerRow {"footsteps_lean", FR_GET(c.footsteps.roll.lean)},
    RandomizerRow {"footsteps_min", FR_GET(c.footsteps.roll.clampMin)},
    RandomizerRow {"footsteps_max", FR_GET(c.footsteps.roll.clampMax)},
    RandomizerRow {"backup_guard", FR_GET(c.investigations.backupGuard)},
    RandomizerRow {"backup_guard_chance", FR_GET(c.investigations.backupGuardChance)},
    RandomizerRow {"backup_guard_delay_min", FR_GET(c.investigations.backupGuardDelayMin)},
    RandomizerRow {"backup_guard_delay_max", FR_GET(c.investigations.backupGuardDelayMax)},
    RandomizerRow {"backup_guard_notice", FR_GET(c.investigations.backupGuardNotice)},
    RandomizerRow {"client_reqs", FR_GET(c.clientReqs)},
    RandomizerRow {"client_reqs_mode",
        +[](const RandomizerConfig& c) { return std::string(ClientReqModeName(c.clientReqsMode)); }},
    RandomizerRow {"client_reqs_exclude",
        +[](const RandomizerConfig& c) { return FormatClientReqIds(c.clientReqsExclude); }},
    RandomizerRow {"prestige_shuffle", FR_GET(c.prestigeShuffle)},
    RandomizerRow {"prestige_exclude",
        +[](const RandomizerConfig& c) { return FormatClientReqIds(c.prestigeExclude); }},
    RandomizerRow {"showdown_prestige_shuffle", FR_GET(c.showdownPrestigeShuffle)},
    RandomizerRow {"showdown_prestige_exclude",
        +[](const RandomizerConfig& c) { return FormatClientReqIds(c.showdownPrestigeExclude); }},
    RandomizerRow {"payouts", FR_GET(c.payouts)},
    RandomizerRow {"payout_same_base", FR_GET(c.payoutScale.sameBase)},
    RandomizerRow {"payout_sigma", FR_GET(c.payoutScale.sigma)},
    RandomizerRow {"payout_lean", FR_GET(c.payoutScale.lean)},
    RandomizerRow {"payout_min", FR_GET(c.payoutScale.min)},
    RandomizerRow {"payout_max", FR_GET(c.payoutScale.max)},
    RandomizerRow {"payout_jackpot_chance", FR_PCT(c.payoutScale.jackpotChance)},
    RandomizerRow {"payout_jackpot_bonus", FR_GET(c.payoutScale.jackpotBonus)},
    RandomizerRow {"loot_amounts", FR_GET(c.lootAmounts)},
    RandomizerRow {"loot_amount_vault_min", FR_GET(c.lootBounds[Loot(MoneyKind::Vault)].min)},
    RandomizerRow {"loot_amount_vault_max", FR_GET(c.lootBounds[Loot(MoneyKind::Vault)].max)},
    RandomizerRow {"loot_amount_safe_min", FR_GET(c.lootBounds[Loot(MoneyKind::Safe)].min)},
    RandomizerRow {"loot_amount_safe_max", FR_GET(c.lootBounds[Loot(MoneyKind::Safe)].max)},
    RandomizerRow {"loot_amount_crate_min", FR_GET(c.lootBounds[Loot(MoneyKind::Crate)].min)},
    RandomizerRow {"loot_amount_crate_max", FR_GET(c.lootBounds[Loot(MoneyKind::Crate)].max)},
    RandomizerRow {"loot_amount_mule_min", FR_GET(c.lootBounds[Loot(MoneyKind::Mule)].min)},
    RandomizerRow {"loot_amount_mule_max", FR_GET(c.lootBounds[Loot(MoneyKind::Mule)].max)},
    RandomizerRow {"probe_roles", FR_GET(c.probeRoles)},
    RandomizerRow {"probe_blend_start", FR_GET(c.probeBlendStart)},
    RandomizerRow {"probe_hero_spawn", FR_GET(c.probeHeroSpawn)},
    RandomizerRow {"probe_effective_values", FR_GET(c.probeEffectiveValues)},
};
// clang-format on

#undef FR_GET
#undef FR_PCT

std::optional<std::string> StartValue(std::string_view p_Key) {
    for (const LogTopic* const topic :
         {&topics::CommonObjectives, &topics::MapVariants, &topics::SafeSpots, &topics::DoorLocks, &topics::Targets}) {
        if (topic->Key() == p_Key)
            return SettingText(LogTopic::kOnByDefault);
    }

    for (const RandomizerRow& row : kRows) {
        if (row.key == p_Key)
            return row.current(RandomizerConfig {});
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
    return {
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

ModSettings Make() {
    ModSettings mod;
    mod.rows = HeldSettings(Edition::Randomizer);
    mod.sections = {
        {&sections::General, {&groups::General}},
        {&sections::WeaponsGear,
         {&groups::Loadout, &groups::Briefcases, &groups::GearSlots, &groups::FreeItems, &groups::Supplier,
          &groups::Crates, &groups::Rarity, &groups::WeaponsMisc}},
        {&sections::Maps, {&groups::Variants, &groups::Starts, &groups::Doors, &groups::Targets, &groups::Enforcers}},
        {&sections::Guards, {&groups::Dials, &groups::Senses, &groups::Footsteps, &groups::Backup, &groups::SickNpcs}},
        {&sections::ObjectivesMoney,
         {&groups::ClientReqs, &groups::Prestige, &groups::Showdowns, &groups::Money, &groups::Loot}},
        {&sections::Safehouse, {&groups::Safehouse}},
        {&sections::Advanced, {&groups::Logs, &groups::Testing}},
    };
    mod.foldsLoneGroups = true;
    mod.intros = {LogsIntro(Edition::Randomizer)};
    mod.choiceNames = ChoiceNames(mod);

    for (const SettingChoiceName& name : SharedChoiceNames())
        mod.choiceNames.push_back(name);

    mod.timings = {
        SafehouseLoadWords(),
        {SettingApplies::NextSyndicate, "with the next syndicate you choose", "the next syndicate you choose",
         "next syndicate", "the common objectives, which change with the next syndicate you choose"},
    };
    mod.lists = Checklists();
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
    mod.startValues = {SharedStartValue, StartValue};
    return mod;
}

} // namespace

const ModSettings& RandomizerSettings() {
    static const ModSettings s_Mod = Make();
    return s_Mod;
}

} // namespace fr
