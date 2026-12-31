// The Personalized Timers DLL's edition: the one per-edition source file it builds. It sees only the shared folders and
// src/timers, so it names nothing from src/randomizer or src/qol.
//
// The mod is the timed prestige objectives' limits alone (TimedObjectives.h). Beside an active Freelancer Randomizer,
// which has them too, it is paused and changes nothing (PausingMod.h).

#include "Edition.h"
#include "FreelancerMod.h"
#include "Mod.h"
#include "PausingMod.h"
#include "TimedConfigLoad.h"
#include "TimedObjectives.h"
#include "TimersPause.h"
#include "TimersSettings.h"
#include "WrappedText.h"

#include <IconsMaterialDesign.h>

#include <memory>
#include <string>

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Timers;
}

const fr::ModSettings& fr::BuiltSettings() {
    return fr::TimersSettings();
}

namespace {

constexpr PausingLogWords kLogWords {
    .prefix = "timers",
    .onPause = "the mission it was timing is forgotten, a contract it already changed keeps its limits",
    .why = "it never runs beside an active one"};

class TimersMod final : public PausingMod {
public:
    explicit TimersMod(FreelancerMod& p_Core) : PausingMod(p_Core, kLogWords), m_Timed(p_Core) {
        m_Lists.stage = {&m_Timed};
        m_Lists.clear = {&m_Timed};
        m_Lists.events = {&m_Timed};
    }

    const FeatureLists& Lists() const override { return m_Lists; }

    // The limits are read from the menu's values at each fetch; this writes the missing keys and logs them.
    void LoadConfig() override {
        LoadTimedConfig(m_Core);
        m_Core.LoadLogSwitches();
    }
    void OnStart() override { m_Timed.AddDetour(); }
    void Unload() override { m_Timed.RemoveDetour(); }
    // Nothing to put back: a contract already changed keeps its limits until the next fetch.
    void OnPaused() override { ForgetScene(); }

    bool RunsHere() const override { return m_Core.Active() && m_Core.IsMission(); }
    const char* Icon() const override { return ICON_MD_TIMER; }

    // The mission's limit: the mod has no Status tab.
    void DrawSettingsNotes() override {
        if (const std::string s_Limit = m_Timed.StatusText(); !s_Limit.empty()) {
            WrappedTextAvail(s_Limit);
            ImGui::Spacing();
        }
    }

private:
    void ForgetScene() override { m_Timed.OnSceneClear(SceneClear {}); }
    fr::PausedCalloutCopy PausedCallout(bool p_OlderRandomizer) const override {
        return fr::TimersPausedCalloutText(p_OlderRandomizer);
    }

    TimedObjectives m_Timed;
    FeatureLists m_Lists; // filled by the constructor
};

} // namespace

std::unique_ptr<Mod> MakeMod(FreelancerMod& p_Core) {
    return std::make_unique<TimersMod>(p_Core);
}
