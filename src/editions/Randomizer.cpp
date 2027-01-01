// The Freelancer Randomizer DLL's edition: the one per-edition source file it builds (Essentials builds
// src/editions/Essentials.cpp instead).

#include "Edition.h"
#include "RandomizerMod.h"
#include "RandomizerSettings.h"

#include <atomic>

namespace {

// What FrRandomizerActive answers: true until Init has read enabled, then that value (it takes effect only at a
// restart, so it holds for the session), and false once the mod is unloaded.
std::atomic<bool> g_RandomizerActive {true};
// What FrRandomizerCardsDone answers: false until the render thread finds the session's notice cards over.
std::atomic<bool> g_RandomizerCardsDone {false};

} // namespace

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Randomizer;
}

const fr::ModSettings& fr::BuiltSettings() {
    return fr::RandomizerSettings();
}

std::unique_ptr<Mod> MakeMod(FreelancerMod& p_Core) {
    return std::make_unique<RandomizerMod>(p_Core);
}

void fr::SetRandomizerActive(bool p_Active) {
    g_RandomizerActive.store(p_Active);
}

// The other mods ask this (FindPeer, any thread): true pauses Freelancer Essentials and Personalized Timers, and leaves
// Freelancer to the Randomizer in Backup Investigations and Loud Footsteps. A Randomizer from before Essentials has no
// such export, and counts as active.
extern "C" __declspec(dllexport) bool FrRandomizerActive() {
    return g_RandomizerActive.load();
}

void fr::SetRandomizerCardsDone(bool p_Done) {
    g_RandomizerCardsDone.store(p_Done);
}

// A paused Freelancer Essentials or Personalized Timers asks this (PeerRandomizerCardsDone, render thread) before it
// shows its update card: true once the Randomizer's notice cards of this session are over (fr::SessionCardsDone).
extern "C" __declspec(dllexport) bool FrRandomizerCardsDone() {
    return g_RandomizerCardsDone.load();
}
