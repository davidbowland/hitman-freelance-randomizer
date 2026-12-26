#pragma once

// An edition's own features, as FreelancerMod (the shared plugin) calls them: the Randomizer's are RandomizerParts,
// Backup Investigations' and Loud Footsteps' are SmallParts; Freelancer Essentials has none (MakeEditionHooks returns
// nullptr), and FreelancerMod checks before every call.
//
// FreelancerMod's detours interleave the shared (quality-of-life) handlers with the edition's. So every handler keeps
// the place it had before the split, the detours call the edition at each point between shared handlers, named by
// the step argument (the shared handler just before it). Every call runs on the thread its FreelancerMod caller runs
// on. An edition without the shared handlers (fr::EditionRunsQol) gets every step all the same.

#include <Glacier/ZEntity.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZScene.h>

#include <cstdint>
#include <memory>

class EventText;
class FreelancerMod;
class SettingsMenuExtension;
struct ModOverlaySnapshot;
namespace fr {
struct SettingInfo;
}

// Init's points (FreelancerMod::Init).
enum class InitStep : uint8_t {
    ModOff,       // the mod is off: after the updater's keys are read
    BeforeConfig, // the mod is on: before the config is read (which writes every missing key's default)
    Start,        // after the config and the updater's start: the edition's own start-up and detours
    Wired,        // after the item ownership state is loaded: the edition's callbacks
};

// LoadScene's and the restart's points (a restart: SetLoadingStage's eLoading_AssetsLoaded after a clear without a
// LoadScene).
enum class LoadStep : uint8_t {
    Start,         // first (LoadScene: before its guarded block; FreelancerMod::Scene() is still the last scene)
    Reset,         // LoadScene only: first in its guarded block (FreelancerMod::Scene() is still the last scene)
    Recorded,      // LoadScene only: after the scene is recorded (the edition logs it and its bricks)
    BeforeWeapons, // after the bug report's mission marker, before the item ownership's scene load and the holsters
    AfterWeapons,  // after the holsters (FreelancerMod::ApplyHolsters, or RestoreHolsters outside Freelancer scenes)
    Variants,      // LoadScene only: after its guarded block, in a guard of its own
};

// SetLoadingStage's points.
enum class StageStep : uint8_t {
    BeforeLine,        // after the stage is recorded, before the "loading stage" line
    AfterLine,         // after the "loading stage" line
    Branch,            // inside eLoading_SceneStarted's and eLoading_ScenePlaying's own steps
    AfterBlock,        // after the first guarded block
    AfterBriefcase,    // after the legal sniper rifles and the long melee briefcases
    AfterOwnership,    // after the sick spots, the supplier sites and the item ownership
    AfterFishing,      // after the free items, the gear slots, the coin and the fishing script
    AfterDeathPenalty, // after the Arrange Meeting fix and the death penalty waiver
    End,               // after the suspect marks, last
};

// ClearScene's points.
enum class ClearStep : uint8_t {
    Start,             // before the clear's guarded block
    AfterMarkers,      // after the clear's line and the bug report's mission marker
    AfterSites,        // after the sick spots, the legal sniper rifles, the long melee briefcases and the supplier
                       // sites
    AfterOwnership,    // after the item ownership
    AfterFishing,      // after the free items, the pickup notice, the back attach points, the NPC labels, the gear
                       // slots, the coin and the fishing script
    AfterDeathPenalty, // after the Arrange Meeting fix and the death penalty waiver
    End,               // after the suspect marks; the clear ends after it while a load is pending
};

// The frame update's points.
enum class FrameStep : uint8_t {
    Start,          // first
    AfterBriefcase, // after the legal sniper rifles and the long melee briefcases
    AfterSites,     // after the supplier sites
    AfterFishing,   // after the free items, the item ownership, the gear slots, the coin and the fishing script
    AfterMeeting,   // after the Arrange Meeting fix
    End,            // after the pickup notice, the back attach points, the NPC labels and the suspect marks, last
};

// The pin detours' points. Some handlers may block the signal (true: the detour returns at once).
enum class PinStep : uint8_t {
    OutAfterMeeting,      // the campaign reset log
    OutAfterCoin,         // variant output pins, variant exits (may block)
    OutAfterDeathPenalty, // the loadout route (may block), client reqs
    OutAfterFishing,      // prestige, merces, the loadout, crate guns, stock steer, investigations, blend starts,
                          // effective values, money items (after the item ownership's briefcase pin too)
    InAfterMeeting,       // variant lines (may block), money items
    InAfterFishing,       // prestige, investigations
};

class EditionHooks {
public:
    virtual ~EditionHooks() = default;

    // ~FreelancerMod, first: the edition removes its own detours (the SDK removes only the plugin's, before
    // ~FreelancerMod), so none runs while the restores below it run.
    virtual void Unload() = 0;

    virtual void Init(InitStep p_Step) = 0;
    // FreelancerMod::OnEngineInitialized, first, with the mod enabled or not (game thread).
    virtual void OnEngineInitialized() = 0;
    // LoadConfig, after the updater's and the quality-of-life keys are read. It reads the log switches itself
    // (FreelancerMod::LoadLogSwitches) where its config lines want them.
    virtual void LoadConfig() = 0;
    // Render thread, after the Settings tab wrote p_Info to the ini: settings the edition uses before the next scene
    // load (SettingApplies::NextSyndicate).
    virtual void OnMenuSetting(const fr::SettingInfo& p_Info) { (void)p_Info; }
    // EnsureDetours: whether the edition needs SignalInputPin (FreelancerMod adds it).
    virtual bool WantsInputPin() const = 0;
    // EnsureDetours, after the input pin check: the edition's own detours that the settings need.
    virtual void EnsureDetours() = 0;

    virtual void OnLoadScene(ZEntitySceneContext* p_Context, SSceneInitParameters& p_Parameters, LoadStep p_Step) = 0;
    virtual void OnRestart(ZEntitySceneContext* p_Context, LoadStep p_Step) = 0;
    virtual void OnLoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage, StageStep p_Step) = 0;
    virtual void OnClearScene(ZEntitySceneContext* p_Context, ClearStep p_Step) = 0;
    // True: the signal is blocked.
    virtual bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data, PinStep p_Step) = 0;
    virtual bool OnInputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data, PinStep p_Step) = 0;
    // After the supplier sites, the item ownership and the Arrange Meeting fix.
    virtual void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) = 0;
    virtual void OnFrame(double p_Dt, FrameStep p_Step) = 0;
    // The frame update threw (it skips the rest of that frame).
    virtual void OnFrameFailed() = 0;

    // Whether the edition has a Status tab: the window's first tab, with the disclaimer and the mod-off note. Without
    // one those head the Settings tab, and FreelancerMod writes the shared "load scene" line itself. Any thread.
    virtual bool HasStatusTab() const { return true; }
    // Game thread: Backup Investigations and Loud Footsteps run their feature in the scene now loading or playing (its
    // place verdict, judged at eLoading_AssetsLoaded, is Run), so their update card may show there
    // (fr::IsUpdateCardScene). False in the Randomizer.
    virtual bool RunsHere() const { return false; }

    // Render thread.
    // The Status tab, below the disclaimer, while the mod is on; p_Mod is the window's copy of FreelancerMod's
    // snapshot.
    virtual void DrawStatusTab(const ModOverlaySnapshot& p_Mod) = 0;
    virtual void DrawSettingsNotes() = 0; // the Settings tab's notes above the settings
    virtual void DrawNotices() = 0;       // on screen, menu open or not
    virtual void DrawWindowTop() = 0;     // the window's top, above the update box, whichever tab is open
    // Whether the edition's notice card shows, or is about to, in this scene: the update card waits for it to end.
    virtual bool WantsNoticeCard() = 0;
    virtual SettingsMenuExtension* MenuExtension() = 0;

    // Game thread. Each runs right after FreelancerMod's RestoreHolsters: the weapon rarity shuffle's pro.repo values.
    virtual void RestoreRarities(const char* p_When) = 0;
    // ~FreelancerMod, after the shared restores: the edition's other values still patched.
    virtual void Restore(const char* p_When) = 0;
};

// Defined once per DLL (src/editions/*.cpp): the edition's parts, or nullptr in Essentials. FreelancerMod makes it
// as it is built, after the shared members it reaches.
std::unique_ptr<EditionHooks> MakeEditionHooks(FreelancerMod& p_Mod);
