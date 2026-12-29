#pragma once

// The back attach points of long melee weapons (holster_long_melee; see qol/core/LongMeleeHolster.h). The game places a
// holstered weapon on 47's back by its ZHM5Item's m_PosBackAttach, which the templates of the weapons MeleeHolster
// makes holsterable leave empty: without one they stand upright, edge out. Each gets one as it comes into 47's hands.
//
// The attach point is an entity the weapon already has: the audio emitter of its VR close combat sounds, a child of the
// item art in every one of these templates. Only VR plays from it, so moving it changes nothing the player hears.

#include "Feature.h"
#include "Guid.h"

#include <Glacier/ZEntity.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <set>
#include <string>
#include <vector>

class ZHM5Item;

class BackAttach final : public Feature {
public:
    // The weapons to handle (MeleeHolster::Items); none turns this off. Game thread, or the destructor's empty set:
    // the frame update is unregistered by then. Touches no engine object.
    void SetItems(const std::set<fr::Guid>& p_Ids) noexcept;

    // Any thread, from the SignalOutputPin detour: one relaxed load, then a pin id check for most pins. A pin that an
    // item raises as it comes into a hand is queued for the next OnFrame.
    bool OutputPinsOn() const override { return m_On.load(std::memory_order_relaxed); }
    bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& /*p_Data*/) noexcept override;

    // Game thread, every frame: sets up the queued weapons that 47 now holds.
    void OnFrame(double) noexcept override;

    // Game thread: the items are gone.
    void OnSceneClear(const SceneClear&) noexcept override;

private:
    struct Pickup {
        ZEntityType** entity; // the weapon, or an entity above it that passes its pins on
        ZHM5Item* item;       // the same for all of them
        fr::Guid id;
    };

    void Fail(const fr::Guid& p_Id, const std::string& p_Why);

    std::atomic<bool> m_On {false};

    // Pickups to look at (m_QueueMutex).
    std::mutex m_QueueMutex;
    std::vector<Pickup> m_Queue;

    // Game thread.
    std::set<fr::Guid> m_Ids;
    std::set<fr::Guid> m_Failed; // the weapons whose failure this scene is logged
};
