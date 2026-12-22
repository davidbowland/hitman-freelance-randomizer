#pragma once

// Another edition's DLL in this process: Freelancer Essentials looks for the Randomizer (an active one pauses it),
// Backup Investigations and Loud Footsteps do too (an active one handles Freelancer) and for the small edition whose
// update card goes before theirs, and the Randomizer looks for the editions whose settings it copies. Any thread.

#include "Edition.h"

#include <filesystem>
#include <optional>

struct PeerModule {
    bool loaded = false;
    std::filesystem::path path;           // GetModuleFileNameW of the loaded module; empty when not loaded
    std::optional<bool> randomizerActive; // FrRandomizerActive's answer; empty when not loaded or not exported
};

// p_Other's DLL (its modName, "FreelancerRandomizer.dll") in this process: the name with GetModuleHandleExW
// (case-insensitive, also under Proton), then its file path, spelled as on disk
// (fr::OnDiskName). For the Randomizer, also GetProcAddress(module, "FrRandomizerActive").
PeerModule FindPeer(fr::Edition p_Other);
// The loaded Randomizer's FrRandomizerCardsDone answer (whether its notice cards of this session are over,
// fr::SessionCardsDone); empty when it isn't loaded or has no such export (a release from before it). Without
// FindPeer's file lookup: a paused Essentials asks every frame while its card waits.
std::optional<bool> PeerRandomizerCardsDone();
