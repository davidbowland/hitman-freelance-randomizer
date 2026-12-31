#pragma once

#include "ClientReqs.h"
#include "CrateGunMath.h"
#include "CrateItems.h"
#include "Dials.h"
#include "Footsteps.h"
#include "GearSlots.h"
#include "Investigations.h"
#include "LootAmounts.h"
#include "PayoutScale.h"
#include "TimedLimits.h"
#include "TimedRoll.h"
#include "Variants.h"
#include "WeaponRarity.h"

#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// The randomizer's own settings. The quality-of-life ones, which Freelancer Essentials has too, are in fr::QolConfig
// (QolConfig.h).
// Shares and chances (target_pool_swap_min, crate_gun_chance, ...) are
// fractions here; the ini holds them in percent (fr::PercentToFraction).
struct RandomizerConfig {
    bool dials = true;
    // Random weapons from their own kits for eligible guards in Freelancer
    // missions (guard_weapons). Independent of Mode.
    bool guardWeapons = true;
    // Official map variant bricks in Freelancer missions, independent of Mode.
    bool variants = true;
    // The full map variants (randomizer/core/FullVariant.h): their packages are built
    // from the game's files at game start (full_map_variants). A pick always
    // loads the full version (the normal map when its checks fail). Off: the
    // mod removes its packages and never picks them; one its game files can't
    // build is never picked either (fr::AvailableVariantChances).
    bool fullMapVariants = true;
    // variant_chance_<option>: the percent of a map's missions that get each
    // option (fr::VariantChanceKey; the rest keep the normal map).
    VariantChances variantChances = DefaultVariantChances();
    // An option name ("none", "the_source", "patient_zero", ...;
    // ParseVariantForce) that replaces the seeded pick where it is offered,
    // whatever its chance. Empty: no override.
    std::string variantForce;
    // Random per-objective payout scale in Freelancer scenes (missions and
    // the safehouse): factor per entry from the campaign seed and entry id
    // (payout_lean, slightly down by default), amounts shown rounded to 50 and
    // at least 500, cheap normal entries scaled from 1,000, and a seeded
    // jackpot on some normal entries (PayoutScale.h).
    bool payouts = true;
    // payout_sigma 0.5 and payout_lean -0.1; also what invalid ini values fall
    // back to.
    PayoutScaleConfig payoutScale {0.5, 0.5, 2.5, -0.1};
    // Loot amounts: in Freelancer missions, each money item (safe, supply
    // crate merces, money mule, the loose merces in New York's bank vault) and
    // that vault's server rack (kind vault) gets its own seeded amount (LootAmounts.h). Independent of Mode.
    bool lootAmounts = true;
    // Each range's least and most amount (loot_amount_<kind>_min / _max), by
    // fr::LootRangeKind: safe, crate, mule, vault (fr::DefaultLootAmountBounds).
    std::array<LootAmountBounds, kLootRanges> lootBounds {{{1500, 10000}, {250, 5000}, {250, 3500}, {4000, 25000}}};
    // Crate items (crate_items, crate_all_tools_chance, crate_merces_chance, crate_items_unloaded,
    // crate_even_boxes, crate_level_items): each supply crate's contents planned by the mod: a gun
    // crate, a tool crate, a merces crate or a regular crate of the map's
    // items (with crate_level_items also the items lying around the level),
    // large items alone (CrateItems.h).
    CrateItemsConfig crateItems;
    // Crate guns: with crate_items, whether and how often a crate holds one
    // unowned gun, alone (crate_guns, crate_gun_chance, the rarity multipliers);
    // without, a seeded roll per opened supply crate steers a hit crate to the
    // weapon pool with weighted firearms (CrateGunMath.h).
    CrateGunsConfig crateGuns;
    // Stock steering (StockSteerMath.h), weights only, never an owned gun:
    // the supplier's eligible guns equally likely within their slot. Runs the
    // supplier walk in missions (SupplierWalk.h).
    bool supplierSteer = true;
    // With supplierSteer: the supplier's non-gun slots too (one family of the
    // options in no selector, StockSteerMath.h).
    bool supplierSteerGear = true;
    // Supplier force pick (SupplierForcePick.h): a gun selector that stays
    // silent at a visit although it has an eligible gun gets its Pick
    // signaled by the mod once the other slots have rolled. Runs the
    // supplier walk too.
    bool supplierForcePick = true;
    // Target pool shuffle (target_pool): in mild missions, replace a seeded
    // share of the target pool with other always-present scene actors
    // (TargetPool.h). Independent of Mode.
    bool targetPool = true;
    double targetPoolSwapMin = 0.35; // fr::kDefaultTargetPoolSwapMin: each mission load draws its share in [min, max]
    double targetPoolSwapMax = 1.0;  // fr::kDefaultTargetPoolSwapMax
    bool targetPoolAnyGuard = true;  // fr::kDefaultTargetPoolAnyGuard: any guard of the pool's bricks may join
    // Enforcer shuffle (enforcers): in missions and showdowns, move a drawn
    // share of the enforced-outfit lists 1:1 to other actors of the same type
    // (Enforcers.h). Independent of Mode.
    bool enforcers = true;
    double enforcersShareMin = 0.55;      // fr::kDefaultEnforcerShareMin: the share is drawn in [min, max]
    double enforcersShareMax = 0.9;       // fr::kDefaultEnforcerShareMax
    bool enforcersAnyBrick = true;        // fr::kDefaultEnforcerAnyBrick: lists may move to another brick
    bool enforcersIncludeTargets = true;  // fr::kDefaultEnforcerIncludeTargets: possible targets take part
    bool enforcersIncludeLate = true;     // fr::kDefaultEnforcerIncludeLate: start-disabled actors take part
    bool enforcersIncludeSentries = true; // fr::kDefaultEnforcerIncludeSentries: sentries take part
    // Blend starts (Starting locations; randomizer/mod/BlendStart.h, randomizer/core/BlendStartPlan.h): a mission may
    // start 47 blended in at a hide in plain sight spot instead of at Freelancer's start. blend_starts is the master
    // switch: off, none; on, the share is blendStartChance (blend_start_chance, a fraction), unless
    // even_starting_locations is on too: then the spots count as extra starting locations, each start as likely, and
    // the chance is ignored.
    bool evenStartingLocations = true;
    bool blendStarts = true;
    double blendStartChance = 0.35;
    // Door lock shuffle (door_locks): in missions and showdowns, a drawn
    // share of the locked lockpickable doors unlock and as many unlocked ones
    // lock (DoorLocks.h).
    bool doorLocks = true;
    double doorLocksShareMin = 0.5; // fr::kDefaultDoorLockShareMin: the share is drawn in [min, max]
    double doorLocksShareMax = 1.0; // fr::kDefaultDoorLockShareMax
    // Client requirements shuffle: when a campaign is picked, each mild
    // location's optional client requirements are replaced by seeded picks
    // (ClientReqs.h). On by default; the game's picks and the planned ones are
    // logged either way.
    bool clientReqs = true;
    std::set<int32_t> clientReqsExclude {3, 4, 18,
                                         72}; // never picked (client_reqs_exclude, fr::kDefaultClientReqExclude)
    ClientReqMode clientReqsMode = kDefaultClientReqMode; // client_reqs_mode: campaign pool or per mission
    // Weapon rarity shuffle: firearms' Evergreen_Rarity permuted per campaign
    // (WeaponRarity.h). On by default.
    bool weaponRarity = true;
    double weaponRarityKeepMin = kDefaultWeaponRarityKeepMin; // weapon_rarity_keep_min
    double weaponRarityKeepMax = kDefaultWeaponRarityKeepMax; // weapon_rarity_keep_max
    bool weaponRarityCapacity = true;          // weapon_rarity_capacity: capacity cost follows the rarity change
    bool randomLoadout = true;                 // random_loadout: fill the free gear slots at mission start
    double randomLoadoutDelay = 1.0;           // random_loadout_delay: game seconds after the packed items
    bool randomLoadoutHolsterableOnly = false; // random_loadout_holsterable_only: no item that comes in a briefcase
    // random_loadout_briefcase_chance (a fraction): the chance that a Freelancer mission's briefcase comes as another
    // model, the bouquet or the bag, for the player's packed briefcase and the loadout's own briefcase delivery
    // (CaseModels.h, fr::ChooseCaseModel)
    double randomLoadoutBriefcaseChance = 0.95;
    // random_loadout_briefcase_exclude: the setting ids of the entries it never picks (none by default); it picks
    // from the rest (fr::CaseModelIdsOn), each with the same odds
    std::set<int32_t> randomLoadoutBriefcaseExclude;
    bool randomLoadoutLockpickFirst = true; // random_loadout_lockpick_first: a lockpick is planned before anything else
    bool randomLoadoutObjectiveItems = true; // random_loadout_objective_items: plan what the objectives need
    // Gear slots (GearSlots.h): each campaign's number of gear slots, drawn from its seed between the two, instead of the
    // number the player has earned. On by default.
    bool randomGearSlots = true;                          // random_gear_slots
    int32_t randomGearSlotsMin = kDefaultGearSlotsFewest; // random_gear_slots_min
    int32_t randomGearSlotsMax = kDefaultGearSlotsMost;   // random_gear_slots_max (fr::ClampGearSlotRange)
    // Heard footsteps investigated, backup guards (Investigations.h): ini footsteps_investigate(_chance), backup_guard*.
    InvestigationConfig investigations;
    // Four of the five Advanced > Testing tools (groups::Testing), all off by default; the fifth,
    // probeNpcItemLabelsAll, is in fr::QolConfig.
    // The NPC movement recorder (probe_roles, "Record NPC movement (for mapping new variants)";
    // randomizer/mod/RolesProbe.h). Also the variant spot report (randomizer/core/SpotProbe.h) and the crate spot lines
    // (randomizer/mod/CrateGuns.h).
    bool probeRoles = false;
    // The effective-value check (probe_effective_values, "Verify the AI uses the mod's difficulty";
    // randomizer/mod/EffectiveValues.h): it spawns the game's difficulty readers in each mission.
    bool probeEffectiveValues = false;
    // The blend start probe (probe_blend_start, "Start at each blend spot in turn"; randomizer/mod/BlendStart.h): it
    // moves a hero spawn onto a HIPS setpiece and tries to start 47 blended in there, in each Freelancer mission.
    bool probeBlendStart = false;
    // The spawn probe (probe_hero_spawn, "Start at each spawn in turn"; randomizer/mod/BlendStart.h): it starts 47 at
    // the loaded scene's next hero spawn in each Freelancer mission, ahead of the blend start probe.
    bool probeHeroSpawn = false;
    // Prestige card shuffle: the laptop's three cards drawn from the campaign
    // seed (PrestigeCards.h). On by default; vanilla whenever anything is unexpected.
    bool prestigeShuffle = true;
    // Prestige objectives the shuffle never draws (prestige_exclude, fr::kDefaultPrestigeExclude).
    std::set<int32_t> prestigeExclude {115};
    // Before a showdown, the prestige cards are showdown objectives (showdown_prestige_shuffle).
    bool showdownPrestigeShuffle = true;
    // Showdown objectives the shuffle never draws (showdown_prestige_exclude, fr::kDefaultShowdownPrestigeExclude).
    std::set<int32_t> showdownPrestigeExclude;
    // The timed prestige objectives' limits (TimedLimits.h), read by ReadTimedSettings: timed_objectives,
    // timed_trial_base, timed_trial_per_target, timed_get_disguises, timed_hide_and_seek, timed_silent_takedown,
    // timed_pacify_suspects, timed_pace, timed_pace_percent.
    TimedSettings timed;
    // Random time limits (TimedRoll.h): each mission's change to the timed objectives' limits. ini timed_random,
    // timed_random_seconds.
    TimedRandom timedRandom;
    // Footstep hearing (Footsteps.h), whatever dials says: turns the
    // footstep entries on (Toggle) at a configured range per gait, rolled
    // like a dial (never those in off). ini footsteps, footsteps_<gait>, footsteps_<gait>_range.
    FootstepConfig footsteps = DefaultFootstepConfig();
    // Sensor dials (SensorDials.h): with dials, roll the professional shared
    // sensor's floats and focus-cone ranges. ini sensor_dials, sensor_dials_off.
    bool sensorDials = true;
    std::set<std::string> sensorOff;
    // dials_sigma, dials_lean, dials_min, dials_max; also what invalid ini
    // values fall back to.
    RollConfig roll {0.7, 0.5, 0.4, 3.0};
    std::set<int32_t> off; // dials_off: the AI difficulty values never changed
};

// What a scene gets.
enum class Mode {
    NotMission, // not a Freelancer mission: nothing changed
    DialsOff,   // Freelancer mission, dials = false
    Dials,      // roll AI dials
};

// The dials' own writes happen only in Freelancer missions, and only with dials. The footsteps have their own switch.
Mode ChooseMode(const RandomizerConfig& cfg, bool isMission);

const char* ModeName(Mode mode);

// The mode changes values (dials).
bool ModeWrites(Mode mode);

// The three parameters the scene start check lists: EDP_AIAttentionGainMultiplier,
// EDP_HearRangeFootstepRun and EDP_HearRangeGunShot. Attention gain is not a
// dial (Freelancer has no Professional entry for it), so its line is a control:
// it should show "pro.repo written [none]".
std::array<int32_t, 3> CheckedParams(Mode mode);

// The multiplier the mode applies to one value of param loaded as base, or
// empty when the mode leaves it alone: dials as DecideDial decides (not in the
// table, off, or base 0: empty), nothing in the modes that change nothing and
// for the footstep gaits, which have their own switch and roll (DecideFootstep). The
// same for every value of a parameter (base only decides a dial's zero skip).
std::optional<double> ModeFactor(Mode mode, const RandomizerConfig& cfg, int32_t seed, std::string_view scene,
                                 int32_t param, double base);

// Footsteps' own switch once needed Random AI difficulty (dials) too. True when this start must turn footsteps off, so
// a player who had dials off still hears none: an install from before this start whose ini has dials (empty: missing)
// off. The caller runs it only until [migration] footsteps_own_switch is set.
bool ShouldTurnFootstepsOff(bool existingInstall, std::optional<bool> dials);

// Parses a comma-separated list of EDifficultyParameter names. Entries are
// whitespace-trimmed; empty entries are ignored; unknown names are appended to
// unknownOut and skipped.
std::set<int32_t> ParseOffList(std::string_view csv, std::vector<std::string>& unknownOut);

} // namespace fr
