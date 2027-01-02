#include "QolFeatures.h"

#include "FreelancerMod.h"
#include "ModLog.h"
#include "ModSettings.h"
#include "QolLogTopics.h"
#include "Scene.h"
#include "ToiletSwitchFix.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::string_view kSettings = FreelancerMod::kSettings;

} // namespace

QolFeatures::QolFeatures(FreelancerMod& p_Core)
    : m_Core(p_Core), m_Repo(p_Core.Repo()), m_HolstersOnLoad(m_Steps.OnSceneLoad([this](const SceneLoad& p_Load) {
          if (fr::IsFreelancerScene(p_Load.type))
              ApplyHolsters(p_Load.when);
          else
              RestoreHolsters(p_Load.restart ? "restart (not a Freelancer scene)"
                                             : "LoadScene (not a Freelancer scene)");
      })),
      m_PickupJudgeOnLoad(
          m_Steps.OnSceneLoad([this](const SceneLoad& p_Load) { m_Ownership.BuildPickupJudge(p_Load.when); })),
      m_LegalSniperStage(m_Steps.OnStage([this](ZEntitySceneContext*, ESceneLoadingStage p_Stage) {
          m_LegalSniper.OnLoadingStage(p_Stage, fr::IsFreelancerScene(m_Core.Type()));
      })),
      m_MeleeBriefcaseStage(m_Steps.OnStage([this](ZEntitySceneContext*, ESceneLoadingStage p_Stage) {
          m_MeleeBriefcase.OnLoadingStage(p_Stage, fr::IsFreelancerScene(m_Core.Type()));
      })),
      m_ToiletSwitchFix(m_Steps.OnStage([this](ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
          FixToiletSwitch(p_Stage, p_Context, m_Config.newYorkToiletFix);
      })),
      m_GearSlotsFrame(m_Steps.OnFrame([this](double) {
          // Not while the next scene loads: LoadScene has read the settings again, and the visit it ends keeps its
          // number.
          if (!m_Core.LoadPending())
              m_GearSlots.Tick();
      })),
      m_ShowdownFrame(m_Steps.OnFrame([this](double p_Dt) {
          // Not while the next scene loads: the visit is over, and nothing is selected as the player leaves.
          if (!m_Core.LoadPending())
              m_ShowdownSelect.Tick(p_Dt);
      })),
      m_HandoutPins(m_Steps.OnOutputPin([this] { return m_Ownership.HandoutPinsOn(); },
                                        [this](const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) {
                                            m_Ownership.OnHandoutPin(p_Entity, p_PinId, p_Data);
                                            return false;
                                        })),
      m_HolstersRestore(m_Steps.Restore([this](const char* p_When) { RestoreHolsters(p_When); })) {}

// The fishing script steers at the fishing selector's Pick input. log_prestige_cards: the meeting watch logs the
// meeting chain's input pins; arrange_meeting_fix sees the used phone's Started .SetTrue. The free items keep their
// given items out of the mission's saved inventory list.
bool QolFeatures::WantsInputPin() const {
    return m_Fishing.Wanted() || fr::topics::PrestigeCards.On() || m_Config.arrangeMeetingFix ||
           m_FreeItems.WantsInputPin();
}

// key_legality: keys become legal to pick up as the game activates them.
bool QolFeatures::WantsActivateEntity() const {
    return m_KeyLegal.WantsActivateEntity();
}

void QolFeatures::Wire() {
    // pickup_notice: the judged item goes to the display (the game thread decides whether it shows).
    m_Ownership.SetPickupSink([this](fr::Guid p_Id, fr::PickupNoticeLines p_Lines, std::string p_What) {
        m_PickupNotice.Post(p_Id, std::move(p_Lines), std::move(p_What));
    });
    // npc_item_labels: the NPCs seen carrying a key, for the "47 picked up key" line.
    m_Ownership.SetNpcKeySightings([this](const fr::Guid& p_Id) { return m_NpcLabels.KeySeenBy(p_Id); });
    // The Arrange Meeting fix acts while the live prestige objective is 135.
    m_Meeting.SetObjectiveSource([this] { return m_Ownership.LiveOptinObjective(); });
}

// The quality-of-life settings: each one into m_Config and its feature configured.
void QolFeatures::LoadConfig() {
    m_Config.pickupNotice = m_Core.LoadBool("pickup_notice", true);
    m_Ownership.ConfigurePickupNotice(m_Config.pickupNotice);
    m_PickupNotice.Configure(m_Config.pickupNotice);
    m_Config.npcItemLabels = m_Core.LoadBool("npc_item_labels", true);
    m_Config.npcItemLabelsKeys = m_Core.LoadBool("npc_item_labels_keys", true);
    const double s_LabelRange = m_Core.LoadDouble("npc_item_labels_range", fr::kNpcLabelRangeDefault);
    m_Config.npcItemLabelsRange = fr::ClampNpcLabelRange(s_LabelRange);

    if (m_Config.npcItemLabelsRange != s_LabelRange)
        Log("settings: npc_item_labels_range = {} is off its 5 m step; using {}", s_LabelRange,
            m_Config.npcItemLabelsRange);

    // Testing tools: "Label every item NPCs carry" labels owned and carried items and every key too, and shows the
    // labels even with npc_item_labels off.
    m_Config.probeNpcItemLabelsAll = m_Core.LoadBool("probe_npc_item_labels_all", false);
    const bool s_LabelsOn = m_Config.npcItemLabels || m_Config.probeNpcItemLabelsAll;
    m_Ownership.ConfigureNpcLabels(s_LabelsOn);
    m_NpcLabels.Configure(s_LabelsOn, m_Config.npcItemLabelsKeys, m_Config.npcItemLabelsRange,
                          m_Config.probeNpcItemLabelsAll);
    m_Config.suspectLookMarks = m_Core.LoadBool("suspect_look_marks", true);
    m_SuspectMarks.Configure(m_Config.suspectLookMarks);

    // concealable_mace, holster_long_melee: ApplyHolsters reads them at each weapon pro.repo write.
    m_Config.concealableMace = m_Core.LoadBool("concealable_mace", true);
    m_Config.holsterLongMelee = m_Core.LoadBool("holster_long_melee", true);
    Log("config: holster_long_melee {}", m_Config.holsterLongMelee);

    m_Config.legalSniperRifles = m_Core.LoadBool("legal_sniper_rifles", true);
    m_LegalSniper.Configure(m_Config.legalSniperRifles);
    Log("config: legal_sniper_rifles {}", m_Config.legalSniperRifles);

    m_Config.longMeleeBriefcase = m_Core.LoadBool("long_melee_briefcase", true);
    m_MeleeBriefcase.Configure(m_Config.longMeleeBriefcase);
    Log("config: long_melee_briefcase {}", m_Config.longMeleeBriefcase);

    m_Config.waiveDeathPenalty = m_Core.LoadBool("waive_death_penalty", true);
    m_DeathPenalty.Configure(m_Config.waiveDeathPenalty);
    Log("config: waive_death_penalty {}", m_Config.waiveDeathPenalty);

    m_Config.arrangeMeetingFix = m_Core.LoadBool("arrange_meeting_fix", true);
    m_Meeting.Configure(m_Config.arrangeMeetingFix);
    m_Config.supplierSmallZone = m_Core.LoadBool("supplier_small_zone", true);
    m_SupplierSites.Configure(m_Config.supplierSmallZone);

    // safehouse_coin (the bird's nest coin always spawns).
    m_Config.safehouseCoin = m_Core.LoadBool("safehouse_coin", true);
    m_Coin.Configure(m_Config.safehouseCoin);
    Log("config: safehouse_coin {}", m_Config.safehouseCoin);

    // supply_crate_coin (the Outstanding Service coin is a stash item in the safehouse's supply crate).
    m_Config.supplyCrateCoin = m_Core.LoadBool("supply_crate_coin", true);
    m_CrateCoin.Configure(m_Config.supplyCrateCoin);
    Log("config: supply_crate_coin {}", m_Config.supplyCrateCoin);

    // mission_details_stay (the safehouse screen's mission details stay after a prestige objective is picked).
    m_Config.missionDetailsStay = m_Core.LoadBool("mission_details_stay", true);
    m_MissionDetails.Configure(m_Config.missionDetailsStay);
    Log("config: mission_details_stay {}", m_Config.missionDetailsStay);

    // fishing_script (each safehouse visit's first three catches: fish, fishing line, pirate saber).
    m_Config.fishingScript = m_Core.LoadBool("fishing_script", true);
    m_Fishing.Configure(m_Config.fishingScript);
    Log("config: fishing_script {}", m_Config.fishingScript);

    // showdown_auto_select (the showdown is selected in the safehouse once it's the only mission left).
    m_Config.showdownAutoSelect = m_Core.LoadBool("showdown_auto_select", true);
    m_ShowdownSelect.Configure(m_Config.showdownAutoSelect);
    Log("config: showdown_auto_select {}", m_Config.showdownAutoSelect);

    LoadPutGearAwayConfig();
    LoadKeyLegalityConfig();

    // gear_slots (a flat number of gear slots; kGearSlotsGameOwn: none held). The Randomizer has random_gear_slots
    // instead (RandomizerMod::LoadGearSlotsConfig).
    if (fr::FindSetting("gear_slots")) {
        m_Config.gearSlots = fr::ClampGearSlots(m_Core.LoadInt("gear_slots", fr::kGearSlotsGameOwn));
        m_GearSlots.Configure(m_Config.gearSlots != fr::kGearSlotsGameOwn);
        m_GearSlots.SetWanted(m_Config.gearSlots, "gear_slots");
        Log("config: gear_slots {}", m_Config.gearSlots);
    }

    // sick_spot_kills, sick_spot_kill_boost (emetic-poisoned NPCs prefer vomit spots where 47 can kill them).
    m_Config.sickSpotKills = m_Core.LoadBool("sick_spot_kills", true);
    m_Config.sickSpotKillBoost = fr::ClampSickBoost(m_Core.LoadInt("sick_spot_kill_boost", fr::kSickBoostDefault));
    m_SickSpots.Configure(m_Config.sickSpotKills, m_Config.sickSpotKillBoost);
    Log("config: sick_spot_kills {}, sick_spot_kill_boost {}", m_Config.sickSpotKills, m_Config.sickSpotKillBoost);

    // walk_past_npcs (47 can walk through an NPC for about 2 seconds after bumping into them).
    m_Config.walkPastNpcs = m_Core.LoadBool("walk_past_npcs", true);
    m_NpcPass.Configure(m_Config.walkPastNpcs);
    Log("config: walk_past_npcs {}", m_Config.walkPastNpcs);

    // new_york_toilet_fix (New York's waiting room toilet is open to poisoned NPCs while the job applicant is out).
    m_Config.newYorkToiletFix = m_Core.LoadBool("new_york_toilet_fix", true);
    Log("config: new_york_toilet_fix {}", m_Config.newYorkToiletFix);

    // The free items (grant_*).
    m_Config.grantMakeshiftExplosive = m_Core.LoadBool("grant_makeshift_explosive", true);
    m_Config.grantLethalPoison = m_Core.LoadBool("grant_lethal_poison", true);
    m_Config.grantCoin = m_Core.LoadBool("grant_coin", true);
    m_Config.grantFish = m_Core.LoadBool("grant_fish", true);
    m_FreeItems.ConfigureItems(
        {m_Config.grantMakeshiftExplosive, m_Config.grantLethalPoison, m_Config.grantCoin, m_Config.grantFish});
    Log("config: grant_makeshift_explosive {}, grant_lethal_poison {}, grant_coin {}, grant_fish {}",
        m_Config.grantMakeshiftExplosive, m_Config.grantLethalPoison, m_Config.grantCoin, m_Config.grantFish);

    LoadLockpickGrantConfig();
}

// lockpick_grant and lockpick_nails, the same in the Randomizer and Essentials: nails are given here.
void QolFeatures::LoadLockpickGrantConfig() {
    if (!m_Core.HasSetting(kSettings, "lockpick_grant"))
        m_Core.SetSetting(kSettings, "lockpick_grant", std::string("nails"));

    const ZString s_Text = m_Core.GetSetting(kSettings, "lockpick_grant", "");
    const fr::SettingInfo* const s_Info = fr::FindSetting("lockpick_grant");
    const fr::ResolvedChoice s_Choice =
        s_Info ? fr::ResolveChoice(*s_Info, s_Text.ToStringView()) : fr::ResolvedChoice {"nails", true};

    if (s_Choice.fellBack) {
        const std::vector<std::string_view> s_Choices =
            s_Info ? fr::SettingChoices(*s_Info) : std::vector<std::string_view> {};
        std::string s_Valid;
        for (size_t i = 0; i < s_Choices.size(); ++i)
            s_Valid += fmt::format("{}{}", i == 0 ? "" : i + 1 == s_Choices.size() ? " or " : ", ", s_Choices[i]);
        // An older Randomizer's slow lockpick was removed: its players get the nails.
        const bool s_Slow = s_Info && fr::SameSettingValue(*s_Info, s_Text.ToStringView(), "slow_lockpick");
        Log("settings: lockpick_grant = \"{}\" is not {}; using {}{}", s_Text.ToStringView(), s_Valid, s_Choice.value,
            s_Slow ? " (the slow lockpick was removed; the ini now says nails)" : "");

        // Written back, as a missing key is above, so the next load logs nothing and the menu shows the default. An
        // ini write marks no overlay change, so no reload follows.
        if (s_Slow)
            m_Core.SetSetting(kSettings, "lockpick_grant", s_Choice.value);
    }

    m_Config.lockpickGrant = s_Choice.value;
    m_Config.lockpickNails = fr::ClampLockpickNails(m_Core.LoadInt("lockpick_nails", fr::kDefaultLockpickNails));
    m_FreeItems.SetLockpickGive(m_Config.lockpickGrant == "nails" ? std::optional(fr::NailsGive(m_Config.lockpickNails))
                                                                  : std::nullopt);
    Log("config: lockpick_grant {}, lockpick_nails {}", m_Config.lockpickGrant, m_Config.lockpickNails);
}

// put_gear_away: what goes back on the wall or in the tool case at a mission's exit.
void QolFeatures::LoadPutGearAwayConfig() {
    if (!m_Core.HasSetting(kSettings, "put_gear_away"))
        m_Core.SetSetting(kSettings, "put_gear_away", fr::QolConfig {}.putGearAway);

    const ZString s_Text = m_Core.GetSetting(kSettings, "put_gear_away", "");
    const fr::SettingInfo* const s_Info = fr::FindSetting("put_gear_away");
    const fr::ResolvedChoice s_Choice = s_Info ? fr::ResolveChoice(*s_Info, s_Text.ToStringView())
                                               : fr::ResolvedChoice {fr::QolConfig {}.putGearAway, true};

    if (s_Choice.fellBack)
        Log("settings: put_gear_away = \"{}\" is not all, owned or off; using {}", s_Text.ToStringView(),
            s_Choice.value);

    m_Config.putGearAway = s_Choice.value;
    m_GearReturn.Configure(fr::ParsePutAway(m_Config.putGearAway).value_or(fr::PutAway::Owned));
    Log("config: put_gear_away {}", m_Config.putGearAway);
}

// key_legality: what is legal with keys and keycards in any disguise.
void QolFeatures::LoadKeyLegalityConfig() {
    if (!m_Core.HasSetting(kSettings, "key_legality"))
        m_Core.SetSetting(kSettings, "key_legality", fr::QolConfig {}.keyLegality);

    const ZString s_Text = m_Core.GetSetting(kSettings, "key_legality", "");
    const fr::SettingInfo* const s_Info = fr::FindSetting("key_legality");
    const fr::ResolvedChoice s_Choice = s_Info ? fr::ResolveChoice(*s_Info, s_Text.ToStringView())
                                               : fr::ResolvedChoice {fr::QolConfig {}.keyLegality, true};

    if (s_Choice.fellBack)
        Log("settings: key_legality = \"{}\" is not off, use or pickup_and_use; using {}", s_Text.ToStringView(),
            s_Choice.value);

    m_Config.keyLegality = s_Choice.value;
    m_KeyLegal.Configure(fr::ParseKeyLegality(m_Config.keyLegality).value_or(fr::KeyLegality::Use));
    Log("config: key_legality {}", m_Config.keyLegality);
}

// The holsterable mace (concealable_mace, independent of weapon_rarity) and
// long melee weapons (holster_long_melee) are written first, so the random
// loadout plan that follows reads the HolsterAbility and ItemSize they leave.
void QolFeatures::ApplyHolsters(const char* p_When) {
    if (m_Config.concealableMace)
        m_Mace.Apply(p_When);
    else
        m_Mace.Restore(p_When);

    if (m_Config.holsterLongMelee)
        m_MeleeHolster.Apply(p_When);
    else
        m_MeleeHolster.Restore(p_When);

    m_BackAttach.SetItems(m_MeleeHolster.Items());
}

void QolFeatures::RestoreHolsters(const char* p_When) {
    m_Mace.Restore(p_When);
    m_MeleeHolster.Restore(p_When);
    m_BackAttach.SetItems({});
}
