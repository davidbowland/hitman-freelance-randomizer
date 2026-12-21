#pragma once

// The other edition's DLL in this process: Freelancer Essentials looks for the Randomizer (an active one pauses it),
// and the Randomizer for Essentials (its migration). Any thread.

#include "Edition.h"

#include <filesystem>
#include <optional>

struct PeerModule {
    bool loaded = false;
    std::filesystem::path path;           // GetModuleFileNameW of the loaded module; empty when not loaded
    std::optional<bool> randomizerActive; // FrRandomizerActive's answer; empty when not loaded or not exported
};

// The other edition's DLL ("FreelancerRandomizer.dll" / "FreelancerEssentials.dll") in this process: the name
// with GetModuleHandleExW (case-insensitive, also under Proton), then its file path, spelled as on disk
// (fr::OnDiskName). For the Randomizer, also GetProcAddress(module, "FrRandomizerActive").
PeerModule FindPeer(fr::Edition p_Other);
