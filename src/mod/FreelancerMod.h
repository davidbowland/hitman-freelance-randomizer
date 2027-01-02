#pragma once

#include "BugReport.h"
#include "Config.h"
#include "Debounce.h"
#include "Edition.h"
#include "Mod.h"
#include "ModOverlaySnapshot.h"
#include "PeerCheck.h"
#include "Repository.h"
#include "ScreenNotice.h"
#include "SettingsMenu.h"
#include "ModSettings.h"
#include "TouchScroll.h"
#include "Update.h"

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
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

class ZAchievementManagerSimple;
class ZDynamicObject;
class ZEntityManager;

class FreelancerMod : public IPluginInterface {
public:
    ~FreelancerMod() override;

    void Init() override;
    void OnEngineInitialized() override;
    void OnDrawMenu() override;
    void OnDrawUI(bool p_HasFocus) override;

    // What the overlay shows of the scene; written on the game thread, copied by the render thread, both under
    // m_SnapshotMutex. The mod keeps its own Status tab values.
    using OverlaySnapshot = ModOverlaySnapshot;

    // The ini's sections: the Settings tab's keys, and the updater's own state (not player choices).
    static constexpr std::string_view kSettings = "settings";
    static constexpr std::string_view kUpdates = "updates";

    // What the mod (Mod.h) reaches; each on the thread its caller's detour runs on.
    ProRepository& Repo() { return m_Repo; }
    const fr::Config& Config() const { return m_Config; }

    // A Settings tab key's value; a missing key gets its default written. The numbers are within their row's range: one
    // outside it becomes the nearest end, and text that isn't a number the default, both saved to the ini and logged.
    bool LoadBool(std::string_view p_Key, bool p_Default);
    double LoadDouble(std::string_view p_Key, double p_Default);
    // A share or chance: the ini holds a percent (33), the result is the fraction (0.33).
    double LoadPercent(std::string_view p_Key, double p_DefaultFraction);
    // Rounded to the nearest whole number; the rounding isn't saved.
    int32_t LoadInt(std::string_view p_Key, int32_t p_Default);
    // A key that is not in the Settings tab (set by hand in the ini): its value,
    // or p_Default when the ini has none. Never written.
    double ReadIniOnlyDouble(std::string_view p_Key, double p_Default);
    // An existing key's number, or p_Default when it is not one (logged).
    double SettingDouble(std::string_view p_Key, double p_Default);
    // Called by every Load*: a key the built mod has no settings row for is logged as an error, and a default that
    // differs from the row's is logged.
    void CheckRowDefault(std::string_view p_Key, std::string_view p_Default);
    // The log file's switches (log_<topic>) into the mod's topics (fr::LoadLogTopics). The mod reads them where its
    // config lines want them.
    void LoadLogSwitches();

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
    void RemoveSetting(const ZString& p_Section, const ZString& p_Name);

    // Render thread: the ini's text per key as the Settings tab shows it now, before the mod reads it again.
    std::map<std::string, std::string> MenuValues() { return m_SettingsMenu.Values(); }
    // Holds off the Settings tab's writes while several keys are read together.
    [[nodiscard]] std::unique_lock<std::recursive_mutex> LockSettings() { return std::unique_lock(m_SettingsMutex); }
    // Game thread: a syndicate was chosen with the settings that wait for one (SettingApplies::NextSyndicate).
    void OnSyndicateChosen() { m_SettingsMenu.SyndicateChosen(); }

    // Game thread (Mod::EnsureDetours): adds SignalInputPin once, logged as "detour added for <p_For>".
    void EnsureInputPin(std::string_view p_For);
    // The same for ZEntityManager_ActivateEntity.
    void EnsureActivateEntity(std::string_view p_For);

    template <class F>
    void UpdateSnapshot(F&& p_Update) {
        std::lock_guard s_Lock(m_SnapshotMutex);
        p_Update(m_Snapshot);
    }

    // Game thread. The scene LoadScene (or a restart) recorded: its path, its type and whether it is a Freelancer
    // mission. They survive ClearScene (which the engine may run for the old scene after LoadScene).
    const std::string& Scene() const { return m_Scene; }
    const std::string& Type() const { return m_Type; }
    bool IsMission() const { return m_IsMission; }
    // Game thread: the scene start found the context loading another scene than the one recorded (a load that
    // bypassed LoadScene): that one is recorded.
    void SetScene(std::string p_Scene, std::string p_Type);
    // Game thread: between LoadScene (or a restart's mission load) and its scene start.
    bool LoadPending() const { return m_LoadPending; }

    // The last loading stage seen, named (PinHooks.cpp).
    std::string StageLabel() const;

    // Render thread: a drag that started in the overlay window scrolls it.
    bool WindowDragging() const { return m_Window.Dragging(); }

    // The ini came from an earlier install. Decided once, in Init, before any setting is read or written.
    bool ExistingInstall() const { return m_ExistingInstall; }

    // Any thread: a scene the session's notice cards may show in is playing (fr::IsUpdateCardScene): the Freelancer
    // safehouse; in Backup Investigations and Loud Footsteps instead, the main menu or a mission the mod runs in.
    bool CardScenePlaying() const { return m_CardScenePlaying.load(); }
    // Game thread, at start-up: another mod shows the update card this session (Freelancer Essentials beside a
    // Randomizer whose enabled is off), so this one shows none.
    void SuppressUpdateCard() { m_SuppressUpdateCard.store(true); }
    // Render thread, after this frame's CheckUpdateNotice: the update card's part of p_Cards (picked, waiting, on
    // screen), for the Randomizer's FrRandomizerCardsDone.
    void UpdateCardState(fr::SessionCards& p_Cards);
    // Any thread (the Randomizer's migration worker, and its reload of the common objectives settings): writes p_Text
    // to p_Key under [settings] from outside the Settings tab, handled as the tab's own change would be, except that
    // update_channel = stable never asks to go back to Stable. The tab shows it at once (SettingsMenu::Written),
    // marked as waiting for what its applies says (mostly the next scene load, which reads the ini again, adds any
    // detours and republishes the tab).
    // An updater key (check_for_updates, auto_update, update_channel) isn't marked: the render thread acts on it at
    // its next frame (ApplyQueuedUpdateKeys). Held under m_SettingsMutex throughout, so a reload either reads the
    // new text or comes before the mark that makes the next scene load read it.
    void WriteSettingOutsideTab(std::string_view p_Key, std::string_view p_Text);

private:
    DECLARE_PLUGIN_DETOUR(FreelancerMod, bool, ZEntitySceneContext_LoadScene, ZEntitySceneContext* th,
                          SSceneInitParameters& parameters);
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void, ZEntitySceneContext_SetLoadingStage, ZEntitySceneContext* th,
                          ESceneLoadingStage stage);
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void, ZEntitySceneContext_ClearScene, ZEntitySceneContext* th,
                          bool bFullyUnloadScene);
    DECLARE_PLUGIN_DETOUR(FreelancerMod, bool, SignalOutputPin, ZEntityRef entity, uint32_t pinId,
                          const ZObjectRef& data);
    // Defined in PinHooks.cpp; added by EnsureInputPin when a feature needs input pins.
    DECLARE_PLUGIN_DETOUR(FreelancerMod, bool, SignalInputPin, ZEntityRef entity, uint32_t pinId,
                          const ZObjectRef& data);
    // Defined in PinHooks.cpp; added by EnsureActivateEntity when a feature watches activations.
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void, ZEntityManager_ActivateEntity, ZEntityManager* th, ZEntityRef* entity,
                          void* a3);
    // Always added: hands the game's events to the features that watch them.
    DECLARE_PLUGIN_DETOUR(FreelancerMod, void, ZAchievementManagerSimple_OnEventSent, ZAchievementManagerSimple* th,
                          uint32_t eventIndex, const ZDynamicObject& event);

    void OnFrameUpdate(const SGameUpdateEvent& p_UpdateEvent);

    // Runs the load or the restart list.
    static void RunLoadList(const std::vector<Feature*>& p_List, const SceneLoad& p_Load);
    // Game thread: the recorded scene is a mission the bug report's markers bracket: a Freelancer mission or, in a mod
    // that runs outside Freelancer, any mission type one can run in (fr::MissionKind).
    bool MarksMission() const;
    // Game thread: the bug report's markers, always written: the recorded scene's start, and the end of the one open
    // (nothing when none is).
    void StartMissionMarker();
    void EndMissionMarker();
    // What the log's scene lines call a scene: whether it is a Freelancer mission or, in a mod that runs outside
    // Freelancer, its mission kind.
    std::string SceneKindText(std::string_view p_Type, std::string_view p_Scene) const;
    // "<icon> Freelancer Randomizer": the SDK menu button and the window title.
    const char* WindowTitle() const;

    // Init, after enabled is read and before any other setting is written: the settings new to this player, to the
    // menu (SettingsMenu::SetNew). Those an update added are saved first, so they stay listed until the New tab was
    // shown. With the mod off, only the saved ones.
    void InitNewSettings();
    // Init, after the first LoadConfig: logs an error naming the settings the ini still lacks. InitNewSettings takes a
    // missing key for a new setting, so LoadConfig must save every default.
    void CheckDefaultsWritten();
    void LoadConfig();
    // update_channel, written as stable when absent; an unknown value is logged and read as Stable. Both the
    // mod-off start-up and LoadConfig read it.
    fr::UpdateChannel LoadUpdateChannel();
    // A setting changed in the menu: the whole ini is read again (LoadConfig),
    // missing hooks are added, and the menu gets the values read. Called on the
    // game thread at a scene load (LoadScene, or a restart's assets loaded).
    void ReloadConfigIfChanged(const char* p_When);
    // The ini's text of every settings row of the mod, to the Settings tab.
    void PublishSettings();
    // The Settings tab's writer (render thread).
    void WriteMenuSetting(const fr::SettingInfo& p_Info, const std::string& p_Text);
    // Render thread: an updater key's new text acted on (ApplyUpdateSetting or ApplyUpdateChannel); nothing for any
    // other key. p_Picked: the player changed it in the mod's window (WriteMenuSetting), rather than the mod itself.
    void ApplyUpdateKey(const fr::SettingInfo& p_Info, std::string_view p_Text, bool p_Picked);
    // Render thread, each frame: the updater keys WriteSettingOutsideTab queued, acted on in order.
    void ApplyQueuedUpdateKeys();

    // Render thread: the IOI disclaimer, with a divider under it (the Status tab's top, or the Settings tab's
    // without one).
    void DrawDisclaimer();
    // Render thread: how to turn the mod back on (enabled off).
    void DrawModOffNote();
    // Render thread: at the top of a pane, for a mod without a Status tab: the mod-off note, or the late-start problem
    // the Status tab would show. Nothing when neither holds.
    void DrawStateNotes(const OverlaySnapshot& p_Snapshot);
    // Render thread: the New tab. The first time it shows the list, the ini's is emptied: the next start has none, this
    // session keeps it. Got it empties both and goes to the Settings tab.
    void DrawNewPane(const OverlaySnapshot& p_Snapshot);
    // Render thread: how many new settings the window has a New tab for (none while paused, when it has no tabs).
    size_t NewSettingsShown() const { return m_Paused.load() ? 0 : m_SettingsMenu.NewCount(); }

    // Asks the mod whether it runs or is paused (Mod::CheckActive) and carries the answer out: at OnEngineInitialized
    // and, when enabled, at the start of every LoadScene, before any of its work. Game thread.
    void CheckActive(fr::PeerCheck p_Check);
    // Render thread: the paused window below the update box: the mod's note, the update switches, then the bug report
    // (no tabs).
    void DrawPausedPane(const OverlaySnapshot& p_Snapshot);

    // The updater (UpdateGlue.cpp and UpdateUi.cpp; Update.h has the rest). The [updates] key holding the
    // version the player last saw a notice for.
    static constexpr std::string_view kLastVersionKey = "last_version";
    // For testing the updater (README.md), an [updates] key the mod never writes: the version the update check
    // compares the channel's release against, in place of this build's ("1.0.0" is offered 1.1.0).
    static constexpr std::string_view kTestVersionKey = "test_current_version";
    // The [updates] key holding m_GoBackToStable, written only when it changes (SaveGoBack).
    static constexpr std::string_view kGoBackKey = "go_back_to_stable";
    // The [updates] key holding the settings new to the player until the New tab was shown (fr::NewSettingsText).
    static constexpr std::string_view kNewSettingsKey = "new_settings";
    static constexpr double kUpdateNoticeSeconds = fr::kNoticeCardSeconds;
    struct UpdateShared {
        fr::UpdateStatus status = fr::UpdateStatus::Off;
        std::optional<fr::UpdateManifest> release;                    // the channel's release, once checked
        fr::UpdateChannel releaseChannel = fr::UpdateChannel::Stable; // the channel release came from
        std::string error;                                            // InstallFailed: what to tell the player
        bool dllMissing = false; // InstallFailed: the DLL couldn't be put back, so error says how to; no retry
    };
    // Init (enabled or not): the versions, the last update's leftovers, and [updates] last_version and
    // go_back_to_stable. p_ExistingInstall: the ini had the mod's settings before this start.
    void InitUpdates(bool p_ExistingInstall, bool p_CheckForUpdates, bool p_AutoUpdate, fr::UpdateChannel p_Channel);
    // After InitUpdates: the start-up check when check_for_updates is on, else the "not checking" line.
    void BeginUpdateChecks();
    // The destructor, first: stops the check or download and waits for it.
    void StopUpdates();
    // Runs the check (p_Install false) or the install on m_UpdateThread, unless one is running; false when one is.
    // Nothing on that thread may read or write a setting: the SDK holds its loader mutex while it unloads the mod,
    // whose destructor waits for the thread, and the SDK's setting calls take the same mutex.
    bool StartUpdateWork(bool p_Install);
    // Returns the channel it checked. Installs the release itself when auto_update is on or the player asked to go back
    // to it.
    fr::UpdateChannel RunUpdateCheck(const std::stop_token& p_Stop);
    void RunUpdateInstall(const std::stop_token& p_Stop);
    void SetUpdateStatus(fr::UpdateStatus p_Status, std::string p_Error = {}, bool p_DllMissing = false);
    // A copy of m_Update (any thread).
    UpdateShared ReadUpdate();
    // check_for_updates or auto_update changed (render thread): turning one on acts at once.
    void ApplyUpdateSetting(std::string_view p_Key, bool p_On);
    // update_channel changed (render thread): with check_for_updates on, the channel's release is checked again at once
    // unless a download, a restart prompt or a "rename the DLL back" error is showing. Stable picked by the player
    // (p_Picked) while on Beta asks to go back to the stable release; Beta always cancels that.
    void ApplyUpdateChannel(fr::UpdateChannel p_Channel, bool p_Picked);
    // Render thread, each frame: writes m_GoBackToStable to the ini when it differs from the value last read or saved.
    // A failed write is logged, and not tried again until the value changes.
    void SaveGoBack();
    // The checked release is older than the version the check compares with: only a player who asked to go back to
    // Stable is shown one.
    bool ReleaseIsOlder(const UpdateShared& p_Update) const;
    static std::string ReleaseUrl(const fr::Version& p_Version);
    // Opens p_Url (ASCII) in the browser; a failure is logged as "<p_Tag>: couldn't open <p_What> (error N)", never
    // with p_Url itself (the bug form's link carries the player's description).
    static void OpenUrl(std::string_view p_Tag, std::string_view p_What, const std::string& p_Url);
    // Render thread: picks the session's notice in the first scene the cards show in, draws it, and draws the window's
    // update box.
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
        fr::MissionKind missionKind = fr::MissionKind::None;
        std::map<std::string, std::string, std::less<>> settings; // the ini's text per Settings tab key
        std::string usernameLeaf;                                 // %USERNAME%
    };
    // One "When it happened" choice as the tab shows it.
    struct ReportRow {
        fr::RangeAvailability availability;
        std::string span;
    };
    static ReportClock ReportNow();
    // LoadInt's and LoadDouble's number for a key the ini has. p_Default: only for a key with no row, whose number has
    // no range and is never written.
    double LoadNumber(std::string_view p_Key, double p_Default);
    // The ini's text per settings row of the mod (a missing key: its default), under m_SettingsMutex.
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

private:
    fr::Config m_Config;
    bool m_FrameUpdateRegistered = false;

    // Every detour and the frame update pass straight through while false: set at Init (Mod::StartState), then by
    // CheckActive. Any thread.
    std::atomic<bool> m_Active = false;
    // The mod is paused beside another one (the window shows why). Any thread.
    std::atomic<bool> m_Paused = false;
    bool m_SawLoadScene = false; // game thread: the first LoadScene's CheckActive went by (OnEngineInitialized's check
                                 // then plans as a later one: fr::EngineInitializedCheck)

    // Per map. m_Scene/m_Type/m_IsMission come from LoadScene and survive
    // ClearScene (which the engine may run for the old scene after LoadScene).
    std::string m_Scene;
    std::string m_Type;
    bool m_IsMission = false;
    bool m_LoadPending = false;        // between LoadScene and scene start
    bool m_ClearedWithoutLoad = false; // a scene was cleared and no LoadScene followed yet (a restart, so far)

    ProRepository m_Repo;

    // Read on any thread by the pin hook.
    std::atomic<int> m_Stage {-1}; // last ESceneLoadingStage seen, -1 before any

    bool m_SawLoadingStage = false;
    int m_LoadScenesWithoutStage = 0;
    bool m_WarnedStageNotReached = false;

    std::mutex m_SnapshotMutex;
    OverlaySnapshot m_Snapshot;

    // The overlay's tabs (New only while there are new settings, Status only in a mod that has one).
    enum class OverlayPane : uint8_t { New, Status, Settings, Report };

    bool m_ShowWindow = false; // render thread only
    // Render thread only: the tab shown. It opens on New while there are new settings, otherwise on Status, or Settings
    // in a mod without a Status tab.
    OverlayPane m_Pane = OverlayPane::Status;
    // Render thread only: the window was drawn this session, so m_Pane's start is decided.
    bool m_WindowDrawn = false;
    // Render thread only: the New tab was shown this session, and its list removed from the ini (or that failed).
    bool m_NewSeenSaved = false;
    TouchScroll m_Window; // render thread only: the overlay window (drag to scroll)
    // Render thread only: a Deck tap reaches ImGui as two clicks.
    fr::Debounce m_MenuButtonDebounce {fr::kTapDebounceSeconds};

    // Held around every SDK settings call, and across a whole reload.
    std::recursive_mutex m_SettingsMutex;
    SettingsMenu m_SettingsMenu;
    bool m_HookedInputPin = false; // EnsureInputPin (game thread)
    bool m_HookedActivate = false; // EnsureActivateEntity (game thread)

    // The updater. check_for_updates, auto_update and update_channel: read at start, changed by the Settings tab or
    // WriteSettingOutsideTab.
    std::atomic<bool> m_CheckForUpdates = true;
    std::atomic<bool> m_AutoUpdate = false;
    std::atomic<fr::UpdateChannel> m_UpdateChannel = fr::UpdateChannel::Stable;
    // The player picked Stable while on Beta, and that isn't settled yet: the next check of the Stable channel installs
    // its release even when it's older. Any thread changes it; the render thread saves it (SaveGoBack).
    std::atomic<bool> m_GoBackToStable = false;
    bool m_SavedGoBack = false; // render thread, after InitUpdates: go_back_to_stable as last read or saved
    // Init: [settings] had enabled, which every released build writes at its first start.
    bool m_ExistingInstall = false;
    // A scene the notice cards show in (CardScenePlaying) is playing: set at its eLoading_ScenePlaying (game
    // thread), cleared at the next LoadScene or ClearScene; read by CheckUpdateNotice.
    std::atomic<bool> m_CardScenePlaying = false;
    // Game thread: a paused mod's last LoadScene was the Freelancer safehouse's, so its eLoading_ScenePlaying sets
    // m_CardScenePlaying (the paused detours do nothing else).
    bool m_PausedCardScene = false;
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
    // Render thread only: the session's notice, once picked in a scene the cards show in, and the update box's buttons.
    fr::ScreenNotice m_UpdateNotice {kUpdateNoticeSeconds};
    bool m_UpdateNoticePicked = false;
    // A picked card that waits for another mod's to go (fr::UpdateCardDelaySeconds, fr::UpdateCardWait).
    std::optional<fr::UpdateCardWait> m_UpdateNoticeWait;
    fr::UpdateNotice m_UpdateNoticeKind = fr::UpdateNotice::None;
    std::string m_UpdateNoticeVersion;
    fr::Debounce m_UpdateDebounce {fr::kTapDebounceSeconds};
    // SuppressUpdateCard: no update card this session.
    std::atomic<bool> m_SuppressUpdateCard = false;
    // WriteSettingOutsideTab's updater keys (key, text), for the render thread (ApplyQueuedUpdateKeys).
    std::mutex m_WrittenUpdateMutex;
    std::vector<std::pair<std::string, std::string>> m_WrittenUpdateKeys;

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

    // The mod's features: made after the members they reach, so destroyed before them; ~FreelancerMod unloads it first.
    std::unique_ptr<Mod> m_Mod = MakeMod(*this);
    size_t m_DroppedEntries = 0; // from m_Lists: logged at Init
    // The mod's lists, cleaned (CleanLists), before Init adds a detour, and never changed: any thread runs them without
    // a lock.
    const FeatureLists m_Lists = [this] {
        FeatureLists s_Lists = m_Mod->Lists();
        m_DroppedEntries = CleanLists(s_Lists);
        return s_Lists;
    }();

    // Last, so they are joined (~FreelancerMod stops them first) before the members they use are destroyed.
    std::jthread m_ReportScanThread;
    std::jthread m_ReportThread;
    std::jthread m_UpdateThread;
};

DECLARE_ZHM_PLUGIN(FreelancerMod)
