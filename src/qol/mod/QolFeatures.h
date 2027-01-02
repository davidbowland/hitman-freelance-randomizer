#pragma once

// The quality-of-life features (Freelancer Randomizer and Freelancer Essentials), with their settings and the calls
// between them. Each of those two mods owns one and puts its members in its event lists (FeatureLists).

#include "BackAttach.h"
#include "BriefcaseMeleeLists.h"
#include "CoinSpawn.h"
#include "CrateCoinFix.h"
#include "DeathPenalty.h"
#include "Feature.h"
#include "FeatureSteps.h"
#include "FishingSpot.h"
#include "FreeItems.h"
#include "GearReturn.h"
#include "GearSlotTotal.h"
#include "ItemOwnership.h"
#include "KeyLegal.h"
#include "LegalSniperKits.h"
#include "MaceConceal.h"
#include "MeetingWatch.h"
#include "MeleeHolster.h"
#include "MissionDetails.h"
#include "NpcItemLabels.h"
#include "NpcPassGate.h"
#include "PickupNoticeShow.h"
#include "QolConfig.h"
#include "ShowdownSelect.h"
#include "SickSpotSteer.h"
#include "SupplierSites.h"
#include "SuspectLooks.h"

#include <span>

class FreelancerMod;
class ProRepository;

class QolFeatures {
public:
    explicit QolFeatures(FreelancerMod& p_Core);
    QolFeatures(const QolFeatures&) = delete;
    QolFeatures& operator=(const QolFeatures&) = delete;

    // Every quality-of-life key into m_Config, each feature configured. gear_slots too, read only in a mod that has
    // its row: reading a key writes its default. The mod calls it before its own reads.
    void LoadConfig();
    // Init, once the item ownership state is loaded: the features' callbacks into each other.
    void Wire();
    // Whether a feature needs FreelancerMod's SignalInputPin detour.
    bool WantsInputPin() const;
    // Whether a feature needs FreelancerMod's ZEntityManager_ActivateEntity detour.
    bool WantsActivateEntity() const;

    // Game thread, in a Freelancer scene: the holsterable mace (concealable_mace) and long melee weapons
    // (holster_long_melee), each applied with its setting on, or restored with it off. Every weapon pro.repo write runs
    // these first, then the Randomizer's rarities; every restore elsewhere and ~FreelancerMod's do the same.
    void ApplyHolsters(const char* p_When);
    // Puts back what ApplyHolsters wrote and turns the back attach points off (outside Freelancer scenes, when
    // Essentials pauses, at mod unload). Game thread, or ~FreelancerMod.
    void RestoreHolsters(const char* p_When);

private:
    void LoadLockpickGrantConfig();
    void LoadPutGearAwayConfig();
    void LoadKeyLegalityConfig();

    FreelancerMod& m_Core;
    ProRepository& m_Repo;

public:
    fr::QolConfig m_Config; // written by LoadConfig only

    // The features, for the mod's lists and for the Randomizer's own features that use them.
    // In the order they are made; destroyed in reverse. A later one may use an earlier one (m_Ownership).
    MaceConceal m_Mace {m_Repo};            // holsterable mace (concealable_mace)
    MeleeHolster m_MeleeHolster {m_Repo};   // holsterable long melee weapons (holster_long_melee)
    BackAttach m_BackAttach;                // the back attach points of those weapons
    LegalSniperKits m_LegalSniper {m_Repo}; // legal sniper rifles in outfits that allow firearms (legal_sniper_rifles)
    BriefcaseMeleeLists m_MeleeBriefcase;   // long melee weapons fit in a briefcase (long_melee_briefcase)
    // What the player owns and 47 carries (the CPD, the item ledger), and the pickup judge: the pickup notice, the NPC
    // labels, the Arrange Meeting fix and putting gear away read it, and so does the Randomizer's loadout
    // (made after these).
    ItemOwnership m_Ownership {m_Repo};
    // Free items and the lockpick grant's giving (grant_*, lockpick_grant); takes m_Ownership's ledger hook. The
    // Randomizer's loadout registers its inputs with it.
    FreeItems m_FreeItems {m_Repo, m_Ownership};
    // Weapons back on the wall and tools in the tool case at a mission's exit (put_gear_away). The Randomizer's loadout
    // registers its lent items with it.
    GearReturn m_GearReturn {m_Ownership};
    GearSlotTotal m_GearSlots;       // the safehouse's gear slots (gear_slots, or the Randomizer's random_gear_slots)
    CoinSpawn m_Coin;                // safehouse coin (safehouse_coin)
    CrateCoinFix m_CrateCoin;        // the supply crate's Outstanding Service coin (supply_crate_coin)
    FishingSpot m_Fishing {m_Repo};  // safehouse fishing script (fishing_script)
    ShowdownSelect m_ShowdownSelect; // the showdown selected once it's the only mission left (showdown_auto_select)
    MissionDetails m_MissionDetails; // mission details kept after a prestige objective pick (mission_details_stay)
    PickupNoticeShow m_PickupNotice; // "UNOWNED WEAPON/TOOL" over the item's name on a new pickup (pickup_notice)
    // Labels over nearby NPCs naming the items they carry that the player could keep but does not own
    // (npc_item_labels; every item with probe_npc_item_labels_all); judged by m_Ownership.
    NpcItemLabels m_NpcLabels {[this](std::span<const fr::Guid> p_Items, bool p_Keys, bool p_All, bool p_NewWalk) {
                                   return m_Ownership.NpcLabelLines(p_Items, p_Keys, p_All, p_NewWalk);
                               },
                               [this](const fr::Guid& p_Id) { return m_Ownership.NpcItemName(p_Id); }};
    // In showdowns, a check or an X beside each of the camera's look rows for the suspect its STATUS box is about,
    // and a check beside each agenda or tell row that suspect was seen doing (suspect_look_marks).
    SuspectLookMarks m_SuspectMarks;
    MeetingWatch m_Meeting;        // Arrange Meeting fix (arrange_meeting_fix)
    DeathPenalty m_DeathPenalty;   // no Merces taken for deaths 47 did not cause (waive_death_penalty)
    SupplierSites m_SupplierSites; // the supplier walk and scene life, and the zone (supplier_small_zone)
    SickSpotSteer m_SickSpots;     // poisoned NPCs prefer vomit spots where 47 can kill them (sick_spot_kills)
    NpcPassGate m_NpcPass;         // 47 can walk through NPCs he bumped into (walk_past_npcs)
    // Keycard readers legal to use, and keys legal to pick up, in any disguise (key_legality).
    KeyLegal m_KeyLegal {[this](const fr::Guid& p_Id) { return m_Ownership.NpcItemName(p_Id); }};

private:
    FeatureSteps m_Steps;

public:
    // Their other acts, each for the list its comment names.
    Feature* const m_HolstersOnLoad;      // load, restart: ApplyHolsters in a Freelancer scene, else RestoreHolsters
    Feature* const m_PickupJudgeOnLoad;   // load, restart: the pickup judge, once every item a load gives is known
    Feature* const m_LegalSniperStage;    // stage
    Feature* const m_MeleeBriefcaseStage; // stage
    Feature* const m_ToiletSwitchFix;     // stage: New York's waiting room toilet (new_york_toilet_fix)
    Feature* const m_GearSlotsFrame;      // frame
    Feature* const m_ShowdownFrame;       // frame
    Feature* const m_HandoutPins;         // outputPins: "Inventory items" hands 47 his saved items
    Feature* const m_HolstersRestore;     // restore
};
