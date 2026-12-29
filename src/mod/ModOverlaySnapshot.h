#pragma once

// What the overlay shows of the scene (FreelancerMod::OverlaySnapshot); the mod's Status tab gets the render
// thread's copy (Mod::DrawStatusTab).

#include <string>

struct ModOverlaySnapshot {
    bool enabled = true;
    std::string scene;
    std::string type;
    bool isMission = false;
    std::string status;           // short progress or problem line
    bool stageNotReached = false; // the mod was enabled after the game started (status says so)
};
