#pragma once

// The effective-value check (probe C; probe_effective_values, "Verify the AI
// uses the mod's difficulty", off by default): the only check that the engine's AI uses the
// difficulty values the mod writes (the AI dials, the footstep ranges). In a
// Freelancer mission it spawns the game's own ZDifficultyParameterReaderEntity
// under the scene, one fresh reader per parameter at scene playing, 5 s and
// 30 s of play (never while the scene loads: nothing is spawned then), sets
// its m_eParameter, signals GetFloat and logs the FloatValue it outputs:
// "effective value at <moment>: <parameter> = <value> (<what the mission
// wrote>)". docs/research/removed-probes.md says what it found (P1: built-in
// values pro.repo cannot reach). Readers read EDifficultyParameter values
// only: the guard senses (sensor dials, ZSharedSensorDef floats) are not
// covered. After the first fault in a spawn, property write or signal it stops
// for the session.

#include "Feature.h"
#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

class ZObjectRef;

class EffectiveValues final : public Feature {
public:
    // What the mission did to a parameter (pro.repo writes, entity values), for the log line.
    using WrittenText = std::function<std::string(int32_t)>;

    // At config load.
    void Configure(bool p_On) { m_On = p_On; }
    bool On() const { return m_On; }

    // At init (game thread).
    void SetWrittenText(WrittenText p_Text) { m_WrittenText = std::move(p_Text); }

    // Game thread, at eLoading_ScenePlaying: a Freelancer mission spawns the first moment's readers.
    void OnScenePlaying(ZEntitySceneContext* p_Context, bool p_IsMission) noexcept;

    // Game thread, every play-mode frame: the later moments and the reports.
    void OnFrame(double p_GameSeconds) noexcept override;

    // Game thread, at every LoadScene and scene clear: forgets the readers.
    void Reset() noexcept;
    void OnSceneClear(const SceneClear&) noexcept override { Reset(); }

    // Hot path (the SignalOutputPin detour): one relaxed load while no reader is out.
    bool OutputPinsOn() const noexcept override { return m_Watching.load(std::memory_order_relaxed); }

    // Any thread: a FloatValue output of one of the spawned readers.
    bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept override;

private:
    static constexpr int kMoments = 3; // scene playing, 5 s, 30 s
    static constexpr int kParamCount = 4;

    // One spawned reader per parameter and moment (slot moment * kParamCount
    // + parameter index), so a late output from one moment's reader can never
    // be taken for another's.
    struct Slot {
        int32_t param = 0;
        ZEntityRef ref;                              // game thread
        std::atomic<ZEntityType**> entity {nullptr}; // matched by the pin hook
        std::atomic<bool> got {false};
        std::atomic<uint32_t> bits {0};
        bool reported = false;
    };

    void Spawn(int p_Moment, ZEntitySceneContext* p_Context);
    void Report(int p_Moment, bool p_Final);
    void Disable();

    bool m_On = false;
    WrittenText m_WrittenText;
    bool m_Armed = false;    // game thread: this mission's moments are still to come
    bool m_Disabled = false; // a spawn, property write or signal faulted: off for the session
    double m_Elapsed = 0.0;  // s of play
    std::array<Slot, kMoments * kParamCount> m_Slots;
    std::array<bool, kMoments> m_MomentDone {};
    int m_ReportMoment = -1; // a moment whose final report is pending
    double m_ReportAt = 0.0; // s of play of that report
    std::atomic<bool> m_Watching {false};
    std::atomic<bool> m_DataFaultLogged {false};
};
