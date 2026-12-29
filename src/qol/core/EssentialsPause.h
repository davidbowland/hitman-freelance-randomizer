#pragma once

// Freelancer Essentials beside an active Freelancer Randomizer ("paused"): what one check for the Randomizer
// changes. EssentialsMod::CheckActive finds the Randomizer (FindPeer, fr::PeerRandomizerActive), asks PlanPeerCheck and
// returns the state it plans; FreelancerMod::CheckActive stores that state and, when a running Essentials is now paused,
// calls OnPaused.

#include "PeerCheck.h"

#include <cstdint>
#include <string_view>

namespace fr {

// What the plan does besides setting the state.
enum class PeerAction : uint8_t {
    None,
    Pause,  // Essentials was running: put back every change it made (EssentialsMod::OnPaused)
    Resume, // Essentials was paused and runs again: forget what the paused detours skipped
    Start,  // Essentials was neither running nor paused (an earlier check failed): forget what the skipped detours
            // left, then run
};

struct PeerCheckPlan {
    bool active = false; // m_Active: the shared detours and frame update act
    bool paused = false; // m_Paused: the window shows the paused callout
    PeerAction action = PeerAction::None;
};

// p_Enabled: Essentials' "Mod enabled" (a disabled Essentials has no LoadScene check: such a check changes nothing).
// p_WasActive, p_WasPaused: the state before this check. p_RandomizerActive: fr::PeerRandomizerActive's answer.
PeerCheckPlan PlanPeerCheck(PeerCheck p_Check, bool p_Enabled, bool p_WasActive, bool p_WasPaused,
                            bool p_RandomizerActive);

// The paused window's callout (EssentialsMod::DrawPausedNote): a heading, then two paragraphs.
struct PausedCalloutCopy {
    std::string_view title;
    std::string_view body;      // why Essentials is paused and how to use it instead
    std::string_view uninstall; // that it isn't needed beside the Randomizer, and how to uninstall it
};
// p_OlderRandomizer: the Randomizer found is a release from before Essentials (loaded, no FrRandomizerActive
// export). It pauses Essentials even with its own Mod enabled off and copies nothing, so the body's way back says to
// update it or turn it off in the SDK's mod list instead of turning off its Mod enabled.
PausedCalloutCopy PausedCalloutText(bool p_OlderRandomizer);

} // namespace fr
