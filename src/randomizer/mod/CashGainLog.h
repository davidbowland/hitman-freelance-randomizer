#pragma once

// Logs each rise of 47's merces in a Freelancer mission, whatever paid it ("merces gain:" lines under log_money; no
// setting of its own, and it doesn't need loot_amounts). At eLoading_SceneStarted the entity that holds what 47 has is
// looked up in the evergreen_setup brick; from eLoading_ScenePlaying on, every frame reads its number, guarded. Only
// reads: nothing in the engine is written. The entry points catch everything.

#include "Feature.h"
#include "CashGain.h"

#include <Glacier/ZScene.h>

#include <cstdint>

class CashGainLog final : public Feature {
public:
    // Game thread, from the SetLoadingStage detour.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;

    // Game thread, at a scene clear: the scene's address is forgotten.
    void OnSceneClear(const SceneClear&) noexcept override { Forget(); }

    // Game thread, every play-mode frame (they start before eLoading_ScenePlaying).
    void OnFrame(double) noexcept override;

private:
    // Gains logged in one mission.
    static constexpr int kMaxGains = 200;

    void Find(ZEntitySceneContext* p_Context);
    void Read();
    void Forget() noexcept;

    uintptr_t m_Address = 0; // the number's storage; 0: nothing to read
    bool m_Playing = false;
    bool m_Watching = false; // the first read was made
    fr::CashGainTracker m_Gains {kMaxGains};
};
