#include "PeerPause.h"

namespace fr {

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

    // No active Randomizer: the mod runs (the Randomizer was unloaded, or was never there).
    s_Plan.active = true;
    s_Plan.action = p_WasActive ? PeerAction::None : (p_WasPaused ? PeerAction::Resume : PeerAction::Start);
    return s_Plan;
}

} // namespace fr
