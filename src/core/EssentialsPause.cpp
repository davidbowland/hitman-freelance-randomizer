#include "EssentialsPause.h"

namespace fr {

PeerCheckPlan PlanPeerCheck(PeerCheck p_Check, bool p_Enabled, bool p_WasActive, bool p_WasPaused,
                            bool p_RandomizerActive) {
    PeerCheckPlan s_Plan;

    if (p_Check == PeerCheck::EngineInitialized) {
        // Nothing has run yet, so nothing to put back. Not enabled: no LoadScene check follows, so a disabled
        // Essentials starts its update check here, or not at all; it never writes last_active.
        s_Plan.active = p_Enabled && !p_RandomizerActive;
        s_Plan.paused = p_RandomizerActive;
        s_Plan.startUpdates = !p_Enabled && !p_RandomizerActive;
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
    s_Plan.writeLastActive = true;
    s_Plan.startUpdates = true;
    return s_Plan;
}

std::string_view UpdateCheckWaitText(bool p_Enabled, bool p_Paused) {
    if (p_Paused)
        return p_Enabled ? "the check starts when Freelancer Essentials is active"
                         : "no check this session: Freelancer Essentials is paused while Freelancer Randomizer is "
                           "active";

    return p_Enabled ? "the check starts at the first scene load" : "the check starts as the game finishes starting";
}

} // namespace fr
