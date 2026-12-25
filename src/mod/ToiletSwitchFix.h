#pragma once

// New York toilet fix (new_york_toilet_fix, on by default): poisoned NPCs can use the toilet by the second-floor
// waiting lounge except while the job applicant is in that bathroom. What the level has, the ids and the plan are in
// core/ToiletSwitch.h.
//
// At eLoading_ScenePlaying of a Freelancer mission with scenario_raccoon.brick loaded, the toilet's switch, its
// trigger, the applicant and the toilet are looked up in that brick and their wiring is checked. Then the switch's
// m_eEvaluation is set to NONE through the engine's property setter, and nothing else is written: the engine works the
// switch out again at once, and from then on whenever the applicant comes or goes. With the setting off, the type goes
// back to ALL if the mod changed it on entities a restart kept.
//
// Lines: "New York toilet:" under log_ai_difficulty, with the setting on or off: one per level start, and one each time
// the toilet opens or closes (fr::kToiletMaxPlayLines a load). Every engine step is guarded, and every entry point
// catches everything.

#include "ToiletSwitch.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <shared_mutex>
#include <string>

class ToiletSwitchFix {
public:
    // At config load. A mission under way keeps what it loaded with.
    void Configure(bool p_On) { m_On = p_On; }

    // Game thread, from the SetLoadingStage detour.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept;

    // Game thread, at a scene clear: the toilet is no longer watched. The switch the mod changed is still remembered,
    // for a restart that keeps the entities.
    void OnSceneClear() noexcept;

    // Any thread: whether the output pin hook wants signals (one relaxed load).
    bool PinsOn() const noexcept { return m_PinsOn.load(std::memory_order_relaxed); }

    // Any thread, from the SignalOutputPin detour: the watched toilet opening or closing is logged.
    void OnOutputPin(const ZEntityRef& p_Entity, uint32_t p_PinId) noexcept;

private:
    // The entities whose values are read; null for one that wasn't found.
    struct Entities {
        ZEntityType** operation = nullptr;
        ZEntityType** enabled = nullptr;
        ZEntityType** reachable = nullptr;
        ZEntityType** open = nullptr; // "Enabled and reachable", the one whose pins are watched
    };

    void ScenePlaying(ZEntitySceneContext* p_Context);
    void StopWatching();
    static fr::ToiletValues ReadValues(const Entities& p_Entities);

    bool m_On = true;

    // Game thread: the switch the mod changed (fr::ToiletFixIsOurs), or null. Only compared, never read through.
    ZEntityType** m_Ours = nullptr;

    // This load's watch, under m_Mutex. The mutex is never held while the type is written: the write can fire pins on
    // the same thread, and their detour takes it.
    Entities m_Watched;
    std::string m_Scene;
    std::chrono::steady_clock::time_point m_PlayingAt {};

    std::shared_mutex m_Mutex;
    std::atomic<bool> m_PinsOn {false};
    std::atomic<uint32_t> m_PlayLines {0};
};
