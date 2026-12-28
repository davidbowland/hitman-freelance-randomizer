#include "FreelancerMod.h"
#include "EventText.h"

#include "Edition.h"
#include "EditionPeers.h"
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "OverlayCallout.h"
#include "OverlayStyle.h"
#include "PathText.h"
#include "Scene.h"
#include "SceneOf.h"
#include "SettingsTable.h"
#include "ToiletSwitchFix.h"
#include "WrappedText.h"

#include <Globals.h>
#include <Hooks.h>
#include <IconsMaterialDesign.h>
#include <ModSDKVersion.h>

#include <Glacier/ZGameLoopManager.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace {

constexpr const char* kVersion = FR_VERSION;
// The mod was enabled after the game started (its loading-stage hook never runs): the overlay's status and the log.
const char* StageNotReached() {
    return fr::BuiltEdition() == fr::Edition::Randomizer
               ? "The mod was enabled after the game started, so it can't change missions yet. Restart the game to "
                 "use it."
               : "The mod was enabled after the game started, so it can't work yet. Restart the game to use it.";
}

// One tab of the overlay's tab strip, colored like an ImGui tab; true on the
// frame it is tapped. Not BeginTabBar: a tab hit-tests against last frame's
// hover, so a touchscreen tap on another tab misses. A plain button fires on
// the press (selecting twice is harmless, so the Deck's doubled click needs no
// debounce).
bool OverlayTab(const char* p_Label, bool p_Selected) {
    const ImVec4* s_Colors = ImGui::GetStyle().Colors;
    ImGui::PushStyleColor(ImGuiCol_Button, s_Colors[p_Selected ? ImGuiCol_TabSelected : ImGuiCol_Tab]);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, s_Colors[ImGuiCol_TabHovered]);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, s_Colors[ImGuiCol_TabSelected]);
    ImGui::Button(p_Label);
    ImGui::PopStyleColor(3);

    return ImGui::IsItemActivated();
}

// This DLL's edition: its names (the log, the menu button, the window title).
const fr::EditionInfo& Built() {
    return fr::EditionOf(fr::BuiltEdition());
}

// The SDK names a mod's settings file after its mods.ini section, which
// mINI reads lowercased (ModLoader::LoadMod, ModSettings::Reload).
const std::string& SettingsFile() {
    static const std::string s_Path = fr::SettingsFilePath(fr::BuiltEdition());
    return s_Path;
}

// The icon before the mod's name: a die for the Randomizer, a wrench for Freelancer Essentials, a person being added
// for Backup Investigations, a walker for Loud Footsteps.
const char* EditionIcon(fr::Edition p_Edition) {
    switch (p_Edition) {
        case fr::Edition::Essentials: return ICON_MD_BUILD;
        case fr::Edition::Backup: return ICON_MD_GROUP_ADD;
        case fr::Edition::Footsteps: return ICON_MD_DIRECTIONS_WALK;
        case fr::Edition::Randomizer: break;
    }

    return ICON_MD_CASINO;
}

// "<icon> Freelancer Randomizer": the SDK menu button and the window title.
const char* WindowTitle() {
    static const std::string s_Title = fmt::format("{} {}", EditionIcon(fr::BuiltEdition()), Built().displayName);
    return s_Title.c_str();
}

// What the log's scene lines call a scene: whether it is a Freelancer mission or, in an edition that runs in other
// missions too, its mission kind.
std::string SceneKindText(std::string_view p_Type, std::string_view p_Scene) {
    if (fr::IsSmallEdition(fr::BuiltEdition()))
        return fmt::format("mission kind {}", fr::MissionKindText(fr::MissionKindOf(p_Type, p_Scene)));

    return fr::IsFreelancerMission(p_Type, p_Scene) ? "Freelancer mission" : "not a Freelancer mission";
}

} // namespace

FreelancerMod::~FreelancerMod() {
    // First, as the SDK did for the plugin's own detours before this: the edition's go before anything is restored.
    if (m_Edition)
        m_Edition->Unload();

    // The bug report's and the updater's threads use the members below.
    StopBugReport();
    StopUpdates();

    if (m_FrameUpdateRegistered) {
        const ZMemberDelegate<FreelancerMod, void(const SGameUpdateEvent&)> s_Delegate(this,
                                                                                       &FreelancerMod::OnFrameUpdate);
        Globals::GameLoopManager->UnregisterFrameUpdate(s_Delegate, 1, EUpdateMode::eUpdatePlayMode);
    }

    // Unloaded at runtime (from the SDK's mod list): put back every value
    // still patched (the holsters', then the weapon rarity shuffle's).
    if (m_Qol)
        RestoreHolsters("mod unload");

    if (m_Edition)
        m_Edition->RestoreRarities("mod unload");

    if (m_Qol) {
        m_LegalSniper.Restore("mod unload");
        m_MeleeBriefcase.Restore("mod unload");
    }

    // The edition's other values still patched.
    if (m_Edition)
        m_Edition->Restore("mod unload");

    // The supplier zone, the coin route and the fishing weights, which have no other restore at an unload. Off the
    // game thread, maybe: nothing refreshed through the engine. The gear slots are only forgotten.
    if (m_Qol) {
        m_SupplierSites.RestoreZones("mod unload", false);
        m_GearSlots.Disarm("mod unload");
        m_Coin.Disarm("mod unload");
        m_Fishing.RestoreNow("mod unload");
    }
}

void FreelancerMod::Init() {
    InitModLog(Built().modName);
    // Freelancer Essentials' features wait for its first check (CheckPeer at the first LoadScene or
    // OnEngineInitialized, whichever comes first); no other edition has a paused state.
    m_Active.store(fr::BuiltEdition() != fr::Edition::Essentials);

    m_SettingsMenu.SetExtension(m_Edition ? m_Edition->MenuExtension() : nullptr);
    m_SettingsMenu.SetWriter(
        [this](const fr::SettingInfo& p_Info, const std::string& p_Text) { WriteMenuSetting(p_Info, p_Text); });

    try {
        // Before any setting is read (reading one writes its default): whether this ini comes from an earlier
        // install, for the updater's "updated to" notice and the edition. Every released build wrote enabled at its
        // first start.
        m_ExistingInstall = HasSetting(kSettings, "enabled");
        m_Config.enabled = LoadBool("enabled", true);

        if (!m_Config.enabled) {
            // The updater runs while the mod is off, so a player who turned off a broken version still gets the fix.
            m_Config.checkForUpdates = LoadBool("check_for_updates", true);
            m_Config.autoUpdate = LoadBool("auto_update", false);
            m_Config.updateChannel = LoadUpdateChannel();

            if (m_Edition)
                m_Edition->Init(InitStep::ModOff);

            Log("{} {} loaded (SDK {}): disabled; no hooks added (to enable, set enabled = true under [settings] in {} "
                "and restart the game)",
                Built().modName, kVersion, ZHMMODSDK_VER, SettingsFile());
            if (m_Qol)
                m_Ownership.MarkFileCaseStale();

            // Contained: an updater failure must not skip the Settings tab below. Turning check_for_updates on in the
            // menu still starts a check after one.
            Contained("updates", "the start-up", [&] {
                InitUpdates(m_ExistingInstall, m_Config.checkForUpdates, m_Config.autoUpdate, m_Config.updateChannel);
                BeginUpdateChecks();
            });
            // The Settings tab still shows (and saves) every setting, for the next game start.
            PublishSettings();
            UpdateSnapshot([](OverlaySnapshot& p_Snapshot) { p_Snapshot.enabled = false; });
            return;
        }

        Log("{} {} loaded (SDK {})", Built().modName, kVersion, ZHMMODSDK_VER);

        if (m_Edition)
            m_Edition->Init(InitStep::BeforeConfig);

        LoadConfig();
        // Every edition's checks begin here, Freelancer Essentials' too, whether or not a Randomizer pauses it.
        // Contained: an updater failure must not skip the detours below. Turning check_for_updates on in the menu
        // still starts a check after one.
        Contained("updates", "the start-up", [&] {
            InitUpdates(m_ExistingInstall, m_Config.checkForUpdates, m_Config.autoUpdate, m_Config.updateChannel);
            BeginUpdateChecks();
        });

        PublishSettings();

        // The edition's start-up: before the detours (and, in the Randomizer, a fault file the last session left).
        if (m_Edition)
            m_Edition->Init(InitStep::Start);

        Hooks::ZEntitySceneContext_LoadScene->AddDetour(this, &FreelancerMod::ZEntitySceneContext_LoadScene);
        Hooks::ZEntitySceneContext_SetLoadingStage->AddDetour(this,
                                                              &FreelancerMod::ZEntitySceneContext_SetLoadingStage);
        Hooks::ZEntitySceneContext_ClearScene->AddDetour(this, &FreelancerMod::ZEntitySceneContext_ClearScene);
        Hooks::SignalOutputPin->AddDetour(this, &FreelancerMod::SignalOutputPin);

        if (m_Qol)
            m_Ownership.LoadState();

        if (m_Edition)
            m_Edition->Init(InitStep::Wired);

        if (m_Qol) {
            // pickup_notice: the judged item goes to the display (the game thread decides whether it shows).
            m_Ownership.SetPickupSink([this](fr::Guid p_Id, fr::PickupNoticeLines p_Lines, std::string p_What) {
                m_PickupNotice.Post(p_Id, std::move(p_Lines), std::move(p_What));
            });
            // npc_item_labels: the NPCs seen carrying a key, for the "47 picked up key" line.
            m_Ownership.SetNpcKeySightings([this](const fr::Guid& p_Id) { return m_NpcLabels.KeySeenBy(p_Id); });
            // The Arrange Meeting fix acts while the live prestige objective is 135.
            m_Meeting.SetObjectiveSource([this] { return m_Ownership.LiveOptinObjective(); });
        }

        Hooks::ZAchievementManagerSimple_OnEventSent->AddDetour(this,
                                                                &FreelancerMod::ZAchievementManagerSimple_OnEventSent);

        EnsureDetours();

        if (HasStatusTab()) {
            Log("detours added: ZEvergreenCampaignManager_OnGenerate, ZEntitySceneContext_LoadScene, "
                "ZEntitySceneContext_SetLoadingStage, ZEntitySceneContext_ClearScene, SignalOutputPin, "
                "ZTemplateEntityBlueprintFactory_ZTemplateEntityBlueprintFactory (map variants: Diana's briefing), "
                "ZActorInventoryHandler_StartItemStreamIn, ZCharacterSubcontrollerInventory_CreateItem (the random "
                "loadout), "
                "ZAchievementManagerSimple_OnEventSent");
        }
        else {
            Log("detours added: ZEntitySceneContext_LoadScene, ZEntitySceneContext_SetLoadingStage, "
                "ZEntitySceneContext_ClearScene, SignalOutputPin, ZAchievementManagerSimple_OnEventSent");
        }

        Log("note: this mod must be enabled in mods.ini before the game starts; enabled later from the in-game "
            "mod list, its loading-stage hook never runs");
        UpdateSnapshot([](OverlaySnapshot& p_Snapshot) { p_Snapshot.status = "Waiting for a level to load."; });
    }
    catch (const std::exception& e) {
        LogError("Init failed: {}", e.what());
    }
    catch (...) {
        LogError("Init failed: unknown exception");
    }
}

void FreelancerMod::OnEngineInitialized() {
    // Before the mod-off return: a disabled Essentials decides its window here (paused or not), and the
    // Randomizer looks for Essentials (its settings copy, the uninstall check and its notices). At a normal start the
    // first LoadScene can come first; its check already set the state, so this one is planned as a later check.
    if (fr::BuiltEdition() == fr::Edition::Essentials && m_SawLoadScene)
        Log("essentials: OnEngineInitialized: a scene load came first and already checked for Freelancer Randomizer; "
            "checking again as a later scene load does");

    CheckPeer(fr::EngineInitializedCheck(m_SawLoadScene));

    if (m_Edition)
        m_Edition->OnEngineInitialized();

    if (!m_Config.enabled)
        return;

    const ZMemberDelegate<FreelancerMod, void(const SGameUpdateEvent&)> s_Delegate(this, &FreelancerMod::OnFrameUpdate);
    Globals::GameLoopManager->RegisterFrameUpdate(s_Delegate, 1, EUpdateMode::eUpdatePlayMode);
    m_FrameUpdateRegistered = true;
}

// The SDK keeps plugin settings in SettingsFile() (Retail/mods/freelancerrandomizer.ini in the Randomizer).
// Absent keys are written back with their defaults so the player can find them.
void FreelancerMod::LoadConfig() {
    m_Config.checkForUpdates = LoadBool("check_for_updates", true);
    m_Config.autoUpdate = LoadBool("auto_update", false);
    m_Config.updateChannel = LoadUpdateChannel();
    // Before the edition's reads: some of its config lines print these values.
    if (m_Qol)
        LoadQolConfig();

    if (m_Edition)
        m_Edition->LoadConfig();
    else
        LoadLogSwitches();
}

fr::PlaceChoices FreelancerMod::LoadPlaces() {
    const fr::PlaceChoices s_Defaults;
    m_Config.whereCampaign = LoadBool("where_campaign", s_Defaults.campaign);
    m_Config.whereEscalations = LoadBool("where_escalations", s_Defaults.escalations);
    m_Config.whereFreelancer = LoadBool("where_freelancer", s_Defaults.freelancer);
    Log("config: where_campaign {}, where_escalations {}, where_freelancer {}", m_Config.whereCampaign,
        m_Config.whereEscalations, m_Config.whereFreelancer);
    return {m_Config.whereCampaign, m_Config.whereEscalations, m_Config.whereFreelancer};
}

fr::PlaceChoices FreelancerMod::MenuPlaces() {
    const std::map<std::string, std::string> s_Values = m_SettingsMenu.Values();
    const auto s_Read = [&](std::string_view p_Key, bool p_Default) {
        const fr::SettingInfo* const s_Info = fr::FindSetting(p_Key);
        const auto s_Value = s_Values.find(std::string(p_Key));
        return s_Info && s_Value != s_Values.end() ? fr::SettingBoolOr(*s_Info, s_Value->second) : p_Default;
    };
    const fr::PlaceChoices s_Defaults;
    return {s_Read("where_campaign", s_Defaults.campaign), s_Read("where_escalations", s_Defaults.escalations),
            s_Read("where_freelancer", s_Defaults.freelancer)};
}

bool FreelancerMod::LoadLogSafeSpots() {
    m_Config.logSafeSpots = LoadBool("log_safe_spots", true);
    return m_Config.logSafeSpots;
}

void FreelancerMod::LoadLogSwitches() {
    // Only this edition's switches (its settings table's rows) are read, and a missing one written: Freelancer
    // Essentials' ini holds no Randomizer-only log_* key, and those topics keep their defaults there (nothing
    // Essentials runs writes to them).
    const auto s_Load = [this](std::string_view p_Key, bool& p_Switch) {
        if (fr::FindSetting(p_Key))
            p_Switch = LoadBool(p_Key, true);
    };

    s_Load("log_missions", m_Config.logMissions);
    s_Load("log_loadout", m_Config.logLoadout);
    s_Load("log_supplier_crates", m_Config.logSupplierCrates);
    s_Load("log_common_objectives", m_Config.logCommonObjectives);
    s_Load("log_prestige_cards", m_Config.logPrestigeCards);
    s_Load("log_map_variants", m_Config.logMapVariants);
    s_Load("log_targets", m_Config.logTargets);
    s_Load("log_door_locks", m_Config.logDoorLocks);
    s_Load("log_weapons", m_Config.logWeapons);
    s_Load("log_money", m_Config.logMoney);
    s_Load("log_ai_difficulty", m_Config.logAiDifficulty);
    s_Load("log_safehouse", m_Config.logSafehouse);
    fr::ApplyLogTopics(m_Config);
}

// The quality-of-life settings, and Freelancer Essentials' own: each one into m_Config and its feature configured.
void FreelancerMod::LoadQolConfig() {
    m_Config.pickupNotice = LoadBool("pickup_notice", true);
    m_Ownership.ConfigurePickupNotice(m_Config.pickupNotice);
    m_PickupNotice.Configure(m_Config.pickupNotice);
    m_Config.npcItemLabels = LoadBool("npc_item_labels", true);
    m_Config.npcItemLabelsKeys = LoadBool("npc_item_labels_keys", true);
    const double s_LabelRange = LoadDouble("npc_item_labels_range", fr::kNpcLabelRangeDefault);
    m_Config.npcItemLabelsRange = fr::ClampNpcLabelRange(s_LabelRange);

    if (m_Config.npcItemLabelsRange != s_LabelRange)
        Log("settings: npc_item_labels_range = {} is off its 5 m step; using {}", s_LabelRange,
            m_Config.npcItemLabelsRange);

    // Testing tools: "Label every item NPCs carry" labels owned and carried items and every key too, and shows the
    // labels even with npc_item_labels off.
    m_Config.probeNpcItemLabelsAll = LoadBool("probe_npc_item_labels_all", false);
    const bool s_LabelsOn = m_Config.npcItemLabels || m_Config.probeNpcItemLabelsAll;
    m_Ownership.ConfigureNpcLabels(s_LabelsOn);
    m_NpcLabels.Configure(s_LabelsOn, m_Config.npcItemLabelsKeys, m_Config.npcItemLabelsRange,
                          m_Config.probeNpcItemLabelsAll);
    m_Config.suspectLookMarks = LoadBool("suspect_look_marks", true);
    m_SuspectMarks.Configure(m_Config.suspectLookMarks);

    // concealable_mace, holster_long_melee: ApplyHolsters reads them at each weapon pro.repo write.
    m_Config.concealableMace = LoadBool("concealable_mace", true);
    m_Config.holsterLongMelee = LoadBool("holster_long_melee", true);
    Log("config: holster_long_melee {}", m_Config.holsterLongMelee);

    m_Config.legalSniperRifles = LoadBool("legal_sniper_rifles", true);
    m_LegalSniper.Configure(m_Config.legalSniperRifles);
    Log("config: legal_sniper_rifles {}", m_Config.legalSniperRifles);

    m_Config.longMeleeBriefcase = LoadBool("long_melee_briefcase", true);
    m_MeleeBriefcase.Configure(m_Config.longMeleeBriefcase);
    Log("config: long_melee_briefcase {}", m_Config.longMeleeBriefcase);

    m_Config.waiveDeathPenalty = LoadBool("waive_death_penalty", true);
    m_DeathPenalty.Configure(m_Config.waiveDeathPenalty);
    Log("config: waive_death_penalty {}", m_Config.waiveDeathPenalty);

    m_Config.arrangeMeetingFix = LoadBool("arrange_meeting_fix", true);
    m_Meeting.Configure(m_Config.arrangeMeetingFix);
    m_Config.supplierSmallZone = LoadBool("supplier_small_zone", true);
    m_SupplierSites.Configure(m_Config.supplierSmallZone);

    // safehouse_coin (the bird's nest coin always spawns).
    m_Config.safehouseCoin = LoadBool("safehouse_coin", true);
    m_Coin.Configure(m_Config.safehouseCoin);
    Log("config: safehouse_coin {}", m_Config.safehouseCoin);

    // supply_crate_coin (the Outstanding Service coin is a stash item in the safehouse's supply crate).
    m_Config.supplyCrateCoin = LoadBool("supply_crate_coin", true);
    m_CrateCoin.Configure(m_Config.supplyCrateCoin);
    Log("config: supply_crate_coin {}", m_Config.supplyCrateCoin);

    // fishing_script (each safehouse visit's first three catches: fish, fishing line, pirate saber).
    m_Config.fishingScript = LoadBool("fishing_script", true);
    m_Fishing.Configure(m_Config.fishingScript);
    Log("config: fishing_script {}", m_Config.fishingScript);

    LoadPutGearAwayConfig();

    // gear_slots (a flat number of gear slots; kGearSlotsGameOwn: none held). The Randomizer has random_gear_slots
    // instead (RandomizerParts::LoadGearSlotsConfig).
    if (fr::EditionHas(fr::BuiltEdition(), fr::FeatureGroup::GearSlots)) {
        m_Config.gearSlots = fr::ClampGearSlots(LoadInt("gear_slots", fr::kGearSlotsGameOwn));
        m_GearSlots.Configure(m_Config.gearSlots != fr::kGearSlotsGameOwn);
        m_GearSlots.SetWanted(m_Config.gearSlots, "gear_slots");
        Log("config: gear_slots {}", m_Config.gearSlots);
    }

    // sick_spot_kills, sick_spot_kill_boost (emetic-poisoned NPCs prefer vomit spots where 47 can kill them).
    m_Config.sickSpotKills = LoadBool("sick_spot_kills", true);
    m_Config.sickSpotKillBoost = fr::ClampSickBoost(LoadInt("sick_spot_kill_boost", fr::kSickBoostDefault));
    m_SickSpots.Configure(m_Config.sickSpotKills, m_Config.sickSpotKillBoost);
    Log("config: sick_spot_kills {}, sick_spot_kill_boost {}", m_Config.sickSpotKills, m_Config.sickSpotKillBoost);

    // new_york_toilet_fix (New York's waiting room toilet is open to poisoned NPCs while the job applicant is out).
    m_Config.newYorkToiletFix = LoadBool("new_york_toilet_fix", true);
    Log("config: new_york_toilet_fix {}", m_Config.newYorkToiletFix);

    // The free items (grant_*).
    m_Config.grantMakeshiftExplosive = LoadBool("grant_makeshift_explosive", true);
    m_Config.grantLethalPoison = LoadBool("grant_lethal_poison", true);
    m_Config.grantCoin = LoadBool("grant_coin", true);
    m_Config.grantFish = LoadBool("grant_fish", true);
    m_FreeItems.ConfigureItems(
        {m_Config.grantMakeshiftExplosive, m_Config.grantLethalPoison, m_Config.grantCoin, m_Config.grantFish});
    Log("config: grant_makeshift_explosive {}, grant_lethal_poison {}, grant_coin {}, grant_fish {}",
        m_Config.grantMakeshiftExplosive, m_Config.grantLethalPoison, m_Config.grantCoin, m_Config.grantFish);

    LoadLockpickGrantConfig();

    // The Randomizer prints these inside its own config lines; Freelancer Essentials has none, so one line here.
    if (fr::BuiltEdition() == fr::Edition::Essentials) {
        Log("config: concealable_mace {}, supplier_small_zone {}, pickup_notice {}, npc_item_labels {} (keys {}, "
            "range {} m, every item {}), suspect_look_marks {}, arrange_meeting_fix {}",
            m_Config.concealableMace, m_Config.supplierSmallZone, m_Config.pickupNotice, m_Config.npcItemLabels,
            m_Config.npcItemLabelsKeys, m_Config.npcItemLabelsRange, m_Config.probeNpcItemLabelsAll,
            m_Config.suspectLookMarks, m_Config.arrangeMeetingFix);
    }
}

// lockpick_grant and lockpick_nails, the same in the Randomizer and Essentials: nails are given here.
void FreelancerMod::LoadLockpickGrantConfig() {
    if (!HasSetting(kSettings, "lockpick_grant"))
        SetSetting(kSettings, "lockpick_grant", std::string("nails"));

    const ZString s_Text = GetSetting(kSettings, "lockpick_grant", "");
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
            SetSetting(kSettings, "lockpick_grant", s_Choice.value);
    }

    m_Config.lockpickGrant = s_Choice.value;
    m_Config.lockpickNails = fr::ClampLockpickNails(LoadInt("lockpick_nails", fr::kDefaultLockpickNails));
    m_FreeItems.SetLockpickGive(m_Config.lockpickGrant == "nails" ? std::optional(fr::NailsGive(m_Config.lockpickNails))
                                                                  : std::nullopt);
    Log("config: lockpick_grant {}, lockpick_nails {}", m_Config.lockpickGrant, m_Config.lockpickNails);
}

// put_gear_away: what goes back on the wall or in the tool case at a mission's exit.
void FreelancerMod::LoadPutGearAwayConfig() {
    if (!HasSetting(kSettings, "put_gear_away"))
        SetSetting(kSettings, "put_gear_away", fr::Config {}.putGearAway);

    const ZString s_Text = GetSetting(kSettings, "put_gear_away", "");
    const fr::SettingInfo* const s_Info = fr::FindSetting("put_gear_away");
    const fr::ResolvedChoice s_Choice = s_Info ? fr::ResolveChoice(*s_Info, s_Text.ToStringView())
                                               : fr::ResolvedChoice {fr::Config {}.putGearAway, true};

    if (s_Choice.fellBack)
        Log("settings: put_gear_away = \"{}\" is not all, owned or off; using {}", s_Text.ToStringView(),
            s_Choice.value);

    m_Config.putGearAway = s_Choice.value;
    m_GearReturn.Configure(fr::ParsePutAway(m_Config.putGearAway).value_or(fr::PutAway::Owned));
    Log("config: put_gear_away {}", m_Config.putGearAway);
}

void FreelancerMod::ReloadConfigIfChanged(const char* p_When) {
    if (!m_SettingsMenu.TakeChanged())
        return;

    try {
        // Held across the reload: a menu write waits, so it is either read
        // now or marks the next load.
        std::lock_guard s_Lock(m_SettingsMutex);
        Log("settings: changed in the overlay; reading {} again ({})", SettingsFile(), p_When);
        LoadConfig();
        EnsureDetours();
        PublishSettings();
    }
    catch (const std::exception& e) {
        LogError("settings: reload failed ({}): {}", p_When, e.what());
    }
    catch (...) {
        LogError("settings: reload failed ({}): unknown exception", p_When);
    }
}

void FreelancerMod::EnsureDetours() {
    // The fishing script steers at the fishing selector's Pick input. log_prestige_cards: the meeting watch logs the
    // meeting chain's input pins; arrange_meeting_fix sees the used phone's Started .SetTrue. The edition's features
    // add theirs (EditionHooks::WantsInputPin).
    // The free items keep their given items out of the mission's saved inventory list.
    const bool s_QolInputPin = m_Qol && (m_Fishing.Wanted() || m_Config.logPrestigeCards ||
                                         m_Config.arrangeMeetingFix || m_FreeItems.WantsInputPin());
    const bool s_InputPin = s_QolInputPin || (m_Edition && m_Edition->WantsInputPin());

    if (s_InputPin) {
        if (HasStatusTab())
            EnsureInputPin("loot_amounts / fishing_script / prestige_shuffle / log_prestige_cards / "
                           "arrange_meeting_fix / grant_* / variants");
        else
            EnsureInputPin("fishing_script / log_prestige_cards / arrange_meeting_fix / grant_*");
    }

    if (m_Edition)
        m_Edition->EnsureDetours();
}

void FreelancerMod::EnsureInputPin(std::string_view p_For) {
    if (m_HookedInputPin)
        return;

    Hooks::SignalInputPin->AddDetour(this, &FreelancerMod::SignalInputPin);
    m_HookedInputPin = true;
    Log("detour added for {}: SignalInputPin", p_For);
}

std::map<std::string, std::string> FreelancerMod::SettingsValues() {
    std::lock_guard s_Lock(m_SettingsMutex);
    std::map<std::string, std::string> s_Values;

    for (const fr::SettingInfo* s_Info : fr::SettingsTable()) {
        s_Values[std::string(s_Info->key)] = HasSetting(kSettings, s_Info->key)
                                                 ? std::string(GetSetting(kSettings, s_Info->key, "").ToStringView())
                                                 : std::string(s_Info->def);
    }

    return s_Values;
}

void FreelancerMod::PublishSettings() {
    std::lock_guard s_Lock(m_SettingsMutex);
    m_SettingsMenu.Loaded(SettingsValues());
}

fr::UpdateChannel FreelancerMod::LoadUpdateChannel() {
    if (!HasSetting(kSettings, "update_channel"))
        SetSetting(kSettings, "update_channel", std::string(fr::UpdateChannelName(fr::UpdateChannel::Stable)));

    const ZString s_Channel = GetSetting(kSettings, "update_channel", "");
    const std::optional<fr::UpdateChannel> s_Parsed = fr::ParseUpdateChannel(s_Channel.ToStringView());

    if (!s_Parsed)
        Log("settings: update_channel = \"{}\" is not stable or beta; using {}", s_Channel.ToStringView(),
            fr::UpdateChannelName(fr::UpdateChannel::Stable));

    return s_Parsed.value_or(fr::UpdateChannel::Stable);
}

void FreelancerMod::WriteMenuSetting(const fr::SettingInfo& p_Info, const std::string& p_Text) {
    try {
        std::lock_guard s_Lock(m_SettingsMutex);
        SetSetting(kSettings, p_Info.key, p_Text);
        Log("settings: {} = \"{}\" (set in the overlay; used {})", p_Info.key, p_Text,
            fr::SettingAppliesText(fr::SettingAppliesWhile(p_Info.applies, m_Config.enabled)));

        ApplyUpdateKey(p_Info, p_Text, true);

        if (m_Edition)
            m_Edition->OnMenuSetting(p_Info);
    }
    catch (const std::exception& e) {
        LogError("settings: writing {} failed: {}", p_Info.key, e.what());
    }
    catch (...) {
        LogError("settings: writing {} failed: unknown exception", p_Info.key);
    }
}

void FreelancerMod::ApplyUpdateKey(const fr::SettingInfo& p_Info, std::string_view p_Text, bool p_Picked) {
    if (p_Info.key == "check_for_updates" || p_Info.key == "auto_update")
        ApplyUpdateSetting(p_Info.key, fr::SettingBoolOr(p_Info, p_Text));
    else if (p_Info.key == "update_channel")
        ApplyUpdateChannel(fr::ParseUpdateChannel(p_Text).value_or(fr::UpdateChannel::Stable), p_Picked);
}

void FreelancerMod::WriteSettingOutsideTab(std::string_view p_Key, std::string_view p_Text) {
    // Lock order as in a reload: m_SettingsMutex, then the menu's own.
    std::lock_guard s_Lock(m_SettingsMutex);
    SetSetting(kSettings, std::string(p_Key), std::string(p_Text));

    const fr::SettingInfo* s_Info = fr::FindSetting(p_Key);

    if (!s_Info)
        return;

    m_SettingsMenu.Written(*s_Info, std::string(p_Text));

    // Only the updater's keys are acted on here; the rest wait for the next scene load's re-read or, for
    // NextSyndicate, the next syndicate.
    if (s_Info->applies != fr::SettingApplies::Now)
        return;

    std::lock_guard s_UpdateLock(m_WrittenUpdateMutex);
    m_WrittenUpdateKeys.emplace_back(std::string(p_Key), std::string(p_Text));
}

void FreelancerMod::ApplyQueuedUpdateKeys() {
    std::vector<std::pair<std::string, std::string>> s_Keys;
    {
        std::lock_guard s_Lock(m_WrittenUpdateMutex);
        s_Keys.swap(m_WrittenUpdateKeys);
    }

    for (const auto& [s_Key, s_Text] : s_Keys) {
        // Contained: one key's failure must not skip the others or the frame's drawing.
        Contained("updates", "a copied update setting", [&] {
            if (const fr::SettingInfo* s_Info = fr::FindSetting(s_Key)) {
                Log("updates: {} = \"{}\" was written outside the Settings tab; acting on it", s_Key, s_Text);
                ApplyUpdateKey(*s_Info, s_Text, false);
            }
        });
    }
}

void FreelancerMod::CheckTableDefault(std::string_view p_Key, std::string_view p_Default) {
    const fr::SettingInfo* s_Info = fr::FindSetting(p_Key);

    if (s_Info && !fr::SameSettingValue(*s_Info, p_Default, s_Info->def))
        Log("settings: {}: the loader's default {} is not the settings table's {} (fix src/core/SettingsTable.cpp)",
            p_Key, p_Default, s_Info->def);
}

void FreelancerMod::SetSetting(const ZString& p_Section, const ZString& p_Name, const ZString& p_Value) {
    std::lock_guard s_Lock(m_SettingsMutex);
    IPluginInterface::SetSetting(p_Section, p_Name, p_Value);
}

void FreelancerMod::SetSettingInt(const ZString& p_Section, const ZString& p_Name, int64 p_Value) {
    std::lock_guard s_Lock(m_SettingsMutex);
    IPluginInterface::SetSettingInt(p_Section, p_Name, p_Value);
}

void FreelancerMod::SetSettingDouble(const ZString& p_Section, const ZString& p_Name, double p_Value) {
    std::lock_guard s_Lock(m_SettingsMutex);
    IPluginInterface::SetSettingDouble(p_Section, p_Name, p_Value);
}

void FreelancerMod::SetSettingBool(const ZString& p_Section, const ZString& p_Name, bool p_Value) {
    std::lock_guard s_Lock(m_SettingsMutex);
    IPluginInterface::SetSettingBool(p_Section, p_Name, p_Value);
}

ZString FreelancerMod::GetSetting(const ZString& p_Section, const ZString& p_Name, const ZString& p_Default) {
    std::lock_guard s_Lock(m_SettingsMutex);
    return IPluginInterface::GetSetting(p_Section, p_Name, p_Default);
}

bool FreelancerMod::GetSettingBool(const ZString& p_Section, const ZString& p_Name, bool p_Default) {
    std::lock_guard s_Lock(m_SettingsMutex);
    return IPluginInterface::GetSettingBool(p_Section, p_Name, p_Default);
}

bool FreelancerMod::HasSetting(const ZString& p_Section, const ZString& p_Name) {
    std::lock_guard s_Lock(m_SettingsMutex);
    return IPluginInterface::HasSetting(p_Section, p_Name);
}

void FreelancerMod::RemoveSetting(const ZString& p_Section, const ZString& p_Name) {
    std::lock_guard s_Lock(m_SettingsMutex);
    IPluginInterface::RemoveSetting(p_Section, p_Name);
}

// The holsterable mace (concealable_mace, independent of weapon_rarity) and
// long melee weapons (holster_long_melee) are written first, so the random
// loadout plan that follows reads the HolsterAbility and ItemSize they leave.
void FreelancerMod::ApplyHolsters(const char* p_When) {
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

void FreelancerMod::RestoreHolsters(const char* p_When) {
    m_Mace.Restore(p_When);
    m_MeleeHolster.Restore(p_When);
    m_BackAttach.SetItems({});
}

bool FreelancerMod::LoadBool(std::string_view p_Key, bool p_Default) {
    CheckTableDefault(p_Key, p_Default ? "true" : "false");

    if (!HasSetting(kSettings, p_Key)) {
        SetSettingBool(kSettings, p_Key, p_Default);
        return p_Default;
    }

    // The SDK returns the default for unparsable values; two different
    // defaults disagree exactly when the stored value is unparsable.
    const bool s_IfTrue = GetSettingBool(kSettings, p_Key, true);

    if (s_IfTrue != GetSettingBool(kSettings, p_Key, false)) {
        Log("settings: {} = \"{}\" is not a boolean; using {}", p_Key, GetSetting(kSettings, p_Key, "").ToStringView(),
            p_Default);
        return p_Default;
    }

    return s_IfTrue;
}

double FreelancerMod::LoadDouble(std::string_view p_Key, double p_Default) {
    CheckTableDefault(p_Key, fr::FormatSettingNumber(p_Default));

    if (!HasSetting(kSettings, p_Key)) {
        SetSettingDouble(kSettings, p_Key, p_Default);
        return p_Default;
    }

    return LoadNumber(p_Key, p_Default);
}

double FreelancerMod::LoadNumber(std::string_view p_Key, double p_Default) {
    const fr::SettingInfo* s_Info = fr::FindSetting(p_Key);

    if (!s_Info)
        return SettingDouble(p_Key, p_Default);

    // Held from the read to the save, so a change made in the Settings tab in between isn't overwritten.
    std::lock_guard s_Lock(m_SettingsMutex);
    const ZString s_Raw = GetSetting(kSettings, p_Key, "");
    const fr::LoadedSettingNumber s_Number = fr::LoadSettingNumber(*s_Info, s_Raw.ToStringView());

    if (s_Number.fix == fr::SettingNumberFix::None)
        return s_Number.value;

    const std::string s_Text = fr::FormatSettingNumber(s_Number.value);

    if (s_Number.fix == fr::SettingNumberFix::Clamped)
        Log("settings: {} = \"{}\" is outside {}..{}; using and saving {}", p_Key, s_Raw.ToStringView(),
            fr::FormatSettingNumber(s_Info->min), fr::FormatSettingNumber(s_Info->max), s_Text);
    else
        Log("settings: {} = \"{}\" is not a number; using and saving the default, {}", p_Key, s_Raw.ToStringView(),
            s_Text);

    SetSetting(kSettings, p_Key, s_Text);
    return s_Number.value;
}

double FreelancerMod::ReadIniOnlyDouble(std::string_view p_Key, double p_Default) {
    return HasSetting(kSettings, p_Key) ? SettingDouble(p_Key, p_Default) : p_Default;
}

double FreelancerMod::SettingDouble(std::string_view p_Key, double p_Default) {
    // Read as the settings window reads it; NaN and infinities are rejected so callers never see them.
    const ZString s_Raw = GetSetting(kSettings, p_Key, "");
    const std::optional<double> s_Value = fr::ParseSettingNumber(s_Raw.ToStringView());

    if (!s_Value) {
        Log("settings: {} = \"{}\" is not a number; using {}", p_Key, s_Raw.ToStringView(), p_Default);
        return p_Default;
    }

    return *s_Value;
}

double FreelancerMod::LoadPercent(std::string_view p_Key, double p_DefaultFraction) {
    return fr::PercentToFraction(LoadDouble(p_Key, fr::FractionToPercent(p_DefaultFraction)));
}

int32_t FreelancerMod::LoadInt(std::string_view p_Key, int32_t p_Default) {
    CheckTableDefault(p_Key, fmt::format("{}", p_Default));

    if (!HasSetting(kSettings, p_Key)) {
        SetSettingInt(kSettings, p_Key, p_Default);
        return p_Default;
    }

    // A row's range is within 32 bits; a key with no row can hold any number.
    return static_cast<int32_t>(std::clamp(std::round(LoadNumber(p_Key, p_Default)), static_cast<double>(INT32_MIN),
                                           static_cast<double>(INT32_MAX)));
}

void FreelancerMod::SetScene(std::string p_Scene, std::string p_Type) {
    m_Scene = std::move(p_Scene);
    m_Type = std::move(p_Type);
    m_IsMission = fr::IsFreelancerMission(m_Type, m_Scene);
}

bool FreelancerMod::HasStatusTab() const {
    return m_Edition && m_Edition->HasStatusTab();
}

bool FreelancerMod::MarksMission() const {
    return fr::IsSmallEdition(fr::BuiltEdition()) ? fr::MissionKindOf(m_Type, m_Scene) != fr::MissionKind::None
                                                  : m_IsMission;
}

DEFINE_PLUGIN_DETOUR(FreelancerMod, bool, ZEntitySceneContext_LoadScene, ZEntitySceneContext* th,
                     SSceneInitParameters& parameters) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    // Freelancer Essentials: an active Randomizer pauses it (and one gone resumes it), before any of this load's work.
    CheckPeer(m_SawLoadScene ? fr::PeerCheck::LoadScene : fr::PeerCheck::FirstLoadScene);
    m_SawLoadScene = true;
    m_CardScenePlaying.store(false);

    if (!m_Active) {
        // A paused Essentials changes nothing, but its update card still waits for the safehouse (CheckUpdateNotice).
        const std::string_view s_Type = parameters.m_Type.ToStringView();
        m_PausedCardScene = m_Paused.load() && fr::IsFreelancerScene(s_Type) &&
                            !fr::IsFreelancerMission(s_Type, parameters.m_SceneResource.ToStringView());
        return HookResult<bool>(HookAction::Continue());
    }

    // A setting changed in the overlay: this scene gets the new values.
    ReloadConfigIfChanged("LoadScene");

    if (m_Edition)
        m_Edition->OnLoadScene(th, parameters, LoadStep::Start);

    // A new load: the last swap's alias ends here (a full variant sets it
    // again at the end of this detour). Restarts come without a LoadScene and keep it.
    ClearSceneAlias();

    try {
        if (m_Edition)
            m_Edition->OnLoadScene(th, parameters, LoadStep::Reset);

        m_LoadPending = true;
        m_ClearedWithoutLoad = false;
        SetScene(std::string(parameters.m_SceneResource.ToStringView()), std::string(parameters.m_Type.ToStringView()));

        if (m_Edition)
            m_Edition->OnLoadScene(th, parameters, LoadStep::Recorded);

        // The Randomizer logged the scene with its bricks.
        if (!HasStatusTab())
            LogTo(fr::LogTopic::Missions, "load scene {} (type \"{}\"): {}", m_Scene, m_Type,
                  SceneKindText(m_Type, m_Scene));

        if (!m_SawLoadingStage && ++m_LoadScenesWithoutStage >= 2 && !m_WarnedStageNotReached) {
            m_WarnedStageNotReached = true;
            Log("{}", StageNotReached());
        }

        UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
            p_Snapshot.scene = m_Scene;
            p_Snapshot.type = m_Type;
            p_Snapshot.isMission = m_IsMission;
            p_Snapshot.status = m_WarnedStageNotReached ? StageNotReached() : "Loading...";
            p_Snapshot.stageNotReached = m_WarnedStageNotReached;
        });

        // The bug report's mission markers (always written, whatever log_missions says): a new load ends the
        // mission before it, and a mission starts one.
        if (m_MissionMarkerOpen) {
            m_MissionMarkerOpen = false;
            Log("{}", fr::MissionEndLine());
            m_MissionMarkers.fetch_add(1);
        }

        if (MarksMission()) {
            m_MissionMarkerOpen = true;
            Log("{}", fr::MissionStartLine(m_Scene));
            m_MissionMarkers.fetch_add(1);
        }

        if (m_Edition)
            m_Edition->OnLoadScene(th, parameters, LoadStep::BeforeWeapons);

        // Before the loadout: its scene state and the item ledger cleared, the departure snapshot frozen (or kept).
        // The ledger fills as "Inventory items" hands out the packed items.
        if (m_Qol) {
            m_Ownership.OnSceneLoad(m_Scene, m_Type, "LoadScene");
            m_GearReturn.OnSceneLoad(m_Scene, m_Type);

            // The holsters first, then the edition's rarities (ApplyHolsters).
            if (fr::IsFreelancerScene(m_Type)) {
                ApplyHolsters("LoadScene");
            }
            else {
                RestoreHolsters("LoadScene (not a Freelancer scene)");

                if (m_Edition)
                    m_Edition->RestoreRarities("LoadScene (not a Freelancer scene)");
            }
        }

        if (m_Edition)
            m_Edition->OnLoadScene(th, parameters, LoadStep::AfterWeapons);

        if (m_Qol) {
            m_FreeItems.OnSceneLoad(m_Scene, m_Type, "LoadScene");

            // After the loadout's scene setup and the free items': the packed items, the given items and the wall
            // loans are excluded from the judge.
            m_Ownership.BuildPickupJudge("LoadScene");
        }
    }
    catch (const std::exception& e) {
        LogError("LoadScene hook failed: {}", e.what());
    }
    catch (...) {
        LogError("LoadScene hook failed: unknown exception");
    }

    // Guards itself, so a throw above does not skip it.
    if (m_Edition)
        m_Edition->OnLoadScene(th, parameters, LoadStep::Variants);

    return HookResult<bool>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(FreelancerMod, void, ZEntitySceneContext_SetLoadingStage, ZEntitySceneContext* th,
                     ESceneLoadingStage stage) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    if (!m_Active) {
        if (stage == ESceneLoadingStage::eLoading_ScenePlaying && m_PausedCardScene && m_Paused.load())
            m_CardScenePlaying.store(true);

        return HookResult<void>(HookAction::Continue());
    }

    try {
        m_SawLoadingStage = true;
        m_Stage.store(static_cast<int>(stage), std::memory_order_relaxed);

        // Before the line: a fault while writing it is the new stage's (the Randomizer's load fault watch).
        if (m_Edition)
            m_Edition->OnLoadingStage(th, stage, StageStep::BeforeLine);

        LogTo(fr::LogTopic::Missions, "loading stage {}", StageLabel());

        if (m_Edition)
            m_Edition->OnLoadingStage(th, stage, StageStep::AfterLine);

        if (stage == ESceneLoadingStage::eLoading_AssetsLoaded && th && m_ClearedWithoutLoad) {
            // A scene was cleared and no LoadScene followed (seen on restarts):
            // the scene context still holds what is being loaded. pro.repo is
            // written here, before the scene is allocated and its entities built.
            m_ClearedWithoutLoad = false;
            ReloadConfigIfChanged("restart");
            // A swapped load's restart reloads the swapped scene: counted as the contract's (SceneOf.h).
            const std::string_view s_Loaded = th->m_SceneInitParameters.m_SceneResource.ToStringView();
            std::string s_Scene = SceneOf(th);
            std::string s_Type(th->m_SceneInitParameters.m_Type.ToStringView());

            LogTo(fr::LogTopic::Missions, "load without LoadScene (a restart, so far): {} (type \"{}\"): {}",
                  SceneLabelOf(s_Loaded), s_Type, SceneKindText(s_Type, s_Scene));

            // The edition compares the restart's scene with the last one first.
            if (m_Edition)
                m_Edition->OnRestart(th, LoadStep::Start);

            SetScene(std::move(s_Scene), std::move(s_Type));

            UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
                p_Snapshot.scene = m_Scene;
                p_Snapshot.type = m_Type;
                p_Snapshot.isMission = m_IsMission;
            });

            if (MarksMission()) {
                // A restart is a new run of the mission: the bug report's This mission starts here (the scene's
                // clear ended the run before it).
                if (!m_MissionMarkerOpen) {
                    m_MissionMarkerOpen = true;
                    Log("{}", fr::MissionStartLine(m_Scene));
                    m_MissionMarkers.fetch_add(1);
                }

                m_LoadPending = true;
            }

            if (m_Edition)
                m_Edition->OnRestart(th, LoadStep::BeforeWeapons);

            // As at LoadScene: before the loadout.
            if (m_Qol) {
                m_Ownership.OnSceneLoad(m_Scene, m_Type, "restart (eLoading_AssetsLoaded)");
                m_GearReturn.OnSceneLoad(m_Scene, m_Type);

                if (fr::IsFreelancerScene(m_Type)) {
                    ApplyHolsters("restart (eLoading_AssetsLoaded)");
                }
                else {
                    RestoreHolsters("restart (not a Freelancer scene)");

                    if (m_Edition)
                        m_Edition->RestoreRarities("restart (not a Freelancer scene)");
                }
            }

            if (m_Edition)
                m_Edition->OnRestart(th, LoadStep::AfterWeapons);

            if (m_Qol) {
                m_FreeItems.OnSceneLoad(m_Scene, m_Type, "restart (eLoading_AssetsLoaded)");
                m_Ownership.BuildPickupJudge("restart (eLoading_AssetsLoaded)");
            }
        }
        else if (stage == ESceneLoadingStage::eLoading_SceneStarted && th) {
            m_LoadPending = false;

            if (m_Edition)
                m_Edition->OnLoadingStage(th, stage, StageStep::Branch);
        }
        else if (stage == ESceneLoadingStage::eLoading_ScenePlaying) {
            // The updater's notice waits for a scene its card shows in (CheckUpdateNotice): the safehouse for the
            // Randomizer and Essentials; for a small mod, whose player may never visit it, the main menu or a mission
            // it runs in.
            const bool s_Safehouse = fr::IsFreelancerScene(m_Type) && !m_IsMission;
            const bool s_RunsHere = m_Edition && m_Edition->RunsHere();

            if (fr::IsUpdateCardScene(fr::BuiltEdition(), s_Safehouse, fr::IsMainMenuScene(m_Scene), s_RunsHere))
                m_CardScenePlaying.store(true);

            if (m_Edition)
                m_Edition->OnLoadingStage(th, stage, StageStep::Branch);

            UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) { p_Snapshot.status = "Playing."; });
        }
    }
    catch (const std::exception& e) {
        LogError("SetLoadingStage hook failed: {}", e.what());
    }
    catch (...) {
        LogError("SetLoadingStage hook failed: unknown exception");
    }

    // The handlers from here on catch everything themselves (the edition's guard theirs).
    if (m_Edition)
        m_Edition->OnLoadingStage(th, stage, StageStep::AfterBlock);

    if (m_Qol) {
        m_LegalSniper.OnLoadingStage(stage, fr::IsFreelancerScene(m_Type));
        m_MeleeBriefcase.OnLoadingStage(stage, fr::IsFreelancerScene(m_Type));
    }

    if (m_Edition)
        m_Edition->OnLoadingStage(th, stage, StageStep::AfterBriefcase);

    if (m_Qol) {
        // After the edition's variants, blend start, safe spots and crate lamps: the spots are found as they left the
        // scene.
        m_SickSpots.OnLoadingStage(stage, th);
        FixToiletSwitch(stage, th, m_Config.newYorkToiletFix);
        m_SupplierSites.LoadingStage(th, stage);
        m_Ownership.OnLoadingStage(th, stage);
        m_GearReturn.OnLoadingStage(th, stage);
    }

    if (m_Edition)
        m_Edition->OnLoadingStage(th, stage, StageStep::AfterOwnership);

    if (m_Qol) {
        // After the Randomizer's loadout armed its delivery (it waits for its CreateItems).
        m_FreeItems.OnLoadingStage(stage);
        // After the Randomizer set the visit's number (StageStep::Branch).
        m_GearSlots.OnLoadingStage(stage, th);
        m_Coin.OnLoadingStage(stage, th);
        m_CrateCoin.OnLoadingStage(stage, th);
        m_Fishing.OnLoadingStage(stage, th);
    }

    if (m_Edition)
        m_Edition->OnLoadingStage(th, stage, StageStep::AfterFishing);

    if (m_Qol) {
        m_Meeting.OnLoadingStage(stage, th);
        m_DeathPenalty.OnLoadingStage(stage, th);
    }

    if (m_Edition)
        m_Edition->OnLoadingStage(th, stage, StageStep::AfterDeathPenalty);

    if (m_Qol)
        m_SuspectMarks.OnLoadingStage(stage, th);

    if (m_Edition)
        m_Edition->OnLoadingStage(th, stage, StageStep::End);

    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(FreelancerMod, void, ZEntitySceneContext_ClearScene, ZEntitySceneContext* th,
                     bool bFullyUnloadScene) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    m_CardScenePlaying.store(false);

    if (!m_Active)
        return HookResult<void>(HookAction::Continue());

    if (m_Edition)
        m_Edition->OnClearScene(th, ClearStep::Start);

    try {
        const std::string s_Scene =
            th ? SceneLabelOf(th->m_SceneInitParameters.m_SceneResource.ToStringView()) : "<no scene context>";
        LogTo(fr::LogTopic::Missions, "clear scene {} (fully unload: {})", s_Scene, bFullyUnloadScene);

        // The bug report's end marker (always written) for the mission whose start marker is open; not at a clear
        // during a pending load, which clears the scene before the one that marker started.
        if (m_MissionMarkerOpen && !m_LoadPending) {
            m_MissionMarkerOpen = false;
            Log("{}", fr::MissionEndLine());
            m_MissionMarkers.fetch_add(1);
        }

        if (m_Edition)
            m_Edition->OnClearScene(th, ClearStep::AfterMarkers);

        if (m_Qol) {
            m_SickSpots.OnSceneClear();
            m_LegalSniper.Restore("scene clear");
            m_MeleeBriefcase.Restore("scene clear");
            m_SupplierSites.SceneClear();
        }

        if (m_Edition)
            m_Edition->OnClearScene(th, ClearStep::AfterSites);

        if (m_Qol) {
            m_Ownership.OnSceneClear();
            m_GearReturn.OnSceneClear();
        }

        if (m_Edition)
            m_Edition->OnClearScene(th, ClearStep::AfterOwnership);

        if (m_Qol) {
            m_FreeItems.OnSceneClear(m_LoadPending);
            m_PickupNotice.OnSceneClear();
            m_BackAttach.OnSceneClear();
            m_NpcLabels.OnSceneClear();
            m_GearSlots.OnSceneClear();
            m_Coin.OnSceneClear();
            m_Fishing.OnSceneClear();
        }

        if (m_Edition)
            m_Edition->OnClearScene(th, ClearStep::AfterFishing);

        if (m_Qol) {
            m_Meeting.OnSceneClear();
            m_DeathPenalty.OnSceneClear();
        }

        if (m_Edition)
            m_Edition->OnClearScene(th, ClearStep::AfterDeathPenalty);

        if (m_Qol)
            m_SuspectMarks.OnSceneClear();

        // The edition's own clear: a clear during a pending load (the engine normally clears the old scene first)
        // keeps the load's state.
        if (m_Edition)
            m_Edition->OnClearScene(th, ClearStep::End);

        // A clear after LoadScene: the overlay keeps "Loading...".
        if (m_LoadPending)
            return HookResult<void>(HookAction::Continue());

        // Until a LoadScene: a restart loads again without one, and pro.repo
        // is then written at eLoading_AssetsLoaded.
        m_ClearedWithoutLoad = true;

        UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
            p_Snapshot.status = m_WarnedStageNotReached ? StageNotReached() : "Level unloaded.";
        });
    }
    catch (const std::exception& e) {
        LogError("ClearScene hook failed: {}", e.what());
    }
    catch (...) {
        LogError("ClearScene hook failed: unknown exception");
    }

    return HookResult<void>(HookAction::Continue());
}

// Always added: hands the game's events to the features that watch them.
DEFINE_PLUGIN_DETOUR(FreelancerMod, void, ZAchievementManagerSimple_OnEventSent, ZAchievementManagerSimple* /*th*/,
                     uint32_t eventIndex, const ZDynamicObject& event) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    if (!m_Active)
        return HookResult<void>(HookAction::Continue());

    // The event's JSON is serialized once, the first time a listener reads it, and shared (none reading it: never).
    const EventText s_Event(event);

    if (m_Qol) {
        // Each catches everything itself.
        if (m_SupplierSites.On())
            m_SupplierSites.OnEventSent(eventIndex, s_Event);

        // Before the Randomizer's loadout: the CpdSet is merged and the item ledger has the item event when the
        // loadout reads them.
        m_Ownership.OnEventSent(eventIndex, s_Event);

        // After the item ownership (it reads the ledger and the merged CpdSet), before the edition: the Randomizer's
        // loadout leaves the items planned here out of its own save check.
        m_GearReturn.OnEventSent(eventIndex, s_Event);

        // The Arrange Meeting fix (135): the meeting, the leader's escape and burner phone pickups.
        if (m_Meeting.EventsOn())
            m_Meeting.OnEventSent(s_Event);

        // The free items' save checks (a mission CpdSet).
        m_FreeItems.OnEventSent(eventIndex, s_Event);
    }

    // The edition's watchers (none reads what the meeting fix writes).
    if (m_Edition)
        m_Edition->OnEvent(eventIndex, s_Event);

    return HookResult<void>(HookAction::Continue());
}

void FreelancerMod::OnFrameUpdate(const SGameUpdateEvent& p_UpdateEvent) {
    if (!m_Active)
        return;

    try {
        const double s_Dt = p_UpdateEvent.m_GameTimeDelta.ToSeconds();

        if (m_Edition)
            m_Edition->OnFrame(s_Dt, FrameStep::Start);

        if (m_Qol) {
            m_LegalSniper.Tick(s_Dt);
            m_MeleeBriefcase.Tick(s_Dt);
        }

        if (m_Edition)
            m_Edition->OnFrame(s_Dt, FrameStep::AfterBriefcase);

        if (m_Qol)
            m_SupplierSites.FrameTick(s_Dt);

        if (m_Edition)
            m_Edition->OnFrame(s_Dt, FrameStep::AfterSites);

        // Right after the Randomizer's loadout tick.
        if (m_Qol) {
            m_FreeItems.Tick(s_Dt);
            m_Ownership.Tick(s_Dt);
            m_GearReturn.Tick(s_Dt);

            // Not while the next scene loads: LoadScene has read the settings again, and the visit it ends keeps its
            // number.
            if (!m_LoadPending)
                m_GearSlots.Tick();

            m_Coin.Tick(s_Dt);
            m_Fishing.Tick(s_Dt);
        }

        if (m_Edition)
            m_Edition->OnFrame(s_Dt, FrameStep::AfterFishing);

        if (m_Qol)
            m_Meeting.Tick(s_Dt);

        if (m_Edition)
            m_Edition->OnFrame(s_Dt, FrameStep::AfterMeeting);

        if (m_Qol) {
            m_PickupNotice.Tick(s_Dt);
            m_BackAttach.Tick();
            m_NpcLabels.Tick(s_Dt);
            m_SuspectMarks.Tick();
        }

        if (m_Edition)
            m_Edition->OnFrame(s_Dt, FrameStep::End);
    }
    catch (const std::exception& e) {
        if (m_Edition)
            m_Edition->OnFrameFailed();

        LogError("frame update failed: {}{}", e.what(), HasStatusTab() ? "; read-back stopped" : "");
    }
    catch (...) {
        if (m_Edition)
            m_Edition->OnFrameFailed();

        LogError("frame update failed: unknown exception{}", HasStatusTab() ? "; read-back stopped" : "");
    }
}

void FreelancerMod::CheckPeer(fr::PeerCheck p_Check) {
    if (fr::BuiltEdition() != fr::Edition::Essentials)
        return;

    try {
        const PeerModule s_Peer = FindPeer(fr::Edition::Randomizer);
        const fr::PeerCheckPlan s_Plan =
            fr::PlanPeerCheck(p_Check, m_Config.enabled, m_Active.load(), m_Paused.load(),
                              fr::PeerRandomizerActive(s_Peer.loaded, s_Peer.randomizerActive));

        // Running again: what the skipped detours left is forgotten before the features act.
        if (s_Plan.action == fr::PeerAction::Resume || s_Plan.action == fr::PeerAction::Start)
            ResumeQol();

        // Then the state, before the restores and the log text: nothing that throws below can leave Essentials
        // running beside an active Randomizer.
        m_PeerOutdated.store(s_Peer.loaded && !s_Peer.randomizerActive);
        m_Active.store(s_Plan.active);
        m_Paused.store(s_Plan.paused);
        m_PeerChecked = true;

        if (s_Plan.action == fr::PeerAction::Pause)
            PauseQol("LoadScene: Freelancer Randomizer is active");

        // At every check that finds it paused: one that starts paused has nothing to put back, so no Pause action.
        if (s_Plan.paused)
            m_Ownership.MarkCaseStale("Freelancer Essentials is paused");

        const std::string s_Path = fr::LogPathText(s_Peer.path);
        std::string s_Found = "not loaded";

        if (s_Peer.loaded && !s_Peer.randomizerActive)
            s_Found = fmt::format("loaded ({}), a release from before Freelancer Essentials", s_Path);
        else if (s_Peer.loaded)
            s_Found = fmt::format("loaded ({}), {}", s_Path, *s_Peer.randomizerActive ? "active" : "off this session");

        if (p_Check == fr::PeerCheck::EngineInitialized) {
            Log("essentials: OnEngineInitialized: Freelancer Randomizer {}; Freelancer Essentials {}", s_Found,
                s_Plan.paused ? "is paused" : (s_Plan.active ? "runs" : "is off"));
        }
        else {
            switch (s_Plan.action) {
                case fr::PeerAction::Pause:
                    Log("essentials: paused (LoadScene: Freelancer Randomizer {}): every Freelancer Essentials change "
                        "is put back, and it changes nothing until Freelancer Randomizer is gone",
                        s_Found);
                    break;
                case fr::PeerAction::Resume:
                    Log("essentials: running again (LoadScene: Freelancer Randomizer {}): Freelancer Essentials acts "
                        "from this scene load on",
                        s_Found);
                    break;
                case fr::PeerAction::Start:
                    Log("essentials: runs (LoadScene: Freelancer Randomizer {}): Freelancer Essentials acts from this "
                        "scene load on",
                        s_Found);
                    break;
                case fr::PeerAction::None: break;
            }

            if (s_Plan.paused && p_Check == fr::PeerCheck::FirstLoadScene)
                Log("essentials: Freelancer Randomizer is loaded and active; Freelancer Essentials is paused and "
                    "changes nothing (Freelancer Randomizer has all of its features)");
        }
    }
    catch (const std::exception& e) {
        LogPeerCheckFailed(e.what());
    }
    catch (...) {
        LogPeerCheckFailed("unknown exception");
    }
}

void FreelancerMod::LogPeerCheckFailed(const char* p_What) {
    // The state stays as the last check left it (before any check: Essentials doesn't run).
    LogError("essentials: the check for Freelancer Randomizer failed: {}; Freelancer Essentials {}", p_What,
             !m_PeerChecked    ? "doesn't run until a check succeeds"
             : m_Paused.load() ? "is paused"
             : m_Active.load() ? "runs"
                               : "is off");
}

void FreelancerMod::PauseQol(const char* p_Why) {
    RestoreHolsters(p_Why);
    m_MeleeBriefcase.Restore(p_Why);
    m_LegalSniper.Restore(p_Why);
    m_SupplierSites.RestoreZones(p_Why, true);
    m_GearSlots.Disarm(p_Why);
    m_Coin.Disarm(p_Why);
    m_Fishing.RestoreNow(p_Why);
    // The paused detours skip every scene clear and load from here on: nothing is left armed.
    ForgetQolScene();
    m_CardScenePlaying.store(false);

    // The bug report's mission ends here (the paused LoadScene writes no marker).
    if (m_MissionMarkerOpen) {
        m_MissionMarkerOpen = false;
        Log("{}", fr::MissionEndLine());
        m_MissionMarkers.fetch_add(1);
    }
}

void FreelancerMod::ResumeQol() {
    // The scene clears the skipped detours missed.
    ForgetQolScene();
}

void FreelancerMod::ForgetQolScene() {
    // In the ClearScene detour's order; each catches everything itself.
    m_SickSpots.OnSceneClear();
    m_SupplierSites.SceneClear();
    m_Ownership.OnSceneClear();
    m_GearReturn.OnSceneClear();
    m_FreeItems.OnSceneClear(false);
    m_PickupNotice.OnSceneClear();
    m_BackAttach.OnSceneClear();
    m_NpcLabels.OnSceneClear();
    m_GearSlots.OnSceneClear();
    m_Coin.OnSceneClear();
    m_Fishing.OnSceneClear();
    m_Meeting.OnSceneClear();
    m_DeathPenalty.OnSceneClear();
    m_SuspectMarks.OnSceneClear();
}

void FreelancerMod::OnDrawMenu() {
    if (ImGui::Button(WindowTitle()) && m_MenuButtonDebounce.Accept(ImGui::GetTime()))
        m_ShowWindow = !m_ShowWindow;
}

void FreelancerMod::DrawDisclaimer() {
    WrappedTextAvail("This mod is fan-made and not affiliated with or endorsed by IO Interactive. By using "
                     "it, you agree that you are doing so of your own free will and at your own risk.");
    ImGui::Separator();
}

void FreelancerMod::DrawModOffNote() {
    WrappedTextAvail(fmt::format("The mod is off. To turn it on, check \"Mod enabled\" in the Settings "
                                 "tab (or set enabled = true under [settings] in {}), then restart the "
                                 "game.",
                                 SettingsFile()));
}

void FreelancerMod::DrawPausedPane(const OverlaySnapshot& p_Snapshot) {
    ImGui::PushID("fr-paused");
    Callout(kNotableColor, [&](float p_Width) {
        // A Randomizer from before Essentials (no FrRandomizerActive export) doesn't copy the settings yet.
        const fr::PausedCalloutCopy s_Copy = fr::PausedCalloutText(m_PeerOutdated.load());
        CalloutHeading(kNotableColor, ICON_MD_PAUSE_CIRCLE_OUTLINE, s_Copy.title, p_Width);
        WrappedText(s_Copy.body, p_Width);
        ImGui::Spacing();
        WrappedText(s_Copy.uninstall, p_Width);
    });
    ImGui::PopID();

    // No tabs: the updater still runs, so its switches (not Mod enabled, which changes nothing while paused), then the
    // bug report.
    ImGui::Spacing();
    ImGui::SeparatorText(ICON_MD_SETTINGS " Updates");
    m_SettingsMenu.DrawUpdateRows(p_Snapshot.enabled);
    ImGui::Spacing();
    ImGui::SeparatorText(ICON_MD_BUG_REPORT " Report a bug");
    DrawReportTab(p_Snapshot);
}

void FreelancerMod::OnDrawUI(bool p_HasFocus) {
    // First: an updater key the Randomizer's migration copied acts as the Settings tab's change would, but never asks
    // to go back to Stable.
    ApplyQueuedUpdateKeys();
    SaveGoBack();

    // The update card, a paused Freelancer Essentials' too (in the safehouse, after Freelancer Randomizer's cards).
    CheckUpdateNotice();
    DrawUpdateNotice();
    const bool s_Paused = m_Paused.load();

    if (m_Edition)
        m_Edition->DrawNotices();

    // What the features left on screen stays hidden while they pass through (Essentials paused).
    if (m_Qol && m_Active) {
        m_NpcLabels.Draw();
        m_SuspectMarks.Draw();
        m_PickupNotice.Draw();
    }

    if (!p_HasFocus || !m_ShowWindow)
        return;

    OverlaySnapshot s_Snapshot;
    {
        std::lock_guard s_Lock(m_SnapshotMutex);
        s_Snapshot = m_Snapshot;
    }

    const ImVec2 s_Viewport = ImGui::GetMainViewport()->Size;
    ImGui::SetNextWindowSize(ImVec2(s_Viewport.x * 0.5f, s_Viewport.y * 0.8f), ImGuiCond_FirstUseEver);

    // Touch: drag the body to scroll, a wide scrollbar (see TouchScroll).
    if (m_Window.Begin(WindowTitle(), &m_ShowWindow)) {
        // Above the tabs: the notices send the player here, whichever tab is open. Nothing when there's no news. The
        // edition's own (the Randomizer's migration notice) above the update box.
        if (m_Edition)
            m_Edition->DrawWindowTop();

        DrawUpdateSection();

        if (s_Paused) {
            // Paused: the callout, the update switches and the bug report (no tabs: the other settings would do
            // nothing).
            DrawPausedPane(s_Snapshot);
        }
        else {
            // No Status tab: the Settings tab instead (should m_Pane ever hold Status).
            const bool s_StatusTab = HasStatusTab();

            if (!s_StatusTab && m_Pane == OverlayPane::Status)
                m_Pane = OverlayPane::Settings;

            // Touch-safe tabs (see OverlayTab).
            if (s_StatusTab) {
                if (OverlayTab(ICON_MD_INFO_OUTLINE " Status", m_Pane == OverlayPane::Status))
                    m_Pane = OverlayPane::Status;

                ImGui::SameLine();
            }

            if (OverlayTab(ICON_MD_SETTINGS " Settings", m_Pane == OverlayPane::Settings))
                m_Pane = OverlayPane::Settings;

            ImGui::SameLine();

            if (OverlayTab(ICON_MD_BUG_REPORT " Report a bug", m_Pane == OverlayPane::Report))
                m_Pane = OverlayPane::Report;

            ImGui::Separator();

            if (m_Pane == OverlayPane::Report) {
                DrawReportTab(s_Snapshot);
            }
            else if (m_Pane == OverlayPane::Status && s_StatusTab) {
                DrawDisclaimer();

                if (!s_Snapshot.enabled) {
                    DrawModOffNote();

                    // Only the Randomizer sets it (NoteEssentialsRunning).
                    if (m_SuppressUpdateCard.load())
                        WrappedTextAvail("Freelancer Essentials is installed. It can run while Freelancer Randomizer "
                                         "is off. To use Freelancer Randomizer instead, turn on Mod enabled and "
                                         "restart the game. Freelancer Randomizer then copies your Essentials "
                                         "settings, and Freelancer Essentials pauses.");
                }
                else {
                    m_Edition->DrawStatusTab(s_Snapshot);
                }
            }
            else {
                // Without a Status tab, the disclaimer (and the mod-off note, or the late-start problem the Status tab
                // would show) head this one. The edition's notes follow.
                if (!s_StatusTab) {
                    DrawDisclaimer();

                    if (!s_Snapshot.enabled) {
                        DrawModOffNote();
                        ImGui::Separator();
                    }
                    else if (s_Snapshot.stageNotReached) {
                        WrappedTextAvail(StageNotReached());
                        ImGui::Separator();
                    }
                }

                if (m_Edition)
                    m_Edition->DrawSettingsNotes();

                // Every [settings] key, saved at once; used from the next scene load.
                m_SettingsMenu.Draw(s_Snapshot.enabled);
            }
        }
    }

    m_Window.End();
}

DEFINE_ZHM_PLUGIN(FreelancerMod)
