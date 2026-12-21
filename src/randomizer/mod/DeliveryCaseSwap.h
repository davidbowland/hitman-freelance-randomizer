#pragma once

// random_loadout_briefcase_chance in the game (picked in randomizer/core/CaseModels.h):
// a container's resource requested and held until the scene clears, and an
// ItemSpawner's key (by default the evergreen_setup "Briefcase" spawner's)
// pointed at it, then back at the ICA Briefcase.
// Called under RandomLoadout's lock; every engine read and write is guarded
// (ItemKeys.h).

#include "DeliveryCase.h"
#include "Guid.h"

#include <cstdint>
#include <string>
#include <string_view>

class ZEntityType;

class DeliveryCaseSwap {
public:
    // p_Spawner names the spawner in the log; by default the loadout's "Briefcase" ItemSpawner (a literal: kept as a
    // view).
    explicit DeliveryCaseSwap(std::string_view p_Spawner = "the \"Briefcase\" spawner") : m_Spawner(p_Spawner) {}

    // Requests the container's resource (a briefcase model, the bouquet or the bag: randomizer/core/CaseModels.h). A
    // key still swapped to another container is restored first.
    void Hold(const fr::DeliveryCaseInfo& p_Case);

    // Before the delivery's SetItem: the resource is loaded (else *p_Why says how far it got).
    bool Ready(const fr::DeliveryCaseInfo& p_Case, std::string* p_Why) const;

    // Points the spawner's m_rMainItemKey at the container. True when it reads back; *p_Why says what happened.
    bool Swap(ZEntityType** p_Spawner, const fr::DeliveryCaseInfo& p_Case, std::string* p_Why);

    bool Swapped() const { return m_Key != nullptr; }

    // Writes the key's own item back (in the scene that swapped it). Logged with p_When. When that does not read back
    // (or Swap's rollback fails), no Forget ever releases that container's resource this session.
    void Restore(const char* p_When);

    // At a scene load or clear: forgets the key without a write (the scene's entities go) and drops the resource
    // (unless a key may still name it: see Restore).
    void Forget();

private:
    std::string_view m_Spawner;
    const fr::DeliveryCaseInfo* m_Held = nullptr; // static data (CaseModels)
    int32_t m_Index = -1;                         // the held resource's index
    ZEntityType** m_Key = nullptr;
    fr::Guid m_Original {};
    const fr::DeliveryCaseInfo* m_Swapped = nullptr;
};
