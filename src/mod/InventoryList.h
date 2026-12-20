#pragma once

// evergreen_setup's "Inventory items" (InventoryItems): the list that hands 47 his packed items at a mission's start
// and holds what the mission saves as InventoryItems. Its ZRepositoryID pins, sent and read guarded, and the scope
// that marks this mod's own signals on it, so the input-pin guards (the free items' save guard) let them through.

#include "Guid.h"

#include <cstdint>
#include <optional>
#include <string>

class ZEntityType;
class ZObjectRef;

inline constexpr uint64_t kInventoryItemsId = 0xedcffb1b8d7c1847; // "Inventory items" (InventoryItems)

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
