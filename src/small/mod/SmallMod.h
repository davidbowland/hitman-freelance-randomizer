#pragma once

// What the Backup Investigations and Loud Footsteps mods share: each runs one feature the Randomizer also has, in the
// mission types checked under "Where it works" (Places.h). Each mod derives from it in its src/editions file and adds
// what only it does.
//
// Each load and restart is judged at eLoading_AssetsLoaded (first in the stage list), before the scene's entities are
// built: whether the recorded scene is a place the mod runs in, with Freelancer left to an active Randomizer. The
// answer, always logged as "places: ...", holds until the scene clears, but for a clear during the pending load
// (FreelancerMod::LoadPending), which keeps it. Anywhere but in a Run place nothing is written, spawned or walked.
//
// Backup rolls use a random seed drawn per load: no campaign seed exists outside Freelancer.
//
// Game thread, but for the drawing, the events and the pins (Mod.h).

#include "FeatureSteps.h"
#include "InvestigationFeatures.h"
#include "Investigations.h"
#include "Mod.h"
#include "Places.h"
#include "Seed.h"
#include "SettingsMenu.h"

#include <atomic>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class SmallMod : public Mod, public SettingsMenuExtension {
public:
    const FeatureLists& Lists() const override { return m_Lists; }

    void LoadConfig() override;
    void EnsureDetours() override;
    // The window needs to know whether the Randomizer is active before the first load.
    void OnEngineInitialized() override;

    void BeforeLoad() override;
    void BeforeClear() override;

    bool RunsOutsideFreelancer() const override { return true; }
    bool RunsHere() const override { return Runs(); }

    // Why the mod runs nowhere, from the boxes as they are checked now.
    void DrawSettingsNotes() override;
    SettingsMenuExtension* MenuExtension() override { return this; }

    // SettingsMenuExtension: the Freelancer box is locked while the Randomizer is active.
    bool DrawGroupRows(SettingsMenu&, const fr::SettingGroup&, const std::vector<const fr::SettingInfo*>&) override {
        return false;
    }
    void AfterCommit(SettingsMenu&, const fr::SettingInfo&, const std::string&) override {}
    std::string_view Mark(const fr::SettingInfo&, std::string_view) const override { return {}; }
    void Tooltip(const fr::SettingInfo&) const override {}
    bool ChoiceDisabled(const fr::SettingInfo&, std::string_view) const override { return false; }
    std::optional<std::string_view> RowLock(const fr::SettingInfo& p_Info) const override;
    bool NotesParentOff() const override { return true; }

protected:
    // p_Start: which of the engine's features the mod has (Mod enabled is its switch, and the ini has neither feature's
    // own). p_InputPinFor: what the log says the input pin detour is for.
    SmallMod(FreelancerMod& p_Core, const fr::InvestigationConfig& p_Start, std::string_view p_InputPinFor);

    // LoadConfig: the mod's own settings, after the places and the engine's, before the log switches.
    virtual void LoadOwnConfig() {}
    // A scene the mod runs in, at eLoading_AssetsLoaded (at the scene start for a load that bypassed LoadScene): the
    // verdict and the seed are set.
    virtual void OnPlaceEntered() {}
    // Its scene start.
    virtual void OnPlaceStarted(ZEntitySceneContext* p_Context) { (void)p_Context; }
    // The scene is over, whether or not the mod ran in it: before the verdict and the seed are forgotten. Also at
    // LoadScene and before a scene is entered, so it may come more than once. p_When: for the log.
    virtual void OnPlaceLeft(const char* p_When) { (void)p_When; }

    bool Runs() const { return m_Verdict == fr::PlaceVerdict::Run; }

    FreelancerMod& m_Core;
    InvestigationFeatures m_Investigations;
    std::optional<fr::SeedResolution> m_Seed; // this scene's; none where the mod doesn't run
    FeatureLists m_Lists;                     // filled by the constructors

private:
    void CheckRandomizer();
    // Decides and logs the recorded scene's verdict; on Run draws the seed.
    void EnterScene();
    void SceneStarted(ZEntitySceneContext* p_Context);
    // The scene is over: no verdict (BeforeClear skips it during the pending load).
    void LeaveScene(const char* p_When);

    const fr::InvestigationConfig m_Start;
    const std::string_view m_InputPinFor;
    fr::PlaceChoices m_Places;
    fr::PlaceVerdict m_Verdict = fr::PlaceVerdict::NotAPlace; // this scene's
    // An active Randomizer at the last check; the window reads it too.
    std::atomic<bool> m_RandomizerActive = false;
    FeatureSteps m_Steps;
};
