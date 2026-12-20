#pragma once

// Freelancer Essentials beside an active Freelancer Randomizer ("paused"): what one check for the Randomizer
// changes. FreelancerMod::CheckPeer finds the Randomizer (FindPeer, fr::PeerRandomizerActive), asks PlanPeerCheck,
// then applies the plan.

#include <cstdint>

namespace fr {

// When Essentials checks: at OnEngineInitialized and, when enabled, at the start of every LoadScene.
enum class PeerCheck : uint8_t {
    EngineInitialized, // decides whether Essentials runs (enabled) or starts its update check (disabled)
    FirstLoadScene,    // the session's first: every start-up mod has loaded by now
    LoadScene,         // a later one: a mod loaded or unloaded from the SDK's mod list
};

// What the plan does besides setting the state.
enum class PeerAction : uint8_t {
    None,
    Pause,  // Essentials was running: put back every change it made (FreelancerMod::PauseQol)
    Resume, // Essentials was paused and runs again: forget what the paused detours skipped
    Start,  // Essentials ran neither (an earlier check failed): forget what the skipped detours left, then run
};

struct PeerCheckPlan {
    bool active = false; // m_Active: the shared detours and frame update act
    bool paused = false; // m_Paused: the window shows the paused callout
    PeerAction action = PeerAction::None;
    bool writeLastActive = false; // [essentials] last_active (once per session; FreelancerMod keeps the once)
    bool startUpdates = false;    // the deferred update check (once per session; FreelancerMod keeps the once)
};

// p_Enabled: Essentials' "Mod enabled" (a disabled Essentials has no LoadScene check: such a check changes nothing).
// p_WasActive, p_WasPaused: the state before this check. p_RandomizerActive: fr::PeerRandomizerActive's answer.
PeerCheckPlan PlanPeerCheck(PeerCheck p_Check, bool p_Enabled, bool p_WasActive, bool p_WasPaused,
                            bool p_RandomizerActive);

} // namespace fr
