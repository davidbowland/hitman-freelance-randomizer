#pragma once

// Backup Investigations' and Loud Footsteps' features, behind the shared plugin's edition hooks: each runs one guard
// feature the Randomizer also has, in the mission types checked under "Where it works" (Places.h). fr::BuiltEdition()
// says which.
//
// Each load and restart is judged at eLoading_AssetsLoaded (StageStep::AfterBlock), before the scene's entities are
// built: whether the recorded scene is a place the mod runs in, with Freelancer left to an active Randomizer. The
// answer, always logged as "places: ...", holds until the scene clears, but for a clear during the pending load
// (FreelancerMod::LoadPending), which keeps it. Anywhere but in a Run place nothing is written, spawned or walked.
//
// Loud Footsteps' ranges are written to pro.repo then (tried once more at the scene start) and restored at every scene
// clear but one during the pending load, at LoadScene and at the unload (FootstepRepo.h). Backup rolls use a random
// seed drawn per load: no campaign seed exists outside Freelancer.
//
// Game thread, but for the drawing, the events and the pins (EditionHooks.h).

#include "BackupNoticeShow.h"
#include "EditionHooks.h"
#include "FootstepRepo.h"
#include "Footsteps.h"
#include "InvestigationFeatures.h"
#include "Places.h"
#include "Seed.h"
#include "SettingsMenu.h"

#include <atomic>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

class SmallParts final : public EditionHooks, public SettingsMenuExtension {
public:
    explicit SmallParts(FreelancerMod& p_Mod);

    void Unload() override {} // no detours of its own
    void Init(InitStep) override {}
    // The window needs to know whether the Randomizer is active before the first load.
    void OnEngineInitialized() override;
    void LoadConfig() override;
    // EnsureDetours adds the pin, named after the feature that needs it.
    bool WantsInputPin() const override { return false; }
    void EnsureDetours() override;

    void OnLoadScene(ZEntitySceneContext*, SSceneInitParameters&, LoadStep p_Step) override;
    void OnRestart(ZEntitySceneContext*, LoadStep) override {}
    void OnLoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage, StageStep p_Step) override;
    void OnClearScene(ZEntitySceneContext*, ClearStep p_Step) override;
    // The pins are only watched: neither blocks one.
    bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data, PinStep p_Step) override;
    bool OnInputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data, PinStep p_Step) override;
    void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) override;
    void OnFrame(double p_Dt, FrameStep p_Step) override;
    void OnFrameFailed() override {}

    bool HasStatusTab() const override { return false; }
    bool RunsHere() const override { return Runs(); }
    void DrawStatusTab(const ModOverlaySnapshot&) override {}
    // Why the mod runs nowhere, from the boxes as they are checked now.
    void DrawSettingsNotes() override;
    void DrawNotices() override;
    void DrawWindowTop() override {}
    // The backup notice is no session card: the update card doesn't wait for it.
    bool WantsNoticeCard() override { return false; }
    SettingsMenuExtension* MenuExtension() override { return this; }

    void RestoreRarities(const char*) override {}
    void Restore(const char* p_When) override;

    // SettingsMenuExtension: the Freelancer box is locked while the Randomizer is active.
    bool DrawGroupRows(SettingsMenu&, const fr::SettingGroup&, const std::vector<const fr::SettingInfo*>&) override {
        return false;
    }
    void AfterCommit(SettingsMenu&, const fr::SettingInfo&, const std::string&) override {}
    std::string_view Mark(const fr::SettingInfo&, std::string_view) const override { return {}; }
    void Tooltip(const fr::SettingInfo&) const override {}
    bool ChoiceDisabled(const fr::SettingInfo&, std::string_view) const override { return false; }
    std::optional<std::string_view> RowLock(const fr::SettingInfo& p_Info) const override;

private:
    void CheckRandomizer();
    // Decides and logs the recorded scene's verdict; on Run draws the seed and writes the footsteps.
    void EnterScene();
    void SceneStarted(ZEntitySceneContext* p_Context);
    void ApplyFootsteps(const char* p_When);
    // How many pro.repo entries hold the configured distance, logged (log_ai_difficulty).
    void ReadBackFootsteps();
    // check_footsteps: whether the footsteps written reached the scene's difficulty entities, logged
    // (log_ai_difficulty). It walks every loaded brick, at most once a session, then only the bricks that walk found
    // the entities in.
    void CheckFootsteps(const ZEntitySceneContext* p_Context);
    // The scene is over: footsteps restored, no verdict (OnClearScene skips it during the pending load).
    void LeaveScene(const char* p_When);
    bool Runs() const { return m_Verdict == fr::PlaceVerdict::Run; }

    FreelancerMod& m_Mod;
    fr::PlaceChoices m_Places;
    fr::FootstepConfig m_FootstepConfig; // on in Loud Footsteps only
    InvestigationFeatures m_Investigations;
    FootstepRepo m_Footsteps;
    BackupNoticeShow m_BackupNotice; // render thread

    // This scene.
    fr::PlaceVerdict m_Verdict = fr::PlaceVerdict::NotAPlace;
    std::optional<fr::SeedResolution> m_Seed;
    bool m_FootstepsApplied = false;

    // check_footsteps, a number set by hand in the ini (0, off, when it isn't there) and never written.
    bool m_CheckFootsteps = false;
    bool m_FullWalkTried = false;        // this session, whatever it found
    std::vector<uint64_t> m_ParamBricks; // where the full walk found the difficulty entities
    // An active Randomizer at the last check; the window reads it too.
    std::atomic<bool> m_RandomizerActive = false;
};
