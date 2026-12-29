// The pin detours: each hands the call to the features that watch it (each checks its own switch first), the
// edition's at their places between the shared ones (EditionHooks::PinStep). The edition's blueprint factory and
// activation detours are its own (RandomizerParts.cpp).

#include "FreelancerMod.h"

#include "SceneStage.h"

// Hot path: every output pin signal in the game. With nothing armed, a few
// relaxed loads, with nothing allocated. m_Qol, empty in an edition without the shared features,
// is set before the detour is added.
DEFINE_PLUGIN_DETOUR(FreelancerMod, bool, SignalOutputPin, ZEntityRef entity, uint32_t pinId, const ZObjectRef& data) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    // Freelancer Essentials paused (or before its first check): the signal passes untouched.
    if (!m_Active.load(std::memory_order_relaxed))
        return HookResult<bool>(HookAction::Continue());

    // First: the Arrange Meeting fix sees a signal even when a feature below blocks it.
    if (m_Qol && m_Qol->m_Meeting.PinsOn())
        m_Qol->m_Meeting.OnPin(entity, pinId, false);

    // The campaign reset log.
    if (m_Edition)
        m_Edition->OnOutputPin(entity, pinId, data, PinStep::OutAfterMeeting);

    // holster_long_melee: a weapon on its way into a hand. Before the features that can block a signal.
    if (m_Qol && m_Qol->m_BackAttach.PinsOn())
        m_Qol->m_BackAttach.OnOutputPin(entity, pinId);

    // A blocked signal returns early: the engine skips the pin and its connections.
    if (m_Qol && m_Qol->m_Coin.PinsOn() && m_Qol->m_Coin.OnOutputPin(entity, pinId))
        return HookResult<bool>(HookAction::Return(), false);

    if (m_Edition && m_Edition->OnOutputPin(entity, pinId, data, PinStep::OutAfterCoin))
        return HookResult<bool>(HookAction::Return(), false);

    // waive_death_penalty: the charge for a death 47 did not cause (DeathPenalty.h).
    if (m_Qol && m_Qol->m_DeathPenalty.PinsOn() && m_Qol->m_DeathPenalty.OnOutputPin(entity, pinId, data))
        return HookResult<bool>(HookAction::Return(), false);

    if (m_Edition && m_Edition->OnOutputPin(entity, pinId, data, PinStep::OutAfterDeathPenalty))
        return HookResult<bool>(HookAction::Return(), false);

    // Before the engine passes the signal on: the fishing selector's weights are set before its Pick.
    if (m_Qol && m_Qol->m_Fishing.PinsOn())
        m_Qol->m_Fishing.OnOutputPin(entity, pinId);

    // An item bought from the supplier on its way into the ICA Briefcase ("Purchased item actions"): noted in the item
    // ledger whatever the settings, and judged for the notice with pickup_notice on.
    if (m_Qol && m_Qol->m_Ownership.BriefcasePinsOn())
        m_Qol->m_Ownership.OnOutputPin(entity, pinId, data);

    // The hand-out: "Inventory items" hands 47 his saved items (the item ledger, the free items' wait, the stored
    // InventoryItems' heal).
    if (m_Qol && m_Qol->m_Ownership.HandoutPinsOn())
        m_Qol->m_Ownership.OnHandoutPin(entity, pinId, data);

    if (m_Edition)
        m_Edition->OnOutputPin(entity, pinId, data, PinStep::OutAfterFishing);

    // sick_spot_kills: a watched vomit spot's pins, log only.
    if (m_Qol && m_Qol->m_SickSpots.PinsOn())
        m_Qol->m_SickSpots.OnOutputPin(entity, pinId, data);

    return HookResult<bool>(HookAction::Continue());
}

// Added by EnsureDetours when a feature needs input pins. Hot: one relaxed
// load each when none is armed; when armed, a pointer lookup per pin.
DEFINE_PLUGIN_DETOUR(FreelancerMod, bool, SignalInputPin, ZEntityRef entity, uint32_t pinId, const ZObjectRef& data) {
    (void)p_Hook; // declared by DEFINE_PLUGIN_DETOUR
    if (!m_Active.load(std::memory_order_relaxed))
        return HookResult<bool>(HookAction::Continue());

    // First: the Arrange Meeting fix sees a signal even when a feature below blocks it.
    if (m_Qol && m_Qol->m_Meeting.PinsOn())
        m_Qol->m_Meeting.OnPin(entity, pinId, true);

    // The free items: a given item's push or remove on the mission's "Inventory items" is skipped (never saved).
    if (m_Qol && m_Qol->m_FreeItems.InputPinsOn() && m_Qol->m_FreeItems.OnInputPin(entity, pinId, data))
        return HookResult<bool>(HookAction::Return(), false);

    if (m_Edition && m_Edition->OnInputPin(entity, pinId, data, PinStep::InAfterMeeting))
        return HookResult<bool>(HookAction::Return(), false);

    if (m_Qol && m_Qol->m_Fishing.PinsOn())
        m_Qol->m_Fishing.OnInputPin(entity, pinId);

    if (m_Edition)
        m_Edition->OnInputPin(entity, pinId, data, PinStep::InAfterFishing);

    return HookResult<bool>(HookAction::Continue());
}

std::string FreelancerMod::StageLabel() const {
    const int s_Stage = m_Stage.load(std::memory_order_relaxed);

    if (s_Stage < 0)
        return "no loading stage yet";

    return fmt::format("{} ({})", StageName(static_cast<ESceneLoadingStage>(s_Stage)), s_Stage);
}
