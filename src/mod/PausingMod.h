#pragma once

// A mod whose features Freelancer Randomizer has too, so it pauses while an active one is loaded: it changes nothing
// until the Randomizer is gone, and its window says why. Freelancer Essentials and Personalized Timers.

#include "EditionPeers.h"
#include "Mod.h"
#include "PeerPause.h"

#include <atomic>

class PausingMod : public Mod {
public:
    // p_LogName: the prefix of its log lines ("essentials").
    PausingMod(FreelancerMod& p_Core, const char* p_LogName);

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
    const char* const m_LogName;
    // Game thread: the last check that succeeded (false: none yet, and until one does the mod doesn't run).
    bool m_Checked = false;
    PeerModule m_Peer;
    fr::PeerCheckPlan m_Plan;
    // The Randomizer found is a release from before Freelancer Essentials (no FrRandomizerActive export), so it can't
    // say whether it is on: the callout says to update it. Any thread.
    std::atomic<bool> m_PeerOutdated = false;
};
