#pragma once

// A mod whose features the newest Freelancer Randomizer has too, so it pauses while an active one is loaded: it changes
// nothing until the Randomizer is gone, and its window says why. Freelancer Essentials and Personalized Timers.

#include "EditionPeers.h"
#include "Mod.h"
#include "PeerPause.h"

#include <atomic>

// The mod's own words in PausingMod's log lines.
struct PausingLogWords {
    const char* prefix;  // of every line
    const char* onPause; // what happens to its changes when it pauses while running
    const char* why;     // why it is paused, in brackets
};

class PausingMod : public Mod {
public:
    PausingMod(FreelancerMod& p_Core, const PausingLogWords& p_Words);

    // The features wait for the first check (the first LoadScene or OnEngineInitialized, whichever comes first).
    ActiveState StartState() const override { return {.active = false, .paused = false}; }
    // Finds the Randomizer (FindPeer) and asks fr::PlanPeerCheck what that changes.
    ActiveState CheckActive(fr::PeerCheck p_Check, ActiveState p_Now) override;
    void OnActiveChecked(fr::PeerCheck p_Check, ActiveState p_Now) override;
    void OnActiveCheckFailed(const char* p_What, ActiveState p_Now) override;
    void DrawPausedNote() override;

protected:
    // Every feature's scene clear, without restores: called when the mod runs again, for the scene clears the skipped
    // detours missed. The mod's OnPaused calls it too. Game thread.
    virtual void ForgetScene() = 0;
    // The paused callout's words. p_OlderRandomizer: the Randomizer found has no FrRandomizerActive export. Render
    // thread.
    virtual fr::PausedCalloutCopy PausedCallout(bool p_OlderRandomizer) const = 0;

    FreelancerMod& m_Core;

private:
    const PausingLogWords m_Words;
    // Game thread: the last check that succeeded (false: none yet, and until one does the mod doesn't run).
    bool m_Checked = false;
    PeerModule m_Peer;
    fr::PeerCheckPlan m_Plan;
    // The Randomizer found is a release from before Freelancer Essentials (no FrRandomizerActive export), so it can't
    // say whether it is on: the callout says to update it. Any thread.
    std::atomic<bool> m_PeerOutdated = false;
};
