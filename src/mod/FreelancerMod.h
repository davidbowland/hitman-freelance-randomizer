#pragma once

#include "BlendStart.h"
#include "BrickMemory.h"
#include "BugReport.h"
#include "ClientReqShuffle.h"
#include "CoinSpawn.h"
#include "Config.h"
#include "Debounce.h"
#include "DialInfo.h"
#include "DialRows.h"
#include "Dials.h"
#include "EntityWalk.h"
#include "FishingSpot.h"
#include "GuardWeapons.h"
#include "HeldCampaign.h"
#include "InvestigationFeatures.h"
#include "ItemOwnership.h"
#include "VariantPackage.h"
#include "MoneyItems.h"
#include "CrateGuns.h"
#include "CrateLamps.h"
#include "MercesPayouts.h"
#include "PatchBook.h"
#include "NpcItemLabels.h"
#include "PickupNoticeShow.h"
#include "PrestigeShuffle.h"
#include "RandomizerConfig.h"
#include "RandomLoadout.h"
#include "RolesProbe.h"
#include "Repository.h"
#include "SafeSpotLog.h"
#include "StockSteer.h"
#include "SupplierSites.h"
#include "SupplierWalk.h"
#include "SuspectLooks.h"
#include "Seed.h"
#include "SensorDials.h"
#include "SettingsMenu.h"
#include "SettingsTable.h"
#include "SickSpotSteer.h"
#include "TargetPoolSwap.h"
#include "TargetWatch.h"
#include "ScreenNotice.h"
#include "TouchScroll.h"
#include "Update.h"
#include "DoorLockShuffle.h"
#include "EffectiveValues.h"
#include "EnforcerShuffle.h"
#include "Variants.h"
#include "VariantSettingsMenu.h"
#include "LegalSniperKits.h"
#include "DeathPenalty.h"
#include "MeetingWatch.h"
#include "BriefcaseMeleeLists.h"
#include "MaceConceal.h"
#include "WeaponRarityShuffle.h"

#include <IPluginInterface.h>

#include <Glacier/SGameUpdateEvent.h>
#include <Glacier/ZResource.h>
#include <Glacier/ZScene.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

class ZAchievementManagerSimple;
class ZDynamicObject;
class ZEvergreenCampaignManager;
class ZTemplateEntityBlueprintFactory;
struct STemplateEntityBlueprint;

class FreelancerMod : public IPluginInterface {
public:
    ~FreelancerMod() override;

    void Init() override;
    void OnEngineInitialized() override;
    void OnDrawMenu() override;
    void OnDrawUI(bool p_HasFocus) override;

private:
    // One difficulty-parameter entity this mod wrote: the scene-start fallback
    // when pro.repo could not be written before the scene loaded.
    struct Applied {
        ZEntityRef entity;
        int32_t param;
        float base;
        double multiplier;
        float written;
        bool writeOk;
        std::string status;             // "written", "write failed", then the read-back result
        bool readBackStopped = false;   // a read-back faulted; this entity is not read again
        std::optional<fr::Guid> repoId; // m_RepositoryId, for the overlay's difficulty tier
    };

    // One pro.repo entry written because its "Parameter" names a parameter the
    // mode changes (every such entry, before the scene loads).
    struct RepoWrite {
        fr::Guid guid;
        int32_t param;
        RepoValueKind kind;
        double base;
        double multiplier;
        double written;
        std::string status; // "written", then the read-back result
    };

    // Play-time checks after playing starts: read back written values and/or
    // read the live seed again at 5 s and 60 s.
    struct ReadBackTimer {
        bool armed = false;
        bool readValues = false; // values were written for this mission
        bool checkSeed = false;  // a Freelancer mission whose seed was resolved
        double elapsed = 0.0;
        bool did5 = false;
        bool did60 = false;
    };

    // The safehouse's live seed reads while a campaign is held: at eLoading_ScenePlaying, then once per second.
    struct HeldCheckTimer {
        bool armed = false;
        double elapsed = 0.0;
        double nextRead = 0.0;
    };

    // One parameter's writes (every difficulty's pro.repo entry, entity dials, or fallback entities).
    struct OverlayRow {
        std::string name;                 // friendly name (fr::DialDisplayName)
        std::string paramName;            // enumerator name
        const fr::DialInfo* info;         // static table entry; nullptr when the parameter has none
        int8_t dir;                       // the dial table's harder direction
        fr::FreelancerValue freelancer;   // how Freelancer's (professional) value turned out
        std::string value;                // fr::FreelancerValueText without the unit
        std::string unit;                 // fr::UnitLabel; empty for a count
        bool unitInferred;                // shown marked with a help icon
        std::string multiplier;           // "x1.2345", or "varies"
        std::string status;               // see fr::DialSummary::status
        std::vector<std::string> details; // one line per written entry, for the value cell's tooltip
        fr::DialRating rating;            // of multiplier: color, Effect cell and row order
    };

    // What the overlay shows; written on the game thread, copied by the render
    // thread, both under m_SnapshotMutex.
    struct OverlaySnapshot {
        bool enabled = true;
        std::string scene;
        std::string type;
        bool isMission = false;
        std::string mode;          // what this map gets: dials or nothing
        std::string status;        // short progress or problem line
        std::string readBack;      // the last check of the AI values written, for Troubleshooting
        std::string appliedAt;     // "LoadScene", "restart (eLoading_AssetsLoaded)" or "scene start (fallback)"
        std::string repoSummary;   // pro.repo entries written, per parameter count
        std::string entityCheck;   // scene start check of the rebuilt entities
        std::string sensorSummary; // sensor dials written while loading (SensorDials.cpp)
        std::optional<fr::SeedResolution> seed;
        std::optional<int32_t> lateSeed; // found after scene start; used from the next mission
        size_t found = 0;
        size_t valuesWritten = 0; // pro.repo entries and entities written
        // One per parameter; shared and immutable, so the per-frame snapshot copy does not copy rows.
        std::shared_ptr<const std::vector<OverlayRow>> rows;
        size_t hiddenRows = 0;                                 // rolled rows left out of the table: no effect
        fr::DialBands bands = fr::BandsFor(fr::RollConfig {}); // the rows' rating thresholds, for the legend
    };

    DECLARE_PLUGIN_DETOUR(FreelancerMod, ZEvergreenCampaignManager*, ZEvergreenCampaignManager_OnGenerate,
                          ZEvergreenCampaignManager* th);
    DECLARE_PLUGIN_DETOUR(FreelancerMod, bool, ZEntitySceneContext_LoadScene, ZEntitySceneContext* th,
                          SSceneInitParameters& parameters);
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void, ZEntitySceneContext_SetLoadingStage, ZEntitySceneContext* th,
                          ESceneLoadingStage stage);
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void, ZEntitySceneContext_ClearScene, ZEntitySceneContext* th,
                          bool bFullyUnloadScene);
    DECLARE_PLUGIN_DETOUR(FreelancerMod, bool, SignalOutputPin, ZEntityRef entity, uint32_t pinId,
                          const ZObjectRef& data);
    // Defined in PinHooks.cpp; added by EnsureDetours when a feature needs input pins.
    DECLARE_PLUGIN_DETOUR(FreelancerMod, bool, SignalInputPin, ZEntityRef entity, uint32_t pinId,
                          const ZObjectRef& data);
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void, ZEntityManager_ActivateEntity, ZEntityManager* th, ZEntityRef* entity,
                          void* a3);
    // Defined in GuardWeapons.cpp.
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void, ZActorInventoryHandler_StartItemStreamIn, ZActorInventoryHandler* th,
                          TArray<TEntityRef<ZItemRepositoryKeyEntity>>& rInventoryKeys,
                          TEntityRef<ZItemRepositoryKeyEntity>& rWeaponKey,
                          TEntityRef<ZItemRepositoryKeyEntity>& rGrenadeKey);
    // Defined in RandomLoadout.cpp: records the create type of 47's packed gear, which the loadout's items use.
    DECLARE_PLUGIN_DETOUR(FreelancerMod, ZCharacterSubcontrollerInventory::SCreateItem*,
                          ZCharacterSubcontrollerInventory_CreateItem, ZCharacterSubcontrollerInventory* th,
                          ZRepositoryID& repId, const ZString& sOnlineInstanceId,
                          const TArray<ZRepositoryID>& instanceModifiersToApply,
                          ZCharacterSubcontrollerInventory::ECreateItemType createItemType);
    // Always added: hands the game's events to the features that watch them.
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void, ZAchievementManagerSimple_OnEventSent, ZAchievementManagerSimple* th,
                          uint32_t eventIndex, const ZDynamicObject& event);
    // Defined in PinHooks.cpp: copies the blueprints Diana's briefing finder reads while a map variant's load is
    // armed (BriefingGraphs.h); the game drops them once the factory is built.
    DECLARE_PLUGIN_DETOUR(FreelancerMod, ZTemplateEntityBlueprintFactory*,
                          ZTemplateEntityBlueprintFactory_ZTemplateEntityBlueprintFactory,
                          ZTemplateEntityBlueprintFactory* th, STemplateEntityBlueprint* pTemplateEntityBlueprint,
                          ZResourcePending& ResourcePending);
    // Defined in VariantPackage.cpp; added only when a full variants' package was installed.
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void*, IPackageManager_SPartitionInfo_SPartitionInfo,
                          IPackageManager::SPartitionInfo* th, int32_t index, ZString partitionID,
                          IPackageManager::EPartitionType type, int32_t patchLevel);

    void OnFrameUpdate(const SGameUpdateEvent& p_UpdateEvent);

    void LoadConfig();
    // The quality-of-life keys (pickup_notice, npc_item_labels*, suspect_look_marks, concealable_mace,
    // legal_sniper_rifles, long_melee_briefcase, waive_death_penalty, arrange_meeting_fix, supplier_small_zone,
    // safehouse_coin, fishing_script, probe_npc_item_labels_all) into m_Config, each feature configured. LoadConfig
    // calls it before the randomizer's reads.
    void LoadQolConfig();
    // update_channel, written as stable when absent; an unknown value is logged and read as Stable. Both the
    // mod-off start-up and LoadConfig read it.
    fr::UpdateChannel LoadUpdateChannel();
    // A setting changed in the menu: the whole ini is read again (LoadConfig),
    // missing hooks are added, and the menu gets the values read. Called on the
    // game thread at a scene load (LoadScene, or a restart's assets loaded).
    void ReloadConfigIfChanged(const char* p_When);
    // The hooks the settings need that are not added yet (Init and after a
    // reload); hooks are never removed (their handlers check the settings).
    void EnsureDetours();
    // The ini's text of every fr::SettingsTable() key, to the Settings tab.
    void PublishSettings();
    // The Settings tab's writer (render thread).
    void WriteMenuSetting(const fr::SettingInfo& p_Info, const std::string& p_Text);
    // A Load* default that differs from the settings table's is logged (a row to fix).
    void CheckTableDefault(std::string_view p_Key, std::string_view p_Default);

    // Every call into the SDK's settings API goes through these (they hide
    // IPluginInterface's): the Settings tab writes on the render thread, the
    // hooks read and write on the game thread.
    void SetSetting(const ZString& p_Section, const ZString& p_Name, const ZString& p_Value);
    void SetSettingInt(const ZString& p_Section, const ZString& p_Name, int64 p_Value);
    void SetSettingDouble(const ZString& p_Section, const ZString& p_Name, double p_Value);
    void SetSettingBool(const ZString& p_Section, const ZString& p_Name, bool p_Value);
    ZString GetSetting(const ZString& p_Section, const ZString& p_Name, const ZString& p_Default);
    bool GetSettingBool(const ZString& p_Section, const ZString& p_Name, bool p_Default);
    bool HasSetting(const ZString& p_Section, const ZString& p_Name);

    // A Settings tab key's value; a missing key gets its default written.
    bool LoadBool(std::string_view p_Key, bool p_Default);
    double LoadDouble(std::string_view p_Key, double p_Default);
    // A share or chance: the ini holds a percent (33), the result is the fraction (0.33).
    double LoadPercent(std::string_view p_Key, double p_DefaultFraction);
    int32_t LoadInt(std::string_view p_Key, int32_t p_Default);
    // A key that is not in the Settings tab (set by hand in the ini): its value,
    // or p_Default when the ini has none. Never written.
    double ReadIniOnlyDouble(std::string_view p_Key, double p_Default);
    // An existing key's number, or p_Default when it is not one (logged).
    double SettingDouble(std::string_view p_Key, double p_Default);
    std::optional<int32_t> ReadPersistedSeed();
    void ResumeClientReqs();
    void PersistSeed(int32_t p_Seed);
    fr::PrestigeMemory ReadPrestigeMemory();
    void SavePrestigeMemory(const fr::PrestigeMemory& p_Memory);
    void LoadPayoutConfig();
    void LoadLootBounds(fr::MoneyKind p_Kind, int32_t p_Min, int32_t p_Max);
    void LoadClientReqsConfig();
    void LoadWeaponRarityConfig();
    // Game thread, in a Freelancer scene: the holsterable mace (concealable_mace on), or its restore (off). Every
    // weapon pro.repo write runs the mace first, then the rarities (m_WeaponRarity); every restore elsewhere and the
    // destructor's do the same (m_Mace.Restore, then m_WeaponRarity.Restore).
    void ApplyMace(const char* p_When);
    void LoadDoorLocksConfig();
    void LoadRandomLoadoutConfig();
    void LoadInvestigationsConfig(); // footsteps_investigate(_chance), backup_guard(_chance)
    void LoadPrestigeShuffleConfig();
    void LoadSensesConfig(); // footsteps and sensor dials
    // The campaign seed of this scene: the mission's resolved seed, else
    // generated > persisted (the safehouse's newest, maybe unpicked,
    // campaign, or the held one once it continues); empty when unknown. The prestige shuffle draws from it.
    std::optional<int32_t> SafehouseSeed();
    // The weapon rarity shuffle's campaign ([campaign] rarity_seed and
    // rarity_live): loaded at init, changed only by OnCampaignPicked,
    // OnRarityMission (fr::RarityOnPick, fr::RarityOnMission) and
    // ContinueHeldCampaign.
    void LoadRaritySeed();
    // The client reqs watch saw the campaign pick: another campaign rolls its
    // rarities, persisted and, in the safehouse, written at once. Its payouts
    // keep its generated seed p_Seed, paired with its missions' seed. False:
    // no pick, the game continues the held campaign (ContinueHeldCampaign).
    bool OnCampaignPicked(int32_t p_Seed, const char* p_How);
    // p_Seed is the campaign's own (mission) seed, found at the pick or late
    // in a mission: persisted and used from now on instead of the generated
    // seed, except by the payouts and the objectives' repair
    // (m_PayoutCampaign). What was keyed by the campaign's generated seed
    // p_Generated (the client reqs check, the prestige pick state) carries
    // over to it.
    void AdoptCampaignSeed(int32_t p_Seed, std::optional<int32_t> p_Generated);
    // A Freelancer mission runs with campaign seed p_Seed (p_Live: read from
    // the live seed entity, else resolved at LoadScene): the picked campaign's
    // own seed is bound to it, another campaign's rolls (its pick was missed).
    void OnRarityMission(int32_t p_Seed, bool p_Live, const char* p_When);
    // Keeps p_Campaign (a fr::RarityDecision's state, or the held campaign's)
    // in memory and in the ini.
    void SetRarityCampaign(const fr::RarityCampaign& p_Campaign);
    // The payouts' campaign ([campaign] payout_seed and payout_live,
    // core/PayoutSeed.h), which the objectives' repair plans from too: loaded
    // at init, changed at a generation, at a pick, at a mission's live read
    // and when the held campaign continues.
    void LoadPayoutCampaign();
    // Keeps p_Campaign in memory and in the ini (logged) when it is new.
    void SetPayoutCampaign(const fr::PayoutCampaign& p_Campaign, const char* p_When);

    // The started campaign, held while the mod follows a newer one that was
    // not started (core/HeldCampaign.h; [campaign] started_seed and held).
    void LoadHeldCampaign();
    void SetHeldCampaign(const std::optional<fr::HeldCampaign>& p_Held);
    // What the mod follows now, for holding it.
    fr::CampaignState FollowedCampaign();
    // The live seed was read (p_When, for the log): when it is the held
    // campaign's, the mod follows that campaign again, with its original
    // rarities, payouts, client reqs check and prestige cards state. In the
    // safehouse its rarities and payouts show at once; a mission keeps what it
    // loaded with. False: nothing changed.
    bool ContinueHeldCampaign(std::optional<int32_t> p_Live, const char* p_When);
    // A mission of the campaign with mission seed p_Live is playing: it is the
    // started campaign, and a campaign still held is over.
    void OnCampaignStarted(int32_t p_Live);
    // Safehouse: reads the live seed once per second of game time while
    // m_HeldCheck is armed.
    void TickHeldCheck(double p_Dt) noexcept;

    void OnSceneStarted(ZEntitySceneContext* p_Context);
    WalkStats WalkScene(const TArray<SBrickAllocationInfo>& p_Bricks, std::vector<FoundParam>& p_Found);
    WalkStats TimedWalk(const TArray<SBrickAllocationInfo>& p_Bricks, std::vector<FoundParam>& p_Found,
                        const std::vector<uint64_t>* p_OnlyBricks);
    fr::SeedResolution ResolveSceneSeed(const std::optional<int32_t>& p_Live, const char* p_LiveNote);
    void CheckLateSeed(const TArray<SBrickAllocationInfo>& p_Bricks, const char* p_Label);
    void ApplyEntities(fr::Mode p_Mode, const std::vector<FoundParam>& p_Found, int32_t p_Seed);
    float BaseOf(const FoundParam& p_Found);
    void Write(const FoundParam& p_Found, float p_Base, double p_Multiplier, float p_Value);
    void ReadBack(const char* p_Label);

    // Writing pro.repo before the scene loads (every entry whose
    // "Parameter" names a parameter the mode changes), checking the rebuilt
    // entities at scene start and restoring (RepoPatch.cpp).
    void EarlyApply(const char* p_When);
    bool ApplyRepo(fr::Mode p_Mode, int32_t p_Seed, const char* p_When);
    void ApplyFootstepEntry(const RepoParamEntry& p_Entry, int32_t p_Param, int32_t p_Seed,
                            std::map<int32_t, std::string>& p_Report);
    void ApplyAlwaysEmitEntry(const RepoParamEntry& p_Entry, std::string& p_Report);
    void LogFootsteps(int32_t p_Seed, const std::map<int32_t, std::string>& p_Report, const std::string& p_AlwaysEmit);
    void CheckEntities(const std::vector<FoundParam>& p_Found);
    void RestorePatches(const TArray<SBrickAllocationInfo>* p_Bricks, const char* p_When);
    void RestoreEntityPatches(const TArray<SBrickAllocationInfo>* p_Bricks);
    void RestoreRepoPatches();

    // The last loading stage seen, named (PinHooks.cpp).
    std::string StageLabel() const;

    void ResetMapState();
    // What this mission wrote to a difficulty parameter, for the effective-value lines.
    std::string WrittenText(int32_t p_Param) const;
    std::vector<fr::DialEntry> DialEntries() const; // this mission's writes: pro.repo entries, then entities
    void PublishRows();
    void PublishSensors(); // the sensor dials' summary and rows
    // Render thread: the Status tab's Random values section (the AI values table).
    void DrawStatusDials(const OverlaySnapshot& p_Snapshot);
    // Render thread: the latest backup notice for a few seconds, when a backup sets off and when someone answers
    // it (backup_guard_notice); a newer one replaces it.
    void DrawBackupNotice();

    // The ini's sections: the Settings tab's keys, and the updater's own state (not player choices).
    static constexpr std::string_view kSettings = "settings";
    static constexpr std::string_view kUpdates = "updates";

    // The updater (UpdateGlue.cpp and UpdateUi.cpp; Update.h has the rest). The [updates] key holding the
    // version the player last saw a notice for.
    static constexpr std::string_view kLastVersionKey = "last_version";
    // For testing the updater, an undocumented [updates] key the mod never writes: the version the update check
    // compares the channel's release against, in place of this build's ("1.0.0" is offered 1.1.0).
    static constexpr std::string_view kTestVersionKey = "test_current_version";
    static constexpr double kUpdateNoticeSeconds = 12.0;
    struct UpdateShared {
        fr::UpdateStatus status = fr::UpdateStatus::Off;
        std::optional<fr::UpdateManifest> release;                    // the channel's release, once checked
        fr::UpdateChannel releaseChannel = fr::UpdateChannel::Stable; // the channel release came from
        std::string error;                                            // InstallFailed: what to tell the player
        bool dllMissing = false; // InstallFailed: the DLL couldn't be put back, so error says how to; no retry
    };
    // Init (enabled or not): the versions, the last update's leftovers and [updates] last_version.
    // p_ExistingInstall: the ini had the mod's settings before this start.
    void InitUpdates(bool p_ExistingInstall, bool p_CheckForUpdates, bool p_AutoUpdate, fr::UpdateChannel p_Channel);
    // After InitUpdates: the start-up check when check_for_updates is on, else the "not checking" line.
    void BeginUpdateChecks();
    // The destructor, first: stops the check or download and waits for it.
    void StopUpdates();
    // Runs the check (p_Install false) or the install on m_UpdateThread, unless one is running; false when one is.
    bool StartUpdateWork(bool p_Install);
    // Returns the channel it checked.
    fr::UpdateChannel RunUpdateCheck(const std::stop_token& p_Stop);
    void RunUpdateInstall(const std::stop_token& p_Stop);
    void SetUpdateStatus(fr::UpdateStatus p_Status, std::string p_Error = {}, bool p_DllMissing = false);
    // A copy of m_Update (any thread).
    UpdateShared ReadUpdate();
    // check_for_updates or auto_update changed in the Settings tab (render thread): turning one on acts at once.
    void ApplyUpdateSetting(std::string_view p_Key, bool p_On);
    // update_channel changed in the Settings tab (render thread): with check_for_updates on, the channel's release
    // is checked again at once unless a download, a restart prompt or a "rename the DLL back" error is showing.
    void ApplyUpdateChannel(fr::UpdateChannel p_Channel);
    static std::string ReleaseUrl(const fr::Version& p_Version);
    // Opens p_Url (ASCII) in the browser; a failure is logged as "<p_Tag>: couldn't open <p_What> (error N)", never
    // with p_Url itself (the bug form's link carries the player's description).
    static void OpenUrl(std::string_view p_Tag, std::string_view p_What, const std::string& p_Url);
    // Render thread: picks the first safehouse visit's notice, draws it, and draws the window's update box.
    void CheckUpdateNotice();
    void DrawUpdateNotice();
    void DrawUpdateSection();

    // The bug report (BugReportGlue.cpp does the work, BugReportUi.cpp draws the Report a bug tab; BugReport.h has
    // the rest).
    // Both logs' text, read at once. Held only while a read is summarized or a zip's entries are made: fr::Parse's
    // views point into it, so it is not moved once parsed.
    struct ReportLogText {
        std::string current;
        std::optional<std::string> previous;
        bool currentRead = false; // this launch's log was read (else current is empty)
    };
    // The local time, and local time minus UTC in minutes.
    struct ReportClock {
        fr::LocalTime time {};
        int utcOffsetMinutes = 0;
    };
    // What Create takes from the tab and the game, copied on the render thread at the tap: the worker reads nothing
    // live.
    struct ReportInputs {
        std::string description;
        fr::ReportRange range = fr::ReportRange::Last10Min;
        ReportClock now;
        std::string scene; // OverlaySnapshot::scene
        bool freelancerMission = false;
        std::map<std::string, std::string, std::less<>> settings; // the ini's text per Settings tab key
        std::string usernameLeaf;                                 // %USERNAME%
    };
    // One "When it happened" choice as the tab shows it.
    struct ReportRow {
        fr::RangeAvailability availability;
        std::string span;
    };
    static ReportClock ReportNow();
    // The ini's text per fr::SettingsTable() key (a missing key: its default), under m_SettingsMutex.
    std::map<std::string, std::string> SettingsValues();
    // Render thread: the inputs as they are now.
    ReportInputs SnapshotReportInputs(const OverlaySnapshot& p_Snapshot);
    // Render thread: makes the zip on m_ReportThread, unless one is being made (false). p_Now: ImGui time.
    bool StartBundle(ReportInputs p_Inputs, double p_Now);
    void RunBundle(const ReportInputs& p_Inputs, const std::stop_token& p_Stop);
    // This launch's log, read to its last complete line while the mod still writes it, and the one before, whole
    // (fr::ChooseLogNames) (any thread). p_Logs is filled in place, so its text never moves.
    static void ReadReportLogs(ReportLogText& p_Logs);
    // Render thread: reads the logs on m_ReportScanThread and keeps their summary in m_ReportSummary for the tab's
    // choices, unless a read or a zip is under way, or the thread can't start (false).
    bool StartReportScan();
    // The destructor, first: stops the zip and the read and waits for them.
    void StopBugReport();
    // Explorer with the zip selected (p_Path: UTF-8).
    static void OpenReportFolder(const std::string& p_Path);
    // Render thread: the Report a bug tab (its body inside Contained, so a throw doesn't reach the overlay).
    void DrawReportTab(const OverlaySnapshot& p_Snapshot);
    void DrawReportBody(const OverlaySnapshot& p_Snapshot);
    void DrawReportRanges(bool p_Busy);
    void DrawReportResult(const fr::BundleState& p_State, const std::string& p_FormUrl,
                          const OverlaySnapshot& p_Snapshot);

    template <class F>
    void UpdateSnapshot(F&& p_Update) {
        std::lock_guard s_Lock(m_SnapshotMutex);
        p_Update(m_Snapshot);
    }

private:
    fr::Config m_Config;
    fr::RandomizerConfig m_RandomizerConfig;  // the settings fr::Config doesn't hold
    std::optional<int32_t> m_GeneratedSeed;   // OnGenerate's seed, until the campaign's own seed is adopted
    std::optional<fr::SeedAlias> m_SeedAlias; // the generated seed -> the adopted campaign seed (this session)
    fr::RarityCampaign m_Rarity;              // the picked campaign: the rarities' seed and its missions' live seed
    fr::PayoutCampaign m_PayoutCampaign;      // the last paired campaign: the payouts' seed and its missions' live seed
    std::optional<int32_t> m_StartedSeed;     // the mission seed of the last campaign a mission ran in (started_seed)
    std::optional<fr::HeldCampaign> m_Held;   // that campaign, while the mod follows a newer one (held)
    bool m_GeneratedThisVisit = false;        // a campaign was generated since the last scene clear
    HeldCheckTimer m_HeldCheck;
    bool m_FrameUpdateRegistered = false;

    // Per map. m_Scene/m_Type/m_IsMission come from LoadScene and survive
    // ClearScene (which the engine may run for the old scene after LoadScene).
    std::string m_Scene;
    std::string m_Type;
    bool m_IsMission = false;
    bool m_LoadPending = false;               // between LoadScene and scene start
    bool m_ClearedWithoutLoad = false;        // a scene was cleared and no LoadScene followed yet (a restart, so far)
    std::optional<int32_t> m_SceneRaritySeed; // the rarity seed this scene loaded with; its restarts keep it
    bool m_SceneStartedHandled = false;
    std::vector<Applied> m_Applied;                // entity writes: the scene-start fallback
    std::vector<RepoWrite> m_RepoWrites;           // pro.repo entries written for this mission
    std::set<std::string> m_HiddenRows;            // PublishRows' log lines for rows left out of the table
    bool m_RepoApplied = false;                    // pro.repo was written for this load (before the scene loaded)
    std::string m_AppliedAt;                       // when: "LoadScene", "restart (eLoading_AssetsLoaded)", ...
    fr::Mode m_Mode = fr::Mode::NotMission;        // what this map gets
    std::map<int32_t, std::string> m_EntityValues; // per parameter, the entity values seen at scene start
    ReadBackTimer m_ReadBack;
    std::optional<fr::SeedResolution>
        m_SceneSeed;                   // resolved for this mission (before the scene loads, or at scene start)
    std::optional<int32_t> m_LateSeed; // last seed found late and persisted for this map

    // Session memory: bricks where difficulty parameters were found, and how
    // many parameters each scene's last full walk found.
    fr::BrickMemory m_ParamBricks;
    bool m_LoggedNoWalk = false;         // a non-evergreen scene skipped its walk (logged once per session)
    std::optional<double> m_DialsWalkMs; // this scene start's dials walks, ms (logged with the merces search)

    // The seed each scene was first started with this session; forgotten when
    // another scene loads (kept on a full unload: a restart may fully unload
    // before its LoadScene).
    fr::SceneSeedMemory m_FirstSeeds;

    // Values this mod changed and has not restored: entities keyed by
    // (pointer, 0), pro.repo entries by (GUID high, GUID low). Restored on
    // ClearScene of the patched mission, before a new scene is patched, at a
    // non-mission scene start and on mod unload; a
    // value still holding what was written is rolled from its original (no stacking).
    fr::PatchBook m_EntityPatches;
    fr::PatchBook m_RepoPatches;
    // Footsteps: pro.repo Toggles turned on (1) from their original (0 or 1),
    // keyed like m_RepoPatches; restored with them.
    fr::PatchBook m_RepoToggles;
    std::string m_PatchedScene;

    ProRepository m_Repo;

    GuardWeapons m_GuardWeapons {m_Repo};        // guard weapon swap (guard_weapons)
    VariantPackage m_VariantPackage;             // the full variants' packages and checks
    Variants m_Variants;                         // official map variants (variants)
    MercesPayouts m_Merces;                      // payout table: random scale (payouts)
    SafeSpotLog m_SafeSpots;                     // where each safe can appear and which one did (log_safe_spots)
    CrateGuns m_CrateGuns {m_Repo};              // crate guns: seeded gun crates (crate_guns)
    CrateLamps m_CrateLamps;                     // supply crate lamps dimmed on night map variants
    MoneyItems m_MoneyItems;                     // loot amounts: each money item's own seeded amount (loot_amounts)
    TargetPoolSwap m_TargetPool;                 // target pool shuffle (target_pool)
    EnforcerShuffle m_Enforcers;                 // enforcer shuffle (enforcers)
    DoorLockShuffle m_DoorLocks;                 // door lock shuffle (door_locks)
    ClientReqShuffle m_ClientReqs;               // client requirements shuffle (client_reqs)
    WeaponRarityShuffle m_WeaponRarity {m_Repo}; // firearm rarity shuffle (weapon_rarity)
    MaceConceal m_Mace {m_Repo};                 // holsterable mace (concealable_mace)
    LegalSniperKits m_LegalSniper {m_Repo}; // legal sniper rifles in outfits that allow firearms (legal_sniper_rifles)
    BriefcaseMeleeLists m_MeleeBriefcase;   // long melee weapons fit in a briefcase (long_melee_briefcase)
    // What the player owns and 47 carries (the CPD, the item ledger), and the pickup judge: the pickup notice, the NPC
    // labels and the Arrange Meeting fix read it, and so does m_Loadout (declared after it).
    ItemOwnership m_Ownership {m_Repo};
    RandomLoadout m_Loadout {m_Repo, m_Ownership}; // random loadout (random_loadout), its deliveries and grants
    CoinSpawn m_Coin;                              // safehouse coin (safehouse_coin)
    FishingSpot m_Fishing {m_Repo};                // safehouse fishing script (fishing_script)
    InvestigationFeatures
        m_Investigations; // heard footsteps investigated, backup guards (footsteps_investigate, backup_guard)
    uint32_t m_BackupNoticeSeen =
        0; // render thread: the last backup notice shown (InvestigationFeatures::NoticeSerial)
    double m_BackupNoticeUntil = 0.0;    // render thread: ImGui time the notice goes away
    std::string_view m_BackupNoticeText; // render thread: its text (a static string of fr::BackupNoticeText)
    PickupNoticeShow m_PickupNotice;     // "UNOWNED WEAPON/TOOL" over the item's name on a new pickup (pickup_notice)
    // Labels over nearby NPCs naming the items they carry that the player could keep but does not own
    // (npc_item_labels; every item with probe_npc_item_labels_all); judged by m_Ownership.
    NpcItemLabels m_NpcLabels {[this](std::span<const fr::Guid> p_Items, bool p_Keys, bool p_All, bool p_NewWalk) {
                                   return m_Ownership.NpcLabelLines(p_Items, p_Keys, p_All, p_NewWalk);
                               },
                               [this](const fr::Guid& p_Id) { return m_Ownership.NpcItemName(p_Id); }};
    // In showdowns, a check or an X beside each of the camera's clue rows for the suspect in view
    // (suspect_look_marks).
    SuspectLookMarks m_SuspectMarks;
    PrestigeShuffle m_Prestige;  // prestige card shuffle (prestige_shuffle)
    MeetingWatch m_Meeting;      // Arrange Meeting fix (arrange_meeting_fix)
    DeathPenalty m_DeathPenalty; // no Merces taken for deaths 47 did not cause (waive_death_penalty)
    RolesProbe m_RolesProbe;     // NPC movement recorder for the mover table (probe_roles; logging only)
    // The mission's picked targets and their going down (always logged; reads the target pool's book, names kill items
    // through m_Ownership).
    TargetWatch m_TargetWatch {m_TargetPool, [this](const fr::Guid& p_Id) { return m_Ownership.NpcItemName(p_Id); }};
    EffectiveValues m_Effective;          // the effective-value check, probe C (probe_effective_values)
    SupplierWalk m_SupplierWalk {m_Repo}; // the supplier's options and selectors, for the steering
    StockSteer m_StockSteer;              // supplier steering and force pick (supplier_steer, supplier_force_pick)
    SupplierSites m_SupplierSites;        // the supplier walk and scene life, and the zone (supplier_small_zone)
    SensorDials m_Sensors;                // guard senses: the professional shared sensor's dials (sensor_dials)
    SickSpotSteer m_SickSpots;            // poisoned NPCs prefer vomit spots where 47 can kill them (sick_spot_kills)
    // Blend starts, the blend start probe (probe_blend_start) and the spawn probe (probe_hero_spawn): 47's state bits,
    // items and briefcase through the loadout's reads; the packed items' hand-out, which its entry signal waits for;
    // whether a briefcase is expected, before the spawn.
    BlendStart m_BlendStart {[this](std::optional<uint64_t>* p_Mask) { return m_Loadout.BlendHeroState(p_Mask); },
                             [this] { return m_Loadout.ProbeInventory(); },
                             [this] { return m_Loadout.BlendBriefcase(); }, [this] { return m_Loadout.BlendHandout(); },
                             [this] { return m_Loadout.BlendBriefcaseExpected(); }};

    // Read on any thread by the pin hook.
    std::atomic<int> m_Stage {-1};          // last ESceneLoadingStage seen, -1 before any
    std::atomic<int64_t> m_LoadSceneNs {0}; // steady clock at the last LoadScene

    bool m_SawLoadingStage = false;
    int m_LoadScenesWithoutStage = 0;
    bool m_WarnedStageNotReached = false;

    std::mutex m_SnapshotMutex;
    OverlaySnapshot m_Snapshot;

    // The overlay's tabs.
    enum class OverlayPane : uint8_t { Status, Settings, Report };

    bool m_ShowWindow = false;                // render thread only
    OverlayPane m_Pane = OverlayPane::Status; // render thread only: the tab shown
    bool m_ExtremeFirst = true;               // render thread only: sort the dial rows wildest first
    TouchScroll m_Window;                     // render thread only: the overlay window (drag to scroll)
    // Render thread only: a Deck tap reaches ImGui as two clicks.
    fr::Debounce m_MenuButtonDebounce {fr::kTapDebounceSeconds};
    fr::Debounce m_ExtremeFirstDebounce {fr::kTapDebounceSeconds};
    fr::Debounce m_RearmDebounce {fr::kTapDebounceSeconds}; // Settings: "Try Landslide again" (a full variant's rearm)

    // Held around every SDK settings call, and across a whole reload.
    std::recursive_mutex m_SettingsMutex;
    VariantSettingsMenu m_VariantMenu; // the Settings tab's map variant parts (m_SettingsMenu's extension)
    SettingsMenu m_SettingsMenu;
    bool m_MercesConfigured = false; // m_Merces.Configure ran once: a reload configures it again, even off
    bool m_HookedInputPin = false;   // EnsureDetours (game thread)
    bool m_HookedActivate = false;

    // The updater. check_for_updates, auto_update and update_channel: read at start, changed by the Settings tab.
    std::atomic<bool> m_CheckForUpdates = true;
    std::atomic<bool> m_AutoUpdate = false;
    std::atomic<fr::UpdateChannel> m_UpdateChannel = fr::UpdateChannel::Stable;
    // The Freelancer safehouse is playing: set at its eLoading_ScenePlaying (game thread), cleared at the next
    // LoadScene or ClearScene; read by CheckUpdateNotice.
    std::atomic<bool> m_SafehousePlaying = false;
    // Set in InitUpdates: this build's version, the running ZHMModSDK's (empty when unreadable), and whether this
    // is the first session on a newer version than the player last saw a notice for.
    fr::Version m_Version;
    // The version the update check compares against: m_Version, or test_current_version when set.
    fr::Version m_CheckVersion;
    std::optional<fr::Version> m_SdkVersion;
    bool m_JustUpdated = false;
    // Written by the updater thread, read by the overlay.
    std::mutex m_UpdateMutex;
    UpdateShared m_Update;
    std::atomic<uint64_t> m_UpdateReceived = 0; // the DLL download's bytes so far, and its size
    std::atomic<uint64_t> m_UpdateTotal = 0;
    std::atomic<bool> m_UpdateBusy = false; // m_UpdateThread is running
    // Render thread only: the first safehouse visit's notice, once picked, and the update box's buttons.
    fr::ScreenNotice m_UpdateNotice {kUpdateNoticeSeconds};
    bool m_UpdateNoticePicked = false;
    fr::UpdateNotice m_UpdateNoticeKind = fr::UpdateNotice::None;
    std::string m_UpdateNoticeVersion;
    fr::Debounce m_UpdateDebounce {fr::kTapDebounceSeconds};

    // The bug report. The mission markers (fr::MissionStartLine and MissionEndLine) written this session, so the tab
    // reads the logs again when one is added (game thread writes, render thread reads).
    std::atomic<uint64_t> m_MissionMarkers = 0;
    bool m_MissionMarkerOpen = false; // game thread: a start marker was written and its end marker not yet
    // Written by the report threads, read by the overlay.
    std::mutex m_ReportMutex;
    fr::BundleState m_Bundle;    // the Create button's state; the result stays until the next Create
    std::string m_ReportFormUrl; // the created file's GitHub bug form link
    std::shared_ptr<const fr::ReportLogSummary> m_ReportSummary; // the newest read of the logs, without their text
    std::atomic<bool> m_ReportBusy = false;                      // m_ReportThread is making a zip
    std::atomic<bool> m_ReportScanBusy = false;                  // m_ReportScanThread is reading the logs
    // Render thread only: the tab's fields, its choices as last shown, and its buttons.
    std::string m_ReportDescription;
    fr::ReportRange m_ReportRange = fr::ReportRange::Last10Min;
    bool m_ReportRangePicked = false; // the player picked a range (until then it follows fr::DefaultRange)
    std::shared_ptr<const fr::ReportLogSummary> m_ReportRowsSummary; // the read m_ReportRows were made from
    std::array<ReportRow, std::size(fr::kReportRanges)> m_ReportRows {};
    double m_ReportRowsAt = -1.0;                // ImGui time m_ReportRows were made ("now" moves on once a second)
    std::optional<uint64_t> m_ReportScanMarkers; // m_MissionMarkers when the tab last started a read of the logs
    fr::Debounce m_ReportDebounce {fr::kTapDebounceSeconds};

    // Last, so they are joined (~FreelancerMod stops them first) before the members they use are destroyed.
    std::jthread m_ReportScanThread;
    std::jthread m_ReportThread;
    std::jthread m_UpdateThread;
};

DECLARE_ZHM_PLUGIN(FreelancerMod)
