#pragma once

// Freelancer Essentials beside an active Freelancer Randomizer ("paused"): what one check for the Randomizer
// changes. FreelancerMod::CheckPeer finds the Randomizer (FindPeer, fr::PeerRandomizerActive), asks PlanPeerCheck,
// then applies the plan.

#include <cstdint>
#include <string_view>

namespace fr {

// When Essentials checks: at OnEngineInitialized and, when enabled, at the start of every LoadScene. At a normal
// start the game's first LoadScene (the main menu) can come before OnEngineInitialized; a mod loaded from the SDK's
// mod list mid-session gets OnEngineInitialized right after Init, before any LoadScene.
enum class PeerCheck : uint8_t {
    EngineInitialized, // the session's first check: whether Essentials runs (enabled) or starts its update check
                       // (disabled)
    FirstLoadScene,    // the session's first LoadScene: every start-up mod has loaded by now
    LoadScene,         // a later check: a mod loaded or unloaded from the SDK's mod list
};

// The check OnEngineInitialized runs. p_SawLoadScene: a LoadScene check came first (a normal start), which already
// set the state, so OnEngineInitialized's is planned as a later check: it puts back or resumes on a change, instead
// of setting the state as if nothing had run.
PeerCheck EngineInitializedCheck(bool p_SawLoadScene);

// What the plan does besides setting the state.
enum class PeerAction : uint8_t {
    None,
    Pause,  // Essentials was running: put back every change it made (FreelancerMod::PauseQol)
    Resume, // Essentials was paused and runs again: forget what the paused detours skipped
    Start,  // Essentials was neither running nor paused (an earlier check failed): forget what the skipped detours
            // left, then run
};

struct PeerCheckPlan {
    bool active = false; // m_Active: the shared detours and frame update act
    bool paused = false; // m_Paused: the window shows the paused callout
    PeerAction action = PeerAction::None;
    bool startUpdates = false; // the deferred update check (once per session; FreelancerMod keeps the once)
};

// p_Enabled: Essentials' "Mod enabled" (a disabled Essentials has no LoadScene check: such a check changes nothing).
// p_WasActive, p_WasPaused: the state before this check. p_RandomizerActive: fr::PeerRandomizerActive's answer.
PeerCheckPlan PlanPeerCheck(PeerCheck p_Check, bool p_Enabled, bool p_WasActive, bool p_WasPaused,
                            bool p_RandomizerActive);

// check_for_updates turned on before this session's deferred update check began: when that check starts, for the
// log line, by Essentials' state (p_Enabled: its "Mod enabled"; p_Paused: m_Paused). Paused and enabled: once it is
// active (a scene load that finds no active Randomizer). Paused and disabled: not this session (a disabled Essentials
// has no LoadScene check). Enabled and not paused: the first scene load. Disabled and not paused: as the game
// finishes starting (the OnEngineInitialized check).
std::string_view UpdateCheckWaitText(bool p_Enabled, bool p_Paused);

// The paused window's callout (FreelancerMod::DrawPausedPane): a heading, then two paragraphs.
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
