// The pin detours: each hands the signal to the mod's features that watch pins (Mod::Lists), until one blocks it. And
// the activation detour, which hands each entity to all that watch activations.

#include "FreelancerMod.h"

#include "FeatureRun.h"
#include "SceneStage.h"

// Hot path: every output pin signal in the game, on several threads. With nothing armed, one virtual call and a relaxed
// load per entry, with nothing allocated or locked. m_Lists is complete before the detour is added and never changes.
DEFINE_PLUGIN_DETOUR(FreelancerMod, bool, SignalOutputPin, ZEntityRef entity, uint32_t pinId, const ZObjectRef& data) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    // Paused (or before the first check): the signal passes untouched.
    if (!m_Active.load(std::memory_order_relaxed))
        return HookResult<bool>(HookAction::Continue());

    // A blocked signal returns early: the engine skips the pin and its connections.
    if (fr::RunUntilBlocked<Feature>(
            m_Lists.outputPins, [](const Feature& p_Feature) { return p_Feature.OutputPinsOn(); },
            [&](Feature& p_Feature) { return p_Feature.OnOutputPin(entity, pinId, data); }))
        return HookResult<bool>(HookAction::Return(), false);

    return HookResult<bool>(HookAction::Continue());
}

// Added by EnsureInputPin when a feature needs input pins. As hot, and run the same way.
DEFINE_PLUGIN_DETOUR(FreelancerMod, bool, SignalInputPin, ZEntityRef entity, uint32_t pinId, const ZObjectRef& data) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    if (!m_Active.load(std::memory_order_relaxed))
        return HookResult<bool>(HookAction::Continue());

    if (fr::RunUntilBlocked<Feature>(
            m_Lists.inputPins, [](const Feature& p_Feature) { return p_Feature.InputPinsOn(); },
            [&](Feature& p_Feature) { return p_Feature.OnInputPin(entity, pinId, data); }))
        return HookResult<bool>(HookAction::Return(), false);

    return HookResult<bool>(HookAction::Continue());
}

// Added by EnsureActivateEntity when a feature watches activations: every entity the game activates, on any thread,
// before the engine's own activation runs.
DEFINE_PLUGIN_DETOUR(FreelancerMod, void, ZEntityManager_ActivateEntity, ZEntityManager* /*th*/, ZEntityRef* entity,
                     void* /*a3*/) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    if (!m_Active.load(std::memory_order_relaxed))
        return HookResult<void>(HookAction::Continue());

    // These catch everything themselves.
    fr::RunAll<Feature>(m_Lists.activations, [&](Feature& p_Feature) {
        if (p_Feature.ActivationsOn())
            p_Feature.OnActivateEntity(entity);
    });

    return HookResult<void>(HookAction::Continue());
}

std::string FreelancerMod::StageLabel() const {
    const int s_Stage = m_Stage.load(std::memory_order_relaxed);

    if (s_Stage < 0)
        return "no loading stage yet";

    return fmt::format("{} ({})", StageName(static_cast<ESceneLoadingStage>(s_Stage)), s_Stage);
}
