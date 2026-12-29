#include "EssentialsPause.h"

namespace fr {

PeerCheck EngineInitializedCheck(bool p_SawLoadScene) {
    return p_SawLoadScene ? PeerCheck::EngineInitializedAgain : PeerCheck::EngineInitialized;
}

PeerCheckPlan PlanPeerCheck(PeerCheck p_Check, bool p_Enabled, bool p_WasActive, bool p_WasPaused,
                            bool p_RandomizerActive) {
    PeerCheckPlan s_Plan;

    if (p_Check == PeerCheck::EngineInitialized) {
        // The session's first check (EngineInitializedCheck): nothing has run yet, so nothing to put back.
        s_Plan.active = p_Enabled && !p_RandomizerActive;
        s_Plan.paused = p_RandomizerActive;
        return s_Plan;
    }

    // A LoadScene check runs only while enabled (the detour is added only then).
    if (!p_Enabled) {
        s_Plan.active = p_WasActive;
        s_Plan.paused = p_WasPaused;
        return s_Plan;
    }

    if (p_RandomizerActive) {
        // The Randomizer was loaded from the SDK's mod list mid-session (or after OnEngineInitialized).
        s_Plan.paused = true;
        s_Plan.action = p_WasActive ? PeerAction::Pause : PeerAction::None;
        return s_Plan;
    }

    // No active Randomizer: Essentials runs (the Randomizer was unloaded, or was never there).
    s_Plan.active = true;
    s_Plan.action = p_WasActive ? PeerAction::None : (p_WasPaused ? PeerAction::Resume : PeerAction::Start);
    return s_Plan;
}

PausedCalloutCopy PausedCalloutText(bool p_OlderRandomizer) {
    PausedCalloutCopy s_Text;
    s_Text.title = "Freelancer Essentials is paused";
    s_Text.body = p_OlderRandomizer
                      ? "Freelancer Essentials and Freelancer Randomizer can't run at the same time. Freelancer "
                        "Randomizer has every Freelancer Essentials feature. This Freelancer Randomizer is an older "
                        "version. After you update it, it copies the settings you changed in Freelancer Essentials. "
                        "To use Freelancer Essentials instead, turn Freelancer Randomizer off in the SDK's mod list "
                        "and restart the game."
                      : "Freelancer Essentials and Freelancer Randomizer can't run at the same time. Freelancer "
                        "Randomizer has every Freelancer Essentials feature. To use Freelancer Essentials instead, "
                        "turn off Mod enabled in Freelancer Randomizer's Settings tab and restart the game.";
    s_Text.uninstall = "You don't need Freelancer Essentials while you use Freelancer Randomizer. To uninstall it, "
                       "close the game and delete FreelancerEssentials.dll and freelanceressentials.ini from the "
                       "game's Retail\\mods folder.";
    return s_Text;
}

} // namespace fr
