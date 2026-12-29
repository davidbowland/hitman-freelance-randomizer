#pragma once

// evergreen_setup's lists of the player's items, which the mission saves in its CpdSet: "Inventory items"
// (InventoryItems: it also hands 47 his packed items at a mission's start), "Persistent items" (the gear wall) and
// "Transient items" (the tool case). Their ZRepositoryID pins, sent and read guarded, and the scope that marks this
// mod's own signals on "Inventory items", so the input-pin guards (the free items' save guard) let them through.

#include "Guid.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

class ZEntityType;
class ZObjectRef;

inline constexpr uint64_t kInventoryItemsId = 0xedcffb1b8d7c1847;  // "Inventory items" (InventoryItems)
inline constexpr uint64_t kPersistentItemsId = 0xd651a1ce428435be; // "Persistent items" (PersistentItems)
inline constexpr uint64_t kTransientItemsId = 0x5c76b8b6f24f80ba;  // "Transient items" (TransientItems)

// The rounds of signals from a mission's exit until its save (putting gear away, GearReturn.h, and the Randomizer's
// hand-out guard): one this often in game time, or after this many frames (game time may stand still at the exit), and
// at most this many.
inline constexpr double kExitRoundEverySeconds = 0.5;
inline constexpr uint32_t kExitRoundEveryTicks = 30;
inline constexpr size_t kExitRoundMax = 120;

// A ZRepositoryID signal on an input pin (PushRepositoryId, RemoveRepositoryId), as the game's "Add inventory item"
// channel sends it.
struct RepoIdSignal {
    ZEntityType** entity;
    uint32_t pin;
    fr::Guid id;
};

// Returns 0, or the fault code.
uint32_t SafeSignalRepoId(const RepoIdSignal* p_Args);

// A ZRepositoryID pin payload's id (p_Type: ZRepositoryID's STypeID), or
// empty with *p_Why.
std::optional<fr::Guid> RepoIdPayload(const ZObjectRef& p_Data, const void* p_Type, std::string* p_Why);

// While one is alive (on any thread), "Inventory items" signals are this mod's own: every RemoveRepositoryId the mod
// sends on the list is sent inside one, and the guards let it through.
class OwnListSignal {
public:
    OwnListSignal();
    ~OwnListSignal();
    OwnListSignal(const OwnListSignal&) = delete;
    OwnListSignal& operator=(const OwnListSignal&) = delete;

    static bool Active();
};
