#pragma once

#include "GearSlots.h"
#include "Update.h"

#include <cstdint>
#include <string>

namespace fr {

// The settings shared code reads: the mod switch, the updater, the quality-of-life features (Randomizer and
// Essentials), Essentials' own gear slots, where the small editions run, and the log switches. The randomizer's own
// settings are in fr::RandomizerConfig (RandomizerConfig.h).
struct Config {
    bool enabled = true;
    // The updater (check_for_updates, update_channel, auto_update). The plugin
    // reads them once at game start and the menu changes them at once; these
    // fields hold what was read from the ini, for the settings table.
    bool checkForUpdates = true;
    bool autoUpdate = false;
    UpdateChannel updateChannel = UpdateChannel::Stable;
    // where_campaign, where_escalations, where_freelancer (Places.h): the mission types Backup Investigations and Loud
    // Footsteps run in. The other editions have no such settings.
    bool whereCampaign = true;
    bool whereEscalations = false;
    bool whereFreelancer = true;
    // waive_death_penalty (DeathCharge.h): a non-target's death the game says 47 did not cause takes no Merces.
    bool waiveDeathPenalty = true;
    // log_safe_spots, log only: where each safe can
    // appear in a Freelancer mission, which one the game picked, and a map
    // variant's entities near each (SafeSpots.h).
    bool logSafeSpots = true;
    // Small supplier zone (SupplierZoneMath.h): each supplier's busy box fitted
    // to the smallest one in the game. Runs the supplier walk too.
    bool supplierSmallZone = true;
    bool holsterLongMelee =
        true; // holster_long_melee: 47 can holster long melee weapons on his back (LongMeleeHolster.h)
    bool concealableMace =
        true; // concealable_mace: the mace is pocketable, with or without weapon_rarity (ConcealableMace.h)
    bool longMeleeBriefcase =
        true; // long_melee_briefcase: 47 can put long melee weapons in a briefcase (BriefcaseMelee.h)
    bool legalSniperRifles =
        true; // legal_sniper_rifles: a visible sniper rifle is legal where firearms are (LegalSniper.h)
    // pickup_notice (PickupNotice.h): "UNOWNED WEAPON" or "UNOWNED TOOL" over the item's name when 47 picks up an
    // item the player could keep but does not own. Independent of random_loadout.
    bool pickupNotice = true;
    // npc_item_labels (NpcItemLabels.h): labels over nearby NPCs naming the items they carry that the player could
    // keep but does not own; npc_item_labels_range: how near (m, 3D, in 5 m steps, fr::ClampNpcLabelRange);
    // npc_item_labels_keys: the labels also name keys and keycards 47 does not carry now. Independent of
    // random_loadout.
    bool npcItemLabels = true;
    double npcItemLabelsRange = 20.0;
    bool npcItemLabelsKeys = true;
    // suspect_look_marks (SuspectLooks.h): in showdowns, while 47 looks through the camera, a check or an X beside each
    // of the camera's clue rows for the suspect in view.
    bool suspectLookMarks = true;
    // Safehouse coin: the bird's nest coin always spawns (SafehouseCoin.h). On by
    // default.
    bool safehouseCoin = true;
    // Supply crate coin: in the safehouse's supply crate, the Outstanding Service coin is a stash item like the rest,
    // not a reward crate item (SupplyCrateCoin.h). On by default.
    bool supplyCrateCoin = true;
    // Fishing script: the safehouse's first three catches are a fish, the
    // fishing line and the pirate saber, weights only (FishingScript.h). On by
    // default.
    bool fishingScript = true;
    // put_gear_away (GearReturn.h): what goes back on the wall or in the tool case when a mission ends, "all", "owned"
    // or "off" (fr::ParsePutAway).
    std::string putGearAway = "owned";
    // Gear slots (GearSlots.h), Essentials only: the safehouse gives the player this many instead of the number
    // they've earned. kGearSlotsGameOwn, the default, leaves the game's own number alone.
    int32_t gearSlots = kGearSlotsGameOwn; // gear_slots (fr::ClampGearSlots)
    // Sick spot steer (SickSpots.h): emetic-poisoned NPCs prefer the vomit
    // spots where 47 can kill them (toilets, push and snap-and-toss spots).
    bool sickSpotKills = true;        // sick_spot_kills
    int32_t sickSpotKillBoost = 1000; // sick_spot_kill_boost: added to those spots' priority (fr::kSickBoostDefault)
    // New York toilet fix (ToiletSwitch.h): poisoned NPCs can use the toilet by the second-floor waiting lounge except
    // while the job applicant is in that bathroom; the game has it the other way around. On by default.
    bool newYorkToiletFix = true; // new_york_toilet_fix
    // Free items (ItemGrants.h): once a Freelancer mission plays, 47 gets each one he carries none of (by kind).
    bool grantMakeshiftExplosive = true; // grant_makeshift_explosive
    bool grantLethalPoison = true;       // grant_lethal_poison
    bool grantCoin = true;               // grant_coin
    bool grantFish = true;               // grant_fish
    // Lockpick grant (LockpickGrant.h): what 47 gets when he starts a mission with no lockpick, "off" or "nails"
    // (lockpick_grant); lockpick_nails: how many nails (fr::ClampLockpickNails).
    std::string lockpickGrant = "nails";
    int32_t lockpickNails = 5;
    // The log file's troubleshooting switches (LogTopics.h); each log_<topic>
    // is on by default.
    bool logMissions = true;
    bool logLoadout = true;
    bool logSupplierCrates = true;
    bool logCommonObjectives = true;
    bool logPrestigeCards = true;
    bool logMapVariants = true;
    bool logTargets = true;
    bool logDoorLocks = true;
    bool logWeapons = true;
    bool logMoney = true;
    bool logAiDifficulty = true;
    bool logSafehouse = true;
    // One of the five Advanced > Testing tools (SettingGroup::Testing), off by default; the other four are in
    // fr::RandomizerConfig.
    // The NPC item labels check (probe_npc_item_labels_all, "Label every item NPCs carry"; core/NpcItemLabels.h): the
    // labels name every keepable item and key, owned and carried ones too, and are shown even with npc_item_labels off.
    bool probeNpcItemLabelsAll = false;
    // arrange_meeting_fix (MeetingWatch.h): while the prestige objective is 135 Arrange Meeting, a meeting the game
    // confirms but never starts is started by firing the phone's Evergreen_Phone_MeetingStarted. On by default.
    bool arrangeMeetingFix = true;
};

} // namespace fr
