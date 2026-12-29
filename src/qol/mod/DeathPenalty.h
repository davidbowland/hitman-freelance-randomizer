#pragma once

// waive_death_penalty (on by default): in Freelancer missions, a non-target's death the game itself says 47 did not
// cause takes no Merces. The evergreen_setup poll that starts the charge has its PollTrue held back for that death
// (qol/core/DeathCharge.h has the chain and the rule); every other death is charged as always, and so is everything
// when an entity of the chain is not found. Each ruling is one "death penalty:" line under log_money.

#include "Feature.h"
#include "DeathCharge.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>

class ZActor;
class ZObjectRef;

class DeathPenalty final : public Feature {
public:
    // At config load: waive_death_penalty. Used from the next scene load.
    void Configure(bool p_On) { m_On = p_On; }

    // Game thread, from the SetLoadingStage detour.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;

    // Game thread, at a scene clear.
    void OnSceneClear(const SceneClear&) noexcept override;

    // Hot path: one relaxed load outside a mission.
    bool OutputPinsOn() const noexcept override { return m_PinsOn.load(std::memory_order_relaxed); }

    // Any thread, from the SignalOutputPin detour. True: block this signal (the charge).
    bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept override;

private:
    static constexpr size_t kMaxLines = 100; // rulings logged per load

    enum Role : size_t { kListener, kActorData, kPoll, kRoleCount };

    void Arm(ZEntitySceneContext* p_Context);
    void Disarm();
    bool Charge(); // under m_Mutex; true: waived

    bool m_On = true;
    std::atomic<bool> m_PinsOn {false};
    std::array<std::atomic<ZEntityType**>, kRoleCount> m_Watch {};

    std::mutex m_Mutex; // the rest
    fr::DeathCharge m_Charge;
    const ZActor* m_Actor = nullptr; // the last dead actor's interface, for the log
    std::string m_Unread;            // the last death's values that could not be read, for the log
    size_t m_Lines = 0;
};
