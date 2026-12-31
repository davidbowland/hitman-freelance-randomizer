#pragma once

// A mod that pauses beside an active Freelancer Randomizer: what one check for the Randomizer changes.
// PausingMod::CheckActive finds the Randomizer (FindPeer, fr::PeerRandomizerActive), asks PlanPeerCheck and returns the
// state it plans; FreelancerMod::CheckActive stores that state and, when a running mod is now paused, calls OnPaused.

#include "PeerCheck.h"

#include <cstdint>
#include <string_view>

namespace fr {

// What the plan does besides setting the state.
enum class PeerAction : uint8_t {
    None,
    Pause,  // the mod was running: put back every change it made (Mod::OnPaused)
    Resume, // the mod was paused and runs again: forget what the paused detours skipped
    Start,  // the mod was neither running nor paused (an earlier check failed): forget what the skipped detours left,
            // then run
};

struct PeerCheckPlan {
    bool active = false; // m_Active: the shared detours and frame update act
    bool paused = false; // m_Paused: the window shows the paused callout
    PeerAction action = PeerAction::None;
};

// p_Enabled: the mod's own "Mod enabled" (a disabled mod has no LoadScene check: such a check changes nothing).
// p_WasActive, p_WasPaused: the state before this check. p_RandomizerActive: fr::PeerRandomizerActive's answer.
PeerCheckPlan PlanPeerCheck(PeerCheck p_Check, bool p_Enabled, bool p_WasActive, bool p_WasPaused,
                            bool p_RandomizerActive);

// The paused window's callout (PausingMod::DrawPausedNote): a heading, then one or two paragraphs. Each mod has its
// own words.
struct PausedCalloutCopy {
    std::string_view title;
    std::string_view body;      // why the mod is paused and how to use it instead
    std::string_view uninstall; // when it isn't needed beside the Randomizer, and how to uninstall it; empty: not shown
};

} // namespace fr
