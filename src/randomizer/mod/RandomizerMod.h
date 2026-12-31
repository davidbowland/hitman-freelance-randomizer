#pragma once

// The Randomizer (Mod.h): its features and the quality-of-life ones, their event lists, the config reads, seeds and
// campaigns, the AI difficulty dials and their patch books, the Status tab, and the randomizer's own detours
// (OnGenerate, the blueprint factory, StartItemStreamIn, CreateItem, the partition info and ActivateEntity), added
// with this as their context. It reaches the plugin core's members through FreelancerMod's accessors, and is the
// supplier sites' extension (m_SupplierWalk) and the Settings tab's (m_VariantMenu). It also copies settings from the
// other mods (what changed since the last copy, at each game start: Migration.h) and shows the notice.

#include "BackupNoticeShow.h"
#include "BlendStart.h"
#include "BrickMemory.h"
#include "CashGainLog.h"
#include "ClientReqShuffle.h"
#include "CrateGuns.h"
#include "CrateLamps.h"
#include "DialInfo.h"
#include "DialRating.h"
#include "DialRows.h"
#include "Dials.h"
#include "DoorLockShuffle.h"
#include "EffectiveValues.h"
#include "EnforcerShuffle.h"
#include "EntityWalk.h"
#include "FeatureSteps.h"
#include "FootstepRepo.h"
#include "FreelancerMod.h"
#include "GuardWeapons.h"
#include "HeldCampaign.h"
#include "InvestigationFeatures.h"
#include "MercesPayouts.h"
#include "Migration.h"
#include "Mod.h"
#include "MoneyItems.h"
#include "PatchBook.h"
#include "PrestigeShuffle.h"
#include "QolFeatures.h"
#include "RandomizerConfig.h"
#include "RandomLoadout.h"
#include "Repository.h"
#include "RepoWrite.h"
#include "RolesProbe.h"
#include "SafeSpotLog.h"
#include "ScreenNotice.h"
#include "CampaignSeed.h"
#include "SensorDials.h"
#include "StockSteer.h"
#include "SupplierWalk.h"
#include "TargetPoolSwap.h"
#include "TargetWatch.h"
#include "TimedObjectives.h"
#include "VariantPackage.h"
#include "VariantSettingsMenu.h"
#include "Variants.h"
#include "WeaponRarityShuffle.h"

#include <Glacier/ZResource.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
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

class ZEvergreenCampaignManager;
class ZTemplateEntityBlueprintFactory;
struct STemplateEntityBlueprint;

class RandomizerMod final : public Mod {
public:
    explicit RandomizerMod(FreelancerMod& p_Core);
    ~RandomizerMod() override;

    RandomizerMod(const RandomizerMod&) = delete;
    RandomizerMod& operator=(const RandomizerMod&) = delete;

    // Mod.
    const FeatureLists& Lists() const override { return m_Lists; }

    void OnModOff() override;
    void MarkStoredStateStale() override { m_Ownership.MarkFileCaseStale(); }
    void BeforeConfig() override;
    void LoadConfig() override;
    void OnStart() override;
    void Wire() override;
    void EnsureDetours() override;
    std::string_view DetoursText() const override;
    void OnEngineInitialized() override;
    void Unload() override;

    void BeforeLoad() override;
    void OnLoadBegin(const SSceneInitParameters& p_Parameters) override;
    void OnSceneRecorded(ZEntitySceneContext* p_Context, const SSceneInitParameters& p_Parameters) override;
    void ChangeLoad(SSceneInitParameters& p_Parameters) override;
    void BeforeRestart(ZEntitySceneContext* p_Context) override;
    void OnStageEntered(ESceneLoadingStage p_Stage) override;
    void CheckLoadedScene(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) override;
    void OnSceneStarted(ZEntitySceneContext* p_Context) override;
    void OnScenePlaying(ZEntitySceneContext* p_Context) override;
    void BeforeClear() override;
    std::string_view OnFrameFailed() override;

    bool LogsSceneLoads() const override { return true; } // with the scene's bricks
    const char* Icon() const override;
    const char* StageNotReachedText() const override;

    bool HasStatusTab() const override { return true; }
    void DrawStatusTab(const ModOverlaySnapshot& p_Core) override;
    void DrawModOffStatus() override;
    void DrawSettingsNotes() override;
    void DrawNotices() override;
    void DrawWindowTop() override;
    bool WantsNoticeCard() override;
    SettingsMenuExtension* MenuExtension() override { return &m_VariantMenu; }
    void OnMenuSetting(const fr::SettingInfo& p_Info) override;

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

    // The Status tab's randomizer part; written on the game thread, copied by the render thread, both under
    // m_SnapshotMutex. The scene, its Freelancer check and the status line are FreelancerMod's (its own snapshot).
    struct OverlaySnapshot {
        std::string mode;          // what this map gets: dials or nothing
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

    DECLARE_DETOUR_WITH_CONTEXT(RandomizerMod, ZEvergreenCampaignManager*, ZEvergreenCampaignManager_OnGenerate,
                                ZEvergreenCampaignManager* th);
    // Added by EnsureDetours when a feature watches activations.
    DECLARE_DETOUR_WITH_CONTEXT(RandomizerMod, void, ZEntityManager_ActivateEntity, ZEntityManager* th,
                                ZEntityRef* entity, void* a3);
    // Defined in GuardWeapons.cpp.
    DECLARE_DETOUR_WITH_CONTEXT(RandomizerMod, void, ZActorInventoryHandler_StartItemStreamIn,
                                ZActorInventoryHandler* th,
                                TArray<TEntityRef<ZItemRepositoryKeyEntity>>& rInventoryKeys,
                                TEntityRef<ZItemRepositoryKeyEntity>& rWeaponKey,
                                TEntityRef<ZItemRepositoryKeyEntity>& rGrenadeKey);
    // Defined in RandomLoadout.cpp: records the create type of 47's packed gear, which the loadout's items use.
    DECLARE_DETOUR_WITH_CONTEXT(RandomizerMod, ZCharacterSubcontrollerInventory::SCreateItem*,
                                ZCharacterSubcontrollerInventory_CreateItem, ZCharacterSubcontrollerInventory* th,
                                ZRepositoryID& repId, const ZString& sOnlineInstanceId,
                                const TArray<ZRepositoryID>& instanceModifiersToApply,
                                ZCharacterSubcontrollerInventory::ECreateItemType createItemType);
    // Copies the blueprints Diana's briefing finder reads while a map variant's load is armed (BriefingGraphs.h);
    // the game drops them once the factory is built.
    DECLARE_DETOUR_WITH_CONTEXT(RandomizerMod, ZTemplateEntityBlueprintFactory*,
                                ZTemplateEntityBlueprintFactory_ZTemplateEntityBlueprintFactory,
                                ZTemplateEntityBlueprintFactory* th, STemplateEntityBlueprint* pTemplateEntityBlueprint,
                                ZResourcePending& ResourcePending);
    // Defined in VariantPackage.cpp; added only when a full variants' package was installed.
    DECLARE_DETOUR_WITH_CONTEXT(RandomizerMod, void*, IPackageManager_SPartitionInfo_SPartitionInfo,
                                IPackageManager::SPartitionInfo* th, int32_t index, ZString partitionID,
                                IPackageManager::EPartitionType type, int32_t patchLevel);

    // The settings section, as FreelancerMod's.
    static constexpr std::string_view kSettings = FreelancerMod::kSettings;

    // The settings copies from the other mods (randomizer/core/Migration.h). [migration] holds the snapshots (one line
    // per copied setting, its value at the last copy: fr::SnapshotKey for Essentials', fr::SmallSnapshotKey for a small
    // mod's), an earlier release's copied flag until a snapshot replaces it (fr::CopiedFlagKey), and the notice:
    // notice (fr::MigrationNoticeKey), notice_seen and, for a small mod's, notice_mods and notice_off. Read and written
    // only while the Randomizer is on this session.
    static constexpr std::string_view kMigration = "migration";
    // As long as the update card, as the fixed delay a paused Essentials falls back on assumes
    // (fr::UpdateCardDelaySeconds).
    static constexpr double kMigrationCardSeconds = fr::kNoticeCardSeconds;

    // What the session's one job on m_MigrationThread does, as the game thread found the other mods.
    struct StartWork {
        struct Peer {
            fr::Edition edition;
            bool loaded = false;
            std::filesystem::path ini; // its settings file; empty: its DLL's file couldn't be found
        };

        bool essentialsLoaded = false;
        std::filesystem::path essentialsDll; // empty while loaded: its settings aren't copied this start
        std::vector<Peer> smallMods;         // every small mod, loaded or not
        bool starting = false;               // m_GameStart.Starting(): only then are the small mods checked
    };
    // The job's results so far, and the notice they last posted.
    struct StartRun {
        fr::StartResults results;
        fr::MigrationNoticeState posted;
    };
    // Game thread, at the later of OnEngineInitialized and the session's first LoadScene (a mod that loads between the two
    // is found): looks for the other mods and starts the job, once a session. A disabled Randomizer, which sees no
    // LoadScene, comes here at OnEngineInitialized and only notes that Essentials can run.
    void CheckOtherMods();
    // On m_MigrationThread, in order: Essentials' copy (or, not loaded, its uninstall check), then each small mod's.
    // Each is contained, so one that fails doesn't stop the next.
    void RunStartWork(const StartWork& p_Work, const std::stop_token& p_Stop);
    // At start-up, before the config is read, once per install ([migration] footsteps_own_switch): footsteps are turned
    // off for a player whose Random AI difficulty (dials) is off (fr::ShouldTurnFootstepsOff).
    void KeepFootstepsOff();
    // Game thread: [migration]'s notice into m_Notice.
    void LoadMigrationNotice();
    // On m_MigrationThread: reads Essentials' settings file beside p_Dll and copies the values that changed since the
    // last copy (the copied keys, then the notice, then the snapshot). File I/O stays on this thread;
    // m_SettingsMutex is held only by each setting call.
    void CopyEssentials(const std::filesystem::path& p_Dll, StartRun& p_Run, const std::stop_token& p_Stop);
    // On m_MigrationThread: Essentials isn't loaded. Only when its DLL is gone from the mods folder, ForgetEssentials.
    void CheckEssentialsUninstalled(StartRun& p_Run, const std::stop_token& p_Stop);
    // On m_MigrationThread: every Essentials snapshot line is removed from [migration], and the notice when it is
    // Essentials'.
    void ForgetEssentials(StartRun& p_Run);
    // On m_MigrationThread: settings live in one place at a time. While the small mod is off (not loaded, or its Mod
    // enabled off), copies its feature settings that changed since the last copy (the copied keys, then the notice,
    // then the snapshot); while it runs, nothing (an earlier release's flag still seeds the snapshot). Personalized
    // Timers' are copied on or off: it is paused while the Randomizer is on. Its settings file gone: its
    // [migration] lines are removed (fr::SmallCopyLines). Unreadable: the next start tries again.
    void CopySmallMod(const StartWork::Peer& p_Peer, StartRun& p_Run, const std::stop_token& p_Stop);
    // On m_MigrationThread: writes a copy's values, as the Settings tab's changes would be. False: stopped (the mod is
    // unloading) before the last one.
    bool WriteCopied(const std::vector<std::pair<std::string, std::string>>& p_Write, std::string_view p_From,
                     const std::stop_token& p_Stop);
    // On m_MigrationThread, after each step: the notice after the results so far (fr::NextMigrationNotice), into m_Notice
    // and [migration]. A notice this run already posted isn't posted again, so a "Got it" between two steps holds.
    void SettleNotice(StartRun& p_Run);
    // m_NoticeWriteMutex held: p_State written to [migration] (notice_mods, notice_off, notice, notice_seen).
    void WriteMigrationNotice(const fr::MigrationNoticeState& p_State);
    // Game thread: p_Work on m_MigrationThread, m_MigrationBusy while it runs.
    void StartMigrationWork(StartWork p_Work);
    // Stops the migration and waits for it (Unload and the destructor, first).
    void StopMigration();
    fr::MigrationNoticeState ReadMigrationNotice();
    // Render thread: the first safehouse visit's migration card, picked once the migration is done.
    void PickMigrationCard();

    // Every detour this added (Unload and the destructor; each hook once).
    void RemoveDetours();

    // The lists, one event each (the constructor).
    void ListSceneLoads();
    void ListStages();
    void ListClears();
    void ListFrames();
    void ListPins();
    void ListEvents();
    void ListRestores();

    // The list entries that are the mod's own work.
    // LoadScene: the dials' pro.repo values and the seed the rarities load with, before anything reads them.
    void PrepareLoad();
    // The same at a restart; outside a mission, what an earlier mission still has patched is put back.
    void PrepareRestart();
    void LogBricksWhenAllocated(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage);
    void StageMerces(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage);
    void StageSensors(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage);
    // The scene's difficulty values put back and its state forgotten; during a pending load, only what was the cleared
    // scene's.
    void ClearDifficulty(const SceneClear& p_Clear);
    // The live seed and written value checks after playing starts.
    void FrameChecks(double p_Dt);
    void RestoreDifficulty(const char* p_When);

    std::optional<int32_t> ReadPersistedSeed();
    void ResumeClientReqs();
    // Its last part: a campaign offered in an earlier session whose pick is still awaited.
    void ResumeClientReqsPick();
    void PersistSeed(int32_t p_Seed);
    // Whenever the generated or the persisted seed changes.
    void UpdateNextMissionSeed();
    fr::PrestigeMemory ReadPrestigeMemory();
    void SavePrestigeMemory(const fr::PrestigeMemory& p_Memory);
    void LoadPayoutConfig();
    void LoadLootBounds(fr::MoneyKind p_Kind, int32_t p_Min, int32_t p_Max);
    // Clears a never-pick list that leaves too few to pick from (fr::SettingListMustClear), p_Ids and the ini both,
    // so the player excludes again from a full list. The caller updates the Settings tab: a config load republishes
    // it, ReloadClientReqs writes the cleared list to it.
    void ClearTooLongExclude(std::string_view p_Key, std::string_view p_Saved, std::set<int32_t>& p_Ids,
                             const std::set<int32_t>* p_PrestigeExclude = nullptr);
    void LoadClientReqsConfig();
    // Game thread: reads the common objectives settings again if one changed in the menu since the last time (true).
    bool ReloadClientReqs() noexcept;
    void LoadWeaponRarityConfig();
    void LoadDoorLocksConfig();
    void LoadRandomLoadoutConfig();
    void LoadGearSlotsConfig();
    void LoadPrestigeShuffleConfig();
    void LoadTimedRandomConfig();
    void LoadSensesConfig(); // footsteps and sensor dials
    // The campaign seed of this scene: the mission's resolved seed, else
    // generated > persisted (the safehouse's newest, maybe unpicked,
    // campaign, or the held one once it continues); empty when unknown. The prestige shuffle draws from it.
    std::optional<int32_t> SafehouseSeed();
    // The seed of the campaign the safehouse shows, from its generation on: the payout seed paired with
    // generated > persisted (the live seed entity reads 0 at scene start). The payouts there and the gear slots draw
    // from it. p_Persisted: ReadPersistedSeed's.
    fr::SeedResolution SafehousePayoutSeed(std::optional<int32_t> p_Persisted);
    // Game thread: the campaign's number of gear slots (random_gear_slots) to the shared feature that holds it, or
    // none while no seed is known. Does nothing while random_gear_slots is off. At the safehouse's scene start and
    // whenever the campaign followed changes; never from LoadConfig, which runs before the campaign's state is loaded.
    // p_Why, for the log: a string literal.
    void UpdateGearSlots(const char* p_Why);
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
    // randomizer/core/PayoutSeed.h), which the objectives' repair plans from too: loaded
    // at init, changed at a generation, at a pick, at a mission's live read
    // and when the held campaign continues.
    void LoadPayoutCampaign();
    // Keeps p_Campaign in memory and in the ini (logged) when it is new.
    void SetPayoutCampaign(const fr::PayoutCampaign& p_Campaign, const char* p_When);

    // The started campaign, held while the mod follows a newer one that was
    // not started (randomizer/core/HeldCampaign.h; [campaign] started_seed and held).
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

    // eLoading_SceneStarted: the walk that finds the scene's difficulty entities, its seed, and the fallback writes.
    void StartScene(ZEntitySceneContext* p_Context);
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
    // The footsteps' pro.repo writes (FootstepRepo), whatever dials says: in a Freelancer mission, once per load, with
    // the mission's resolved seed. At eLoading_AssetsLoaded, after every restore of the load; when that failed, once
    // more at scene start.
    void ApplyFootsteps(const char* p_When);
    // The Status tab's count of this mission's pro.repo entries, the dials' and the footsteps'.
    void PublishRepoSummary();
    void CheckEntities(const std::vector<FoundParam>& p_Found);
    void RestorePatches(const TArray<SBrickAllocationInfo>* p_Bricks, const char* p_When);
    void RestoreEntityPatches(const TArray<SBrickAllocationInfo>* p_Bricks);
    void RestoreRepoPatches();

    void ResetMapState();
    // What this mission wrote to a difficulty parameter, for the effective-value lines.
    std::string WrittenText(int32_t p_Param) const;
    std::vector<fr::DialEntry> DialEntries() const; // this mission's writes: pro.repo entries, then entities
    std::vector<const RepoWrite*>
    RepoWrites() const; // this mission's pro.repo entries: the dials', then the footsteps'
    void PublishRows();
    void PublishSensors(); // the sensor dials' summary and rows
    // Render thread: the Status tab's Random values section (the AI values table).
    void DrawStatusDials(const OverlaySnapshot& p_Snapshot);

    template <class F>
    void UpdateSnapshot(F&& p_Update) {
        std::lock_guard s_Lock(m_SnapshotMutex);
        p_Update(m_Snapshot);
    }

    FreelancerMod& m_Core;
    ProRepository& m_Repo; // FreelancerMod's
    // Before every feature that reaches into it, so destroyed after them.
    QolFeatures m_Qol;
    ItemOwnership& m_Ownership; // m_Qol's

    fr::RandomizerConfig m_RandomizerConfig; // the Randomizer's own settings
    std::optional<int32_t> m_GeneratedSeed;  // OnGenerate's seed, until the campaign's own seed is adopted
    // Generated > persisted, 0 when unknown: for the timed objectives, whose contract may be fetched on another thread.
    std::atomic<int32_t> m_NextMissionSeed {0};
    std::optional<fr::SeedAlias> m_SeedAlias; // the generated seed -> the adopted campaign seed (this session)
    fr::RarityCampaign m_Rarity;              // the picked campaign: the rarities' seed and its missions' live seed
    fr::PayoutCampaign m_PayoutCampaign;      // the last paired campaign: the payouts' seed and its missions' live seed
    std::optional<int32_t> m_StartedSeed;     // the mission seed of the last campaign a mission ran in (started_seed)
    std::optional<fr::HeldCampaign> m_Held;   // that campaign, while the mod follows a newer one (held)
    bool m_GeneratedThisVisit = false;        // a campaign was generated since the last scene clear
    HeldCheckTimer m_HeldCheck;

    // Per map.
    std::optional<int32_t> m_SceneRaritySeed; // the rarity seed this scene loaded with; its restarts keep it
    bool m_SceneStartedHandled = false;
    std::vector<Applied> m_Applied;                // entity writes: the scene-start fallback
    std::vector<RepoWrite> m_RepoWrites;           // the dials' pro.repo entries written for this mission
    std::set<std::string> m_HiddenRows;            // PublishRows' log lines for rows left out of the table
    bool m_RepoApplied = false;                    // the dials' part of pro.repo was written for this load (before
                                                   // the scene loaded), or dials are off
    bool m_FootstepsApplied = false;               // m_Footsteps wrote this load's footsteps (or they are off)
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

    // Values the dials changed and have not restored: entities keyed by
    // (pointer, 0), pro.repo entries by (GUID high, GUID low). Restored on
    // ClearScene of the patched mission, before a new scene is patched, at a
    // non-mission scene start and on mod unload; a
    // value still holding what was written is rolled from its original (no stacking).
    fr::PatchBook m_EntityPatches;
    fr::PatchBook m_RepoPatches;
    std::string m_PatchedScene;
    // The footsteps' pro.repo values, with their own originals: restored at every scene clear, first in LoadScene, at a
    // non-mission scene start and on mod unload.
    FootstepRepo m_Footsteps {m_Repo};

    GuardWeapons m_GuardWeapons {m_Repo}; // guard weapon swap (guard_weapons)
    VariantPackage m_VariantPackage;      // the full variants' packages and checks
    Variants m_Variants;                  // official map variants (variants)
    MercesPayouts m_Merces;               // payout table: random scale (payouts)
    SafeSpotLog m_SafeSpots;              // where each safe can appear and which one did (log_safe_spots)
    CrateGuns m_CrateGuns {m_Repo};       // crate guns: seeded gun crates (crate_guns)
    CrateLamps m_CrateLamps;              // supply crate lamps dimmed on night map variants
    MoneyItems m_MoneyItems;              // each money item's and the vault rack's seeded amount (loot_amounts)
    CashGainLog m_CashGains;              // each rise of 47's merces in a mission (logging only)
    TargetPoolSwap m_TargetPool;          // target pool shuffle (target_pool)
    EnforcerShuffle m_Enforcers;          // enforcer shuffle (enforcers)
    DoorLockShuffle m_DoorLocks;          // door lock shuffle (door_locks)
    ClientReqShuffle m_ClientReqs;        // client requirements shuffle (client_reqs)
    std::atomic<bool> m_ClientReqsChanged {false}; // one of its settings was written in the menu (render thread)
    WeaponRarityShuffle m_WeaponRarity {m_Repo};   // firearm rarity shuffle (weapon_rarity)
    // After QolFeatures' m_Ownership, whose callbacks it registers.
    // random loadout (random_loadout) and its deliveries
    RandomLoadout m_Loadout {m_Repo, m_Ownership, m_Qol.m_FreeItems, m_Qol.m_GearReturn};
    InvestigationFeatures
        m_Investigations; // heard footsteps investigated, backup guards (footsteps_investigate, backup_guard)
    BackupNoticeShow m_BackupNotice; // render thread: backup_guard_notice's messages
    PrestigeShuffle m_Prestige;      // prestige card shuffle (prestige_shuffle)
    RolesProbe m_RolesProbe;         // NPC movement recorder for the mover table (probe_roles; logging only)
    // The mission's picked targets and their going down (always logged; reads the target pool's book, names kill items
    // through m_Ownership).
    TargetWatch m_TargetWatch {m_TargetPool, [this](const fr::Guid& p_Id) { return m_Ownership.NpcItemName(p_Id); }};
    // The timed prestige objectives' limits, and the won missions' times (timed_*).
    TimedObjectives m_Timed {m_Core, [this] { return m_Ownership.LiveOptinObjective(); }};
    EffectiveValues m_Effective;          // the effective-value check, probe C (probe_effective_values)
    SupplierWalk m_SupplierWalk {m_Repo}; // the supplier's options and selectors, for the steering
    StockSteer m_StockSteer;              // supplier steering and force pick (supplier_steer, supplier_force_pick)
    SensorDials m_Sensors;                // guard senses: the professional shared sensor's dials (sensor_dials)
    // Blend starts, the blend start probe (probe_blend_start) and the spawn probe (probe_hero_spawn): 47's state bits,
    // items and briefcase through the loadout's reads; the packed items' hand-out, which its entry signal waits for;
    // whether a briefcase is expected, before the spawn.
    BlendStart m_BlendStart {[this](std::optional<uint64_t>* p_Mask) { return m_Loadout.BlendHeroState(p_Mask); },
                             [this] { return m_Loadout.ProbeInventory(); },
                             [this] { return m_Loadout.BlendBriefcase(); }, [this] { return m_Loadout.BlendHandout(); },
                             [this] { return m_Loadout.BlendBriefcaseExpected(); }};

    std::mutex m_SnapshotMutex;
    OverlaySnapshot m_Snapshot;

    bool m_ExtremeFirst = true; // render thread only: sort the dial rows wildest first
    // Render thread only: a Deck tap reaches ImGui as two clicks.
    fr::Debounce m_ExtremeFirstDebounce {fr::kTapDebounceSeconds};
    fr::Debounce m_RearmDebounce {fr::kTapDebounceSeconds}; // Settings: "Try Landslide again" (a full variant's rearm)

    VariantSettingsMenu m_VariantMenu; // the Settings tab's map variant parts (its extension)
    bool m_MercesConfigured = false;   // m_Merces.Configure ran once: a reload configures it again, even off
    // The detours added (game thread): OnStart's, the partition info's and ActivateEntity's.
    bool m_Detoured = false;
    bool m_HookedPartition = false;
    bool m_HookedActivate = false;

    // The Randomizer is on this session (OnStart): only then is [migration] read and its notice drawn.
    // Any thread.
    std::atomic<bool> m_SessionOn = false;
    // The Randomizer is off this session and Freelancer Essentials is loaded, so Essentials can run (the Status tab
    // says how to switch). Any thread.
    std::atomic<bool> m_EssentialsCanRun = false;
    // The migration (game thread): whether the game is starting (a LoadScene before OnEngineInitialized, or no scene
    // loaded at OnEngineInitialized), and the session's job was started.
    fr::GameStartWatch m_GameStart;
    bool m_MigrationStarted = false;
    std::atomic<bool> m_MigrationBusy = false; // m_MigrationThread is running
    // The notice: written at start-up and by m_MigrationThread, read by the overlay, "Got it" on the render thread.
    // m_NoticeMutex guards m_Notice and is never held over a file write (the overlay takes it each frame).
    // m_NoticeWriteMutex, taken first, spans a change to m_Notice and its write to [migration], so both agree.
    std::mutex m_NoticeWriteMutex;
    std::mutex m_NoticeMutex;
    fr::MigrationNoticeState m_Notice;
    // Render thread only: the first safehouse visit's card, once picked, and the "Got it" button.
    fr::ScreenNotice m_MigrationCard {kMigrationCardSeconds};
    bool m_MigrationCardPicked = false;
    fr::Debounce m_GotItDebounce {fr::kTapDebounceSeconds};

    FeatureSteps m_Steps;
    FeatureLists m_Lists; // filled by the constructor

    // Last, so it is joined (StopMigration, first in the destructor) before the members it uses are destroyed.
    std::jthread m_MigrationThread;
};

namespace fr {

// Defined in src/editions/Randomizer.cpp: what the Randomizer's FrRandomizerActive export answers (whether it runs
// its features this session; true until its Init has read enabled, false once unloaded). Freelancer Essentials
// asks it (FindPeer).
void SetRandomizerActive(bool p_Active);
// Defined in src/editions/Randomizer.cpp: what the FrRandomizerCardsDone export answers. RandomizerMod::DrawNotices
// sets it each frame.
void SetRandomizerCardsDone(bool p_Done);

} // namespace fr
