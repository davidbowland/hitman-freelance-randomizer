#include "FreelancerMod.h"
#include "EventText.h"

#include "Edition.h"
#include "EditionPeers.h"
#include "Guard.h"
#include "FeatureRun.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "OverlayCallout.h"
#include "PathText.h"
#include "Scene.h"
#include "SceneOf.h"
#include "ModSettings.h"
#include "NewSettings.h"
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

} // namespace

FreelancerMod::~FreelancerMod() {
    // First, as the SDK did for the plugin's own detours before this: the mod's go before anything is restored.
    m_Mod->Unload();

    // The bug report's and the updater's threads use the members below.
    StopBugReport();
    StopUpdates();

    if (m_FrameUpdateRegistered) {
        const ZMemberDelegate<FreelancerMod, void(const SGameUpdateEvent&)> s_Delegate(this,
                                                                                       &FreelancerMod::OnFrameUpdate);
        Globals::GameLoopManager->UnregisterFrameUpdate(s_Delegate, 1, EUpdateMode::eUpdatePlayMode);
    }

    // Unloaded at runtime (from the SDK's mod list): put back every value still patched.
    fr::RunAll<Feature>(m_Lists.restore, [](Feature& p_Feature) { p_Feature.Restore("mod unload"); });
}

void FreelancerMod::Init() {
    InitModLog(Built().modName);
    const ActiveState s_Start = m_Mod->StartState();
    m_Active.store(s_Start.active);
    m_Paused.store(s_Start.paused);

    if (m_DroppedEntries > 0)
        LogError("feature lists: {} null or repeated entries dropped (fix the mod's lists)", m_DroppedEntries);

    m_SettingsMenu.SetExtension(m_Mod->MenuExtension());
    m_SettingsMenu.SetWriter(
        [this](const fr::SettingInfo& p_Info, const std::string& p_Text) { WriteMenuSetting(p_Info, p_Text); });

    try {
        // Before any setting is read (reading one writes its default): whether this ini comes from an earlier
        // install, for the updater's "updated to" notice and the mod. Every released build wrote enabled at its
        // first start.
        m_ExistingInstall = HasSetting(kSettings, "enabled");
        m_Config.enabled = LoadBool("enabled", true);
        InitNewSettings();

        if (!m_Config.enabled) {
            // The updater runs while the mod is off, so a player who turned off a broken version still gets the fix.
            m_Config.checkForUpdates = LoadBool("check_for_updates", true);
            m_Config.autoUpdate = LoadBool("auto_update", false);
            m_Config.updateChannel = LoadUpdateChannel();

            m_Mod->OnModOff();

            Log("{} {} loaded (SDK {}): disabled; no hooks added (to enable, set enabled = true under [settings] in {} "
                "and restart the game)",
                Built().modName, kVersion, ZHMMODSDK_VER, SettingsFile());
            m_Mod->MarkStoredStateStale();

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

        m_Mod->BeforeConfig();
        LoadConfig();
        CheckDefaultsWritten();
        // Every mod's checks begin here, whether or not another mod pauses it.
        // Contained: an updater failure must not skip the detours below. Turning check_for_updates on in the menu
        // still starts a check after one.
        Contained("updates", "the start-up", [&] {
            InitUpdates(m_ExistingInstall, m_Config.checkForUpdates, m_Config.autoUpdate, m_Config.updateChannel);
            BeginUpdateChecks();
        });

        PublishSettings();

        // The mod's own start-up, before the detours.
        m_Mod->OnStart();

        Hooks::ZEntitySceneContext_LoadScene->AddDetour(this, &FreelancerMod::ZEntitySceneContext_LoadScene);
        Hooks::ZEntitySceneContext_SetLoadingStage->AddDetour(this,
                                                              &FreelancerMod::ZEntitySceneContext_SetLoadingStage);
        Hooks::ZEntitySceneContext_ClearScene->AddDetour(this, &FreelancerMod::ZEntitySceneContext_ClearScene);
        Hooks::SignalOutputPin->AddDetour(this, &FreelancerMod::SignalOutputPin);

        m_Mod->Wire();

        Hooks::ZAchievementManagerSimple_OnEventSent->AddDetour(this,
                                                                &FreelancerMod::ZAchievementManagerSimple_OnEventSent);

        m_Mod->EnsureDetours();
        Log("detours added: {}", m_Mod->DetoursText());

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
    // Before the mod-off return: a disabled mod decides its window here (paused or not) and looks for the other mods.
    // At a normal start the first LoadScene can come first; its check already set the state, so this one is planned as
    // a later check.
    CheckActive(fr::EngineInitializedCheck(m_SawLoadScene));
    m_Mod->OnEngineInitialized();

    if (!m_Config.enabled)
        return;

    const ZMemberDelegate<FreelancerMod, void(const SGameUpdateEvent&)> s_Delegate(this, &FreelancerMod::OnFrameUpdate);
    Globals::GameLoopManager->RegisterFrameUpdate(s_Delegate, 1, EUpdateMode::eUpdatePlayMode);
    m_FrameUpdateRegistered = true;
}

void FreelancerMod::InitNewSettings() {
    // On its own: after a failure the list is still made.
    if (m_Config.enabled)
        Contained("settings", "saving the defaults an earlier version didn't", [&] { m_Mod->SaveUnsavedDefaults(); });

    // The menu gets the list last, so after a failure this session has none.
    Contained("settings", "listing the new settings", [&] {
        const std::string s_Stored = HasSetting(kUpdates, kNewSettingsKey)
                                         ? std::string(GetSetting(kUpdates, kNewSettingsKey, "").ToStringView())
                                         : std::string();
        // With the mod off the config isn't loaded, so a missing key may have been missing for many starts: those
        // count at the first start with the mod on.
        std::vector<const fr::SettingInfo*> s_New =
            m_Config.enabled ? fr::FindNewSettings(
                                   fr::BuiltSettings(), m_ExistingInstall,
                                   [this](std::string_view p_Key) { return HasSetting(kSettings, p_Key); }, s_Stored)
                             : fr::StoredNewSettings(fr::BuiltSettings(), s_Stored);
        const std::string s_Text = fr::NewSettingsText(s_New);

        if (m_Config.enabled && s_Text != s_Stored)
            SetSetting(kUpdates, kNewSettingsKey, s_Text);

        if (!s_New.empty())
            Log("new settings: {}", s_Text);

        m_SettingsMenu.SetNew(std::move(s_New));
    });
}

void FreelancerMod::CheckDefaultsWritten() {
    Contained("settings", "checking the saved defaults", [&] {
        std::vector<const fr::SettingInfo*> s_Missing;

        for (const fr::SettingInfo* s_Info : fr::BuiltSettings().rows) {
            if (!HasSetting(kSettings, s_Info->key))
                s_Missing.push_back(s_Info);
        }

        if (!s_Missing.empty())
            LogError("settings: loading the settings saved no default for {} (save the default where the mod loads "
                     "them; any but an Advanced one counts as new at each start)",
                     fr::NewSettingsText(s_Missing));
    });
}

// The SDK keeps plugin settings in SettingsFile() (Retail/mods/freelancerrandomizer.ini in the Randomizer).
// Absent keys are written back with their defaults so the player can find them.
void FreelancerMod::LoadConfig() {
    m_Config.checkForUpdates = LoadBool("check_for_updates", true);
    m_Config.autoUpdate = LoadBool("auto_update", false);
    m_Config.updateChannel = LoadUpdateChannel();
    m_Mod->LoadConfig();
}

void FreelancerMod::LoadLogSwitches() {
    fr::LoadLogTopics(fr::BuiltSettings(),
                      [this](std::string_view p_Key, bool p_Default) { return LoadBool(p_Key, p_Default); });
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
        m_Mod->EnsureDetours();
        PublishSettings();
    }
    catch (const std::exception& e) {
        LogError("settings: reload failed ({}): {}", p_When, e.what());
    }
    catch (...) {
        LogError("settings: reload failed ({}): unknown exception", p_When);
    }
}

void FreelancerMod::EnsureInputPin(std::string_view p_For) {
    if (m_HookedInputPin)
        return;

    Hooks::SignalInputPin->AddDetour(this, &FreelancerMod::SignalInputPin);
    m_HookedInputPin = true;
    Log("detour added for {}: SignalInputPin", p_For);
}

// Never removed by hand, like the plugin's other detours: the SDK removes each one whose context is this plugin, and
// waits for the calls inside it, before ~FreelancerMod.
void FreelancerMod::EnsureActivateEntity(std::string_view p_For) {
    if (m_HookedActivate)
        return;

    Hooks::ZEntityManager_ActivateEntity->AddDetour(this, &FreelancerMod::ZEntityManager_ActivateEntity);
    m_HookedActivate = true;
    Log("detour added for {}: ZEntityManager_ActivateEntity", p_For);
}

std::map<std::string, std::string> FreelancerMod::SettingsValues() {
    std::lock_guard s_Lock(m_SettingsMutex);
    std::map<std::string, std::string> s_Values;

    for (const fr::SettingInfo* s_Info : fr::BuiltSettings().rows) {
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
            fr::SettingAppliesText(fr::BuiltSettings(), fr::SettingAppliesWhile(p_Info.applies, m_Config.enabled)));

        ApplyUpdateKey(p_Info, p_Text, true);

        m_Mod->OnMenuSetting(p_Info);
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

void FreelancerMod::CheckRowDefault(std::string_view p_Key, std::string_view p_Default) {
    const fr::SettingInfo* s_Info = fr::FindSetting(p_Key);

    if (!s_Info)
        LogError("settings: {} is loaded, but this mod's settings have no row for it (add it to the mod's ModSettings, "
                 "or don't load it here)",
                 p_Key);
    else if (!fr::SameSettingValue(*s_Info, p_Default, s_Info->def))
        Log("settings: {}: the loader's default {} is not its settings row's {} (fix the row)", p_Key, p_Default,
            s_Info->def);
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

bool FreelancerMod::LoadBool(std::string_view p_Key, bool p_Default) {
    CheckRowDefault(p_Key, p_Default ? "true" : "false");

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
    CheckRowDefault(p_Key, fr::FormatSettingNumber(p_Default));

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
    CheckRowDefault(p_Key, fmt::format("{}", p_Default));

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

bool FreelancerMod::MarksMission() const {
    return m_Mod->RunsOutsideFreelancer() ? fr::MissionKindOf(m_Type, m_Scene) != fr::MissionKind::None : m_IsMission;
}

std::string FreelancerMod::SceneKindText(std::string_view p_Type, std::string_view p_Scene) const {
    if (m_Mod->RunsOutsideFreelancer())
        return fmt::format("mission kind {}", fr::MissionKindText(fr::MissionKindOf(p_Type, p_Scene)));

    return fr::IsFreelancerMission(p_Type, p_Scene) ? "Freelancer mission" : "not a Freelancer mission";
}

const char* FreelancerMod::WindowTitle() const {
    static const std::string s_Title = fmt::format("{} {}", m_Mod->Icon(), Built().displayName);
    return s_Title.c_str();
}

void FreelancerMod::StartMissionMarker() {
    m_MissionMarkerOpen = true;
    Log("{}", fr::MissionStartLine(m_Scene));
    m_MissionMarkers.fetch_add(1);
}

void FreelancerMod::EndMissionMarker() {
    if (!m_MissionMarkerOpen)
        return;

    m_MissionMarkerOpen = false;
    Log("{}", fr::MissionEndLine());
    m_MissionMarkers.fetch_add(1);
}

DEFINE_PLUGIN_DETOUR(FreelancerMod, bool, ZEntitySceneContext_LoadScene, ZEntitySceneContext* th,
                     SSceneInitParameters& parameters) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    // Another mod may pause this one (and one gone resumes it), before any of this load's work.
    CheckActive(m_SawLoadScene ? fr::PeerCheck::LoadScene : fr::PeerCheck::FirstLoadScene);
    m_SawLoadScene = true;
    m_CardScenePlaying.store(false);

    if (!m_Active) {
        // A paused mod changes nothing, but its update card still waits for the safehouse (CheckUpdateNotice).
        const std::string_view s_Type = parameters.m_Type.ToStringView();
        m_PausedCardScene = m_Paused.load() && fr::IsFreelancerScene(s_Type) &&
                            !fr::IsFreelancerMission(s_Type, parameters.m_SceneResource.ToStringView());
        return HookResult<bool>(HookAction::Continue());
    }

    // A setting changed in the overlay: this scene gets the new values.
    ReloadConfigIfChanged("LoadScene");

    m_Mod->BeforeLoad();

    // A new load: the last swap's alias ends here (a full variant sets it
    // again at the end of this detour). Restarts come without a LoadScene and keep it.
    ClearSceneAlias();

    try {
        m_Mod->OnLoadBegin(parameters);

        m_LoadPending = true;
        m_ClearedWithoutLoad = false;
        SetScene(std::string(parameters.m_SceneResource.ToStringView()), std::string(parameters.m_Type.ToStringView()));

        m_Mod->OnSceneRecorded(th, parameters);

        if (!m_Mod->LogsSceneLoads())
            LogTo(fr::topics::Missions, "load scene {} (type \"{}\"): {}", m_Scene, m_Type,
                  SceneKindText(m_Type, m_Scene));

        if (!m_SawLoadingStage && ++m_LoadScenesWithoutStage >= 2 && !m_WarnedStageNotReached) {
            m_WarnedStageNotReached = true;
            Log("{}", m_Mod->StageNotReachedText());
        }

        UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
            p_Snapshot.scene = m_Scene;
            p_Snapshot.type = m_Type;
            p_Snapshot.isMission = m_IsMission;
            p_Snapshot.status = m_WarnedStageNotReached ? m_Mod->StageNotReachedText() : "Loading...";
            p_Snapshot.stageNotReached = m_WarnedStageNotReached;
        });

        // The bug report's mission markers (always written, whatever log_missions says): a new load ends the
        // mission before it, and a mission starts one.
        EndMissionMarker();

        if (MarksMission())
            StartMissionMarker();

        RunLoadList(m_Lists.load, {th, m_Scene, m_Type, false, "LoadScene"});
    }
    catch (const std::exception& e) {
        LogError("LoadScene hook failed: {}", e.what());
    }
    catch (...) {
        LogError("LoadScene hook failed: unknown exception");
    }

    // Guards itself, so a throw above does not skip it.
    m_Mod->ChangeLoad(parameters);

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

        // Before the line: a fault while writing it is the new stage's.
        m_Mod->OnStageEntered(stage);

        LogTo(fr::topics::Missions, "loading stage {}", StageLabel());

        m_Mod->CheckLoadedScene(th, stage);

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

            LogTo(fr::topics::Missions, "load without LoadScene (a restart, so far): {} (type \"{}\"): {}",
                  SceneLabelOf(s_Loaded), s_Type, SceneKindText(s_Type, s_Scene));

            // The mod compares the restart's scene with the last one first.
            m_Mod->BeforeRestart(th);
            SetScene(std::move(s_Scene), std::move(s_Type));

            UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
                p_Snapshot.scene = m_Scene;
                p_Snapshot.type = m_Type;
                p_Snapshot.isMission = m_IsMission;
            });

            if (MarksMission()) {
                // A restart is a new run of the mission: the bug report's This mission starts here (the scene's
                // clear ended the run before it).
                if (!m_MissionMarkerOpen)
                    StartMissionMarker();

                m_LoadPending = true;
            }

            RunLoadList(m_Lists.restart, {th, m_Scene, m_Type, true, "restart (eLoading_AssetsLoaded)"});
        }
        else if (stage == ESceneLoadingStage::eLoading_SceneStarted && th) {
            m_LoadPending = false;
            m_Mod->OnSceneStarted(th);
        }
        else if (stage == ESceneLoadingStage::eLoading_ScenePlaying) {
            // The updater's notice waits for a scene its card shows in (CheckUpdateNotice): the safehouse, or for a mod
            // whose player may never visit it, the main menu or a mission it runs in.
            const bool s_Safehouse = fr::IsFreelancerScene(m_Type) && !m_IsMission;

            if (fr::IsUpdateCardScene(fr::BuiltEdition(), s_Safehouse, fr::IsMainMenuScene(m_Scene), m_Mod->RunsHere()))
                m_CardScenePlaying.store(true);

            m_Mod->OnScenePlaying(th);
            UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) { p_Snapshot.status = "Playing."; });
        }
    }
    catch (const std::exception& e) {
        LogError("SetLoadingStage hook failed: {}", e.what());
    }
    catch (...) {
        LogError("SetLoadingStage hook failed: unknown exception");
    }

    // These catch everything themselves.
    fr::RunAll<Feature>(m_Lists.stage, [&](Feature& p_Feature) { p_Feature.OnStage(th, stage); });

    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(FreelancerMod, void, ZEntitySceneContext_ClearScene, ZEntitySceneContext* th,
                     bool bFullyUnloadScene) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    m_CardScenePlaying.store(false);

    if (!m_Active)
        return HookResult<void>(HookAction::Continue());

    m_Mod->BeforeClear();

    try {
        const std::string s_Scene =
            th ? SceneLabelOf(th->m_SceneInitParameters.m_SceneResource.ToStringView()) : "<no scene context>";
        LogTo(fr::topics::Missions, "clear scene {} (fully unload: {})", s_Scene, bFullyUnloadScene);

        // The bug report's end marker (always written) for the mission whose start marker is open; not at a clear
        // during a pending load, which clears the scene before the one that marker started.
        if (!m_LoadPending)
            EndMissionMarker();

        const SceneClear s_Clear {th, m_LoadPending};
        fr::RunAll<Feature>(m_Lists.clear, [&](Feature& p_Feature) { p_Feature.OnSceneClear(s_Clear); });

        // A clear after LoadScene: the overlay keeps "Loading...".
        if (m_LoadPending)
            return HookResult<void>(HookAction::Continue());

        // Until a LoadScene: a restart loads again without one, and pro.repo
        // is then written at eLoading_AssetsLoaded.
        m_ClearedWithoutLoad = true;

        UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
            p_Snapshot.status = m_WarnedStageNotReached ? m_Mod->StageNotReachedText() : "Level unloaded.";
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

    // These catch everything themselves.
    fr::RunAll<Feature>(m_Lists.events, [&](Feature& p_Feature) { p_Feature.OnEvent(eventIndex, s_Event); });

    return HookResult<void>(HookAction::Continue());
}

void FreelancerMod::OnFrameUpdate(const SGameUpdateEvent& p_UpdateEvent) {
    if (!m_Active)
        return;

    try {
        const double s_Dt = p_UpdateEvent.m_GameTimeDelta.ToSeconds();

        fr::RunAll<Feature>(m_Lists.frame, [&](Feature& p_Feature) { p_Feature.OnFrame(s_Dt); });
    }
    catch (const std::exception& e) {
        const std::string_view s_Note = m_Mod->OnFrameFailed();
        LogError("frame update failed: {}{}", e.what(), s_Note);
    }
    catch (...) {
        const std::string_view s_Note = m_Mod->OnFrameFailed();
        LogError("frame update failed: unknown exception{}", s_Note);
    }
}

void FreelancerMod::RunLoadList(const std::vector<Feature*>& p_List, const SceneLoad& p_Load) {
    fr::RunAll<Feature>(p_List, [&](Feature& p_Feature) { p_Feature.OnSceneLoad(p_Load); });
}

void FreelancerMod::CheckActive(fr::PeerCheck p_Check) {
    const auto s_State = [this] { return ActiveState {m_Active.load(), m_Paused.load()}; };

    try {
        const ActiveState s_Was = s_State();
        const ActiveState s_Now = m_Mod->CheckActive(p_Check, s_Was);

        // First of all: nothing that throws below can leave a paused mod running.
        m_Active.store(s_Now.active);
        m_Paused.store(s_Now.paused);

        if (s_Was.active && s_Now.paused) {
            m_Mod->OnPaused();
            m_CardScenePlaying.store(false);
            // The bug report's mission ends here (the paused LoadScene writes no marker).
            EndMissionMarker();
        }

        m_Mod->OnActiveChecked(p_Check, s_Now);
    }
    catch (const std::exception& e) {
        m_Mod->OnActiveCheckFailed(e.what(), s_State());
    }
    catch (...) {
        m_Mod->OnActiveCheckFailed("unknown exception", s_State());
    }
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

void FreelancerMod::DrawStateNotes(const OverlaySnapshot& p_Snapshot) {
    if (!p_Snapshot.enabled) {
        DrawModOffNote();
        ImGui::Separator();
    }
    else if (p_Snapshot.stageNotReached) {
        WrappedTextAvail(m_Mod->StageNotReachedText());
        ImGui::Separator();
    }
}

void FreelancerMod::DrawNewPane(const OverlaySnapshot& p_Snapshot) {
    if (!m_Mod->HasStatusTab())
        DrawStateNotes(p_Snapshot);

    const SettingsMenu::NewTab s_Drawn = m_SettingsMenu.DrawNew(p_Snapshot.enabled);

    if (s_Drawn == SettingsMenu::NewTab::Loading)
        return;

    if (s_Drawn == SettingsMenu::NewTab::Shown) {
        if (m_NewTabShown)
            return;

        // Before the save: one that fails isn't tried again every frame. The menu keeps its list for this session.
        m_NewTabShown = true;
        Contained("settings", "saving that the new settings were shown", [&] {
            SetSetting(kUpdates, kNewSettingsKey, "");
            Log("new settings: shown; not listed again after this session");
        });
        return;
    }

    // Before the save: the tab goes away for this session even if that fails.
    m_SettingsMenu.SetNew({});
    m_Pane = OverlayPane::Settings;
    Contained("settings", "saving that the new settings were seen", [&] {
        SetSetting(kUpdates, kNewSettingsKey, "");
        Log("new settings: cleared (Got it)");
    });
}

void FreelancerMod::DrawPausedPane(const OverlaySnapshot& p_Snapshot) {
    m_Mod->DrawPausedNote();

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
    // First: an updater key written outside the Settings tab acts as the tab's change would, but never asks to go back
    // to Stable.
    ApplyQueuedUpdateKeys();
    SaveGoBack();

    // The update card, a paused mod's too (in the safehouse, after the other mod's cards).
    CheckUpdateNotice();
    DrawUpdateNotice();
    const bool s_Paused = m_Paused.load();

    m_Mod->DrawNotices();

    // What the features left on screen stays hidden while they pass through (paused).
    if (m_Active)
        fr::RunAll<Feature>(m_Lists.draw, [](Feature& p_Feature) { p_Feature.Draw(); });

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
        // Decided at the first draw, also while paused: the tabs may come back.
        if (!m_WindowDrawn && m_SettingsMenu.NewCount() > 0)
            m_Pane = OverlayPane::New;

        m_WindowDrawn = true;

        // Above the tabs: the notices send the player here, whichever tab is open. Nothing when there's no news. The
        // mod's own above the update box.
        m_Mod->DrawWindowTop();
        DrawUpdateSection();

        if (s_Paused) {
            // Paused: the callout, the update switches and the bug report (no tabs: the other settings would do
            // nothing).
            DrawPausedPane(s_Snapshot);
        }
        else {
            // No Status tab: the Settings tab instead.
            const bool s_StatusTab = m_Mod->HasStatusTab();

            if (!s_StatusTab && m_Pane == OverlayPane::Status)
                m_Pane = OverlayPane::Settings;

            // Not NewTabCount: m_Paused may have changed since s_Paused was read, and the pane would be lost.
            const size_t s_New = m_SettingsMenu.NewCount();

            if (s_New == 0 && m_Pane == OverlayPane::New)
                m_Pane = OverlayPane::Settings;

            // Touch-safe tabs (see OverlayTab).
            if (s_New > 0) {
                if (OverlayTab(fmt::format(ICON_MD_NEW_RELEASES " New ({})###fr-tab-new", s_New).c_str(),
                               m_Pane == OverlayPane::New))
                    m_Pane = OverlayPane::New;

                ImGui::SameLine();
            }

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
            else if (m_Pane == OverlayPane::New) {
                DrawNewPane(s_Snapshot);
            }
            else if (m_Pane == OverlayPane::Status && s_StatusTab) {
                DrawDisclaimer();

                if (!s_Snapshot.enabled) {
                    DrawModOffNote();
                    m_Mod->DrawModOffStatus();
                }
                else {
                    m_Mod->DrawStatusTab(s_Snapshot);
                }
            }
            else {
                // Without a Status tab, the disclaimer (and the mod-off note, or the late-start problem the Status tab
                // would show) head this one. The mod's notes follow.
                if (!s_StatusTab) {
                    DrawDisclaimer();
                    DrawStateNotes(s_Snapshot);
                }

                // The notes may have buttons, which the rest of a tap on Got it, or on a drop-down's choice, could hit.
                // Not covered in its first frame: a drop-down closed by a tap outside it, which the menu sees only
                // when it draws, after the notes.
                m_SettingsMenu.DrawGuarded([this] { m_Mod->DrawSettingsNotes(); });

                // Every [settings] key, saved at once; used from the next scene load.
                m_SettingsMenu.Draw(s_Snapshot.enabled);
            }
        }
    }

    m_Window.End();
}

DEFINE_ZHM_PLUGIN(FreelancerMod)
