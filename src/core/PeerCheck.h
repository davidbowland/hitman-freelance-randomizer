#pragma once

// When a mod that may pause beside another one looks for it (Mod::CheckActive).

#include <cstdint>

namespace fr {

// At OnEngineInitialized and, when enabled, at the start of every LoadScene. At a normal start the game's first
// LoadScene (the main menu) can come before OnEngineInitialized; a mod loaded from the SDK's mod list mid-session gets
// OnEngineInitialized right after Init, before any LoadScene.
enum class PeerCheck : uint8_t {
    EngineInitialized,      // the session's first check: whether the mod runs (enabled) or is paused
    FirstLoadScene,         // the session's first LoadScene: every start-up mod has loaded by now
    LoadScene,              // a later check: a mod loaded or unloaded from the SDK's mod list
    EngineInitializedAgain, // OnEngineInitialized after a LoadScene check: planned as LoadScene
};

// The check OnEngineInitialized runs. p_SawLoadScene: a LoadScene check came first (a normal start), which already
// set the state, so OnEngineInitialized's is planned as a later check: it puts back or resumes on a change, instead
// of setting the state as if nothing had run.
constexpr PeerCheck EngineInitializedCheck(bool p_SawLoadScene) {
    return p_SawLoadScene ? PeerCheck::EngineInitializedAgain : PeerCheck::EngineInitialized;
}

} // namespace fr
