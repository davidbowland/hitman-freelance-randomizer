#pragma once

// Gear slots: how many the safehouse gives the player (gear_slots in Freelancer Essentials, random_gear_slots in the
// Randomizer; by default only the Randomizer holds a number). The numbers are in qol/core/GearSlots.h, when to write in
// qol/core/GearSlotHold.h. Lines: "gear slots:" under log_safehouse.
//
// In the Freelancer safehouse, at eLoading_SceneStarted, two entities are looked up by sub-entity id in the safehouse
// brick: "Gear capacity total" (its m_nValue is the limit) and "HUD". The game sets the total to its own number between
// eLoading_SceneActivated and eLoading_ScenePlaying, and may again when an upgrade is earned, so every frame reads it
// and writes the wanted number whenever it differs. Once the scene is playing, a write that didn't fault, or giving up
// on the hold, is followed by "HUD" UpdateBoth, which shows the total and sends GearSlotsTotal; the game sends that
// itself after loading. Nothing is found or written in missions. Every engine read and write is guarded; the entry
// points catch everything.

#include "Feature.h"
#include "GearSlotHold.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <cstdint>
#include <optional>

class GearSlotTotal final : public Feature {
public:
    // At config load. A visit under way keeps its number.
    void Configure(bool p_On) { m_On = p_On; }

    // Game thread: the number to hold, or empty when it isn't known (the game's stays). Only recorded here, so it may
    // be called from inside the game's own code; the next Tick writes it. p_Why, for the log: a string literal.
    void SetWanted(std::optional<int32_t> p_Slots, const char* p_Why) {
        m_Wanted = p_Slots;
        m_Why = p_Why;
    }

    // Game thread, from the SetLoadingStage detour.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;

    // Game thread, at a scene clear: logs the visit's summary and forgets it.
    void OnSceneClear(const SceneClear&) noexcept override;

    // Freelancer Essentials pausing (game thread) or the mod unloading (any thread, after the frame update is
    // removed): forgets the scene and writes nothing.
    void Restore(const char* p_Why) noexcept override;

    // Game thread, every play-mode frame (they start before eLoading_ScenePlaying).
    void Tick() noexcept;

private:
    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context);
    void Find(ZEntitySceneContext* p_Context);
    void Hold(int32_t p_Wanted);
    void Write(int32_t p_From, int32_t p_Wanted);
    void Refresh();
    void Reset();

    bool m_On = false;
    std::optional<int32_t> m_Wanted;
    const char* m_Why = "not known yet";

    // This visit.
    ZEntityType** m_Total = nullptr; // null: nothing to hold
    uintptr_t m_Address = 0;         // m_Total's m_nValue
    ZEntityType** m_Hud = nullptr;
    bool m_Playing = false;
    std::optional<int32_t> m_Held; // the last number held
    fr::GearSlotHold m_Hold;
};
