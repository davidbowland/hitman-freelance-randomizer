// The Freelancer Randomizer DLL's edition: the one per-edition source file it builds (Essentials builds
// src/editions/Essentials.cpp instead).

#include "Edition.h"
#include "RandomizerParts.h"
#include "RandomizerSettings.h"

#include <atomic>

namespace {

// What FrRandomizerActive answers: true until Init has read enabled, then that value (it takes effect only at a
// restart, so it holds for the session).
std::atomic<bool> g_RandomizerActive {true};
// What FrRandomizerCardsDone answers: false until the render thread finds the session's notice cards over.
std::atomic<bool> g_RandomizerCardsDone {false};

} // namespace

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Randomizer;
}

const fr::SettingsExtension* fr::BuiltSettingsExtension() {
    return &fr::RandomizerSettingsExtension();
}

// The Randomizer's features, behind the shared plugin's edition hooks.
std::unique_ptr<EditionHooks> MakeEditionHooks(FreelancerMod& p_Mod) {
    return std::make_unique<RandomizerParts>(p_Mod);
}

void fr::SetRandomizerActive(bool p_Active) {
    g_RandomizerActive.store(p_Active);
}

// Freelancer Essentials asks this (FindPeer, any thread): true pauses it. A Randomizer from before Essentials has no
// such export, and Essentials pauses for it too.
extern "C" __declspec(dllexport) bool FrRandomizerActive() {
    return g_RandomizerActive.load();
}

void fr::SetRandomizerCardsDone(bool p_Done) {
    g_RandomizerCardsDone.store(p_Done);
}

// A paused Freelancer Essentials asks this (PeerRandomizerCardsDone, render thread) before it shows its update card:
// true once the Randomizer's notice cards of this session are over (fr::SessionCardsDone).
extern "C" __declspec(dllexport) bool FrRandomizerCardsDone() {
    return g_RandomizerCardsDone.load();
}
