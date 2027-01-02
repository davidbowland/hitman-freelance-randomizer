#pragma once

// A mod as the plugin core (FreelancerMod) runs it: its features in one list per event, and the moments that are the
// whole mod's rather than a feature's. src/editions/<Mod>.cpp makes it; the core names no feature and asks the mod for
// everything the mods do differently.
//
// Game thread unless a method says otherwise. "The load's guard", "the stage's guard" and "the frame's guard": a throw
// is logged and skips the rest of what the detour does inside it.

#include "Feature.h"
#include "FeatureRun.h"
#include "PeerCheck.h"

#include <Glacier/ZScene.h>

#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>

class FreelancerMod;
class SettingsMenuExtension;
struct ModOverlaySnapshot;
namespace fr {
struct SettingInfo;
}

// Each in the order it runs. The orders differ from event to event, so each is written out: an order that looks odd
// against its neighbors is one a feature depends on, or was never found safe to change.
struct FeatureLists {
    std::vector<Feature*> load;    // OnSceneLoad at LoadScene, in the load's guard
    std::vector<Feature*> restart; // OnSceneLoad at a restart, in the stage's guard
    std::vector<Feature*> stage;   // OnStage, after the stage's guard and in none
    std::vector<Feature*> clear;   // OnSceneClear, in the clear's guard
    std::vector<Feature*> frame;   // OnFrame, in the frame's guard
    std::vector<Feature*> outputPins;
    std::vector<Feature*> inputPins;
    std::vector<Feature*> activations; // OnActivateEntity, for those whose ActivationsOn is true; in no guard
    std::vector<Feature*> events;
    std::vector<Feature*> draw; // only while the mod runs (not paused)
    std::vector<Feature*> restore;
};

// Whether the features act, and whether the mod is paused beside another one (it then draws the paused window). Both
// false: neither, as before the first check.
struct ActiveState {
    bool active = true;
    bool paused = false;
};

class Mod {
public:
    virtual ~Mod() = default;

    // Complete once the mod is made, and never changed: FreelancerMod takes its copy then.
    virtual const FeatureLists& Lists() const = 0;

    // --- Start-up and unload ---

    // The state from Init until the first CheckActive.
    virtual ActiveState StartState() const { return {}; }
    // The mod is off: after the updater's keys are read.
    virtual void OnModOff() {}
    // The mod is off, so it won't see what this session changes: marks its stored records of the game's state as old.
    // After the "disabled" log line, which its own lines follow.
    virtual void MarkStoredStateStale() {}
    // The mod is on: before the new settings are listed (FreelancerMod::InitNewSettings), which takes a key missing from
    // the ini for a setting the player never had. Saves the defaults an earlier version used without saving them.
    virtual void SaveUnsavedDefaults() {}
    // The mod is on: before LoadConfig, which writes every missing key's default.
    virtual void BeforeConfig() {}
    // Every setting but the updater's, at start-up and after a change in the menu. The mod reads its log switches here
    // too (FreelancerMod::LoadLogSwitches), where its config lines want them.
    virtual void LoadConfig() = 0;
    // After the config is read and the update check begun, before FreelancerMod adds any detour: the mod's own start-up
    // and detours.
    virtual void OnStart() {}
    // After the scene and output pin detours are added, before the sent events': stored state, and the features'
    // callbacks into each other.
    virtual void Wire() {}
    // The detours the settings need that aren't added yet, FreelancerMod::EnsureInputPin's and
    // EnsureActivateEntity's included: at start-up and after a change in the menu.
    virtual void EnsureDetours() {}
    // The detours the "detours added" line lists.
    virtual std::string_view DetoursText() const {
        return "ZEntitySceneContext_LoadScene, ZEntitySceneContext_SetLoadingStage, ZEntitySceneContext_ClearScene, "
               "SignalOutputPin, ZAchievementManagerSimple_OnEventSent";
    }
    // FreelancerMod::OnEngineInitialized, with the mod on or off, after its CheckActive.
    virtual void OnEngineInitialized() {}
    // ~FreelancerMod, first: the mod removes its own detours (the SDK removes only the plugin's, before
    // ~FreelancerMod), so none runs during the restore list.
    virtual void Unload() {}

    // --- Running, or paused beside another mod ---

    // Before any of a scene load's work, and at OnEngineInitialized: the state from here on. Going from not running to
    // running, the mod first forgets what the skipped detours left. FreelancerMod stores the answer before anything
    // else happens, so no later throw can leave a paused mod running.
    virtual ActiveState CheckActive(fr::PeerCheck p_Check, ActiveState p_Now) {
        (void)p_Check;
        return p_Now;
    }
    // The mod ran until this check, which paused it: puts back every change and forgets the scene.
    virtual void OnPaused() {}
    // After a check, whatever it found, once a pause is done.
    virtual void OnActiveChecked(fr::PeerCheck p_Check, ActiveState p_Now) {
        (void)p_Check;
        (void)p_Now;
    }
    // One of the three above threw p_What. p_Now: the state it leaves.
    virtual void OnActiveCheckFailed(const char* p_What, ActiveState p_Now) {
        (void)p_What;
        (void)p_Now;
    }

    // --- Scene boundaries outside the lists ---

    // LoadScene, first, in no guard. FreelancerMod::Scene() is still the last scene.
    virtual void BeforeLoad() {}
    // LoadScene, first in the load's guard. FreelancerMod::Scene() is still the last scene.
    virtual void OnLoadBegin(const SSceneInitParameters& p_Parameters) { (void)p_Parameters; }
    // LoadScene, in the load's guard: FreelancerMod::Scene() is the new scene.
    virtual void OnSceneRecorded(ZEntitySceneContext* p_Context, const SSceneInitParameters& p_Parameters) {
        (void)p_Context;
        (void)p_Parameters;
    }
    // LoadScene, last, before the game loads the scene: the mod may change what it loads. After the load's guard and in
    // none, so a throw in the load doesn't skip it.
    virtual void ChangeLoad(SSceneInitParameters& p_Parameters) { (void)p_Parameters; }
    // A restart, in the stage's guard, before its scene is recorded. p_Context isn't null.
    virtual void BeforeRestart(ZEntitySceneContext* p_Context) { (void)p_Context; }
    // Every loading stage, first in the stage's guard, before anything is logged: a fault from here on is this
    // stage's.
    virtual void OnStageEntered(ESceneLoadingStage p_Stage) { (void)p_Stage; }
    // Every loading stage, in the stage's guard: the scene in p_Context (may be null) may not be the one LoadScene
    // recorded, when the load bypassed it. The mod checks what it keeps per scene, before a restart or the scene start
    // uses it. Not part of OnStageEntered: that runs before the "loading stage" line, and what this logs belongs under
    // it.
    virtual void CheckLoadedScene(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
        (void)p_Context;
        (void)p_Stage;
    }
    // eLoading_SceneStarted with a context, and eLoading_ScenePlaying (the context may be null): in the stage's guard,
    // before the stage list.
    virtual void OnSceneStarted(ZEntitySceneContext* p_Context) { (void)p_Context; }
    virtual void OnScenePlaying(ZEntitySceneContext* p_Context) { (void)p_Context; }
    // A scene clear, first, in no guard.
    virtual void BeforeClear() {}
    // The frame's guard caught a throw. Returns what the log line adds to it.
    virtual std::string_view OnFrameFailed() { return {}; }

    // --- What the mod is ---

    // The mod may run in missions outside Freelancer: the log names a scene's mission kind, any mission is bracketed
    // for the bug report, and the player may never visit the safehouse. Any thread.
    virtual bool RunsOutsideFreelancer() const { return false; }
    // The mod runs its feature in the scene now playing, so the update card of a mod that runs outside Freelancer may
    // show there (fr::IsUpdateCardScene).
    virtual bool RunsHere() const { return false; }
    // OnSceneRecorded logs the "load scene" line, so FreelancerMod doesn't.
    virtual bool LogsSceneLoads() const { return false; }
    // Render thread: the icon before the mod's name (the menu button and the window's title).
    virtual const char* Icon() const = 0;
    // For the overlay and the log: the mod was enabled after the game started, so its loading-stage hook never runs.
    virtual const char* StageNotReachedText() const {
        return "The mod was enabled after the game started, so it can't work yet. Restart the game to use it.";
    }

    // --- The overlay (render thread) ---

    // The window has a Status tab, first except for the New tab, with the disclaimer and the mod-off note. Without one
    // those head the Settings tab, and the mod-off note heads the New tab too.
    virtual bool HasStatusTab() const { return false; }
    // The Status tab below the disclaimer, while the mod is on. p_Core: the window's copy of FreelancerMod's snapshot.
    virtual void DrawStatusTab(const ModOverlaySnapshot& p_Core) { (void)p_Core; }
    // The Status tab below the mod-off note.
    virtual void DrawModOffStatus() {}
    // The Settings tab's notes above the settings.
    virtual void DrawSettingsNotes() {}
    // On screen, menu open or not, running or not.
    virtual void DrawNotices() {}
    // The window's top, above the update box, whichever tab is open.
    virtual void DrawWindowTop() {}
    // The top of the window while paused, in place of the tabs.
    virtual void DrawPausedNote() {}
    // The mod's notice card shows, or is about to, in this scene: the update card waits for it to end.
    virtual bool WantsNoticeCard() { return false; }
    virtual SettingsMenuExtension* MenuExtension() { return nullptr; }
    // The Settings tab wrote p_Info to the ini: for a setting the mod uses before the next scene load.
    virtual void OnMenuSetting(const fr::SettingInfo& p_Info) { (void)p_Info; }
};

// fr::CleanList on every list: how many entries were dropped.
inline size_t CleanLists(FeatureLists& p_Lists) {
    size_t s_Dropped = 0;

    for (std::vector<Feature*>* const s_List :
         {&p_Lists.load, &p_Lists.restart, &p_Lists.stage, &p_Lists.clear, &p_Lists.frame, &p_Lists.outputPins,
          &p_Lists.inputPins, &p_Lists.activations, &p_Lists.events, &p_Lists.draw, &p_Lists.restore})
        s_Dropped += fr::CleanList(*s_List);

    return s_Dropped;
}

// Defined once per DLL (src/editions/*.cpp). FreelancerMod calls it while it is being built, after the members a mod
// may reach (its repository, its config).
std::unique_ptr<Mod> MakeMod(FreelancerMod& p_Core);
