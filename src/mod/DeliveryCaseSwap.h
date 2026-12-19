#pragma once

// random_loadout_bouquet_chance and random_loadout_bag_chance in the game
// (rolled in core/DeliveryCase.h): the Flower
// Bouquet's or Small Leather Bag's resource requested at the plan and held
// until the scene clears, and the evergreen_setup "Briefcase" spawner's key
// pointed at it for one delivery, then back at the ICA Briefcase. Called
// under RandomLoadout's lock; every engine read and write is guarded
// (ItemKeys.h).

#include "DeliveryCase.h"
#include "Guid.h"

#include <cstdint>
#include <optional>
#include <string>

class ZEntityType;

class DeliveryCaseSwap {
public:
    // At the plan: requests the container's resource (the briefcase needs none).
    void Hold(fr::DeliveryCase p_Kind);
    // Any container by its info (probe_briefcase_models: the other briefcase models, core/CaseModels.h).
    void Hold(const fr::DeliveryCaseInfo& p_Case);

    // Before the delivery's SetItem: the resource is loaded (else *p_Why says how far it got).
    bool Ready(fr::DeliveryCase p_Kind, std::string* p_Why) const;
    bool Ready(const fr::DeliveryCaseInfo& p_Case, std::string* p_Why) const;

    // Points the spawner's m_rMainItemKey at the container. True when it reads back; *p_Why says what happened.
    bool Swap(ZEntityType** p_Spawner, fr::DeliveryCase p_Kind, std::string* p_Why);
    bool Swap(ZEntityType** p_Spawner, const fr::DeliveryCaseInfo& p_Case, std::string* p_Why);

    bool Swapped() const { return m_Key != nullptr; }

    // Writes the key's own item back (in the scene that swapped it). Logged with p_When.
    void Restore(const char* p_When);

    // At a scene load or clear: forgets the key without a write (the scene's entities go) and drops the resource.
    void Forget();

private:
    const fr::DeliveryCaseInfo* m_Held = nullptr; // static data (DeliveryCaseOf, CaseModels)
    int32_t m_Index = -1;                         // the held resource's index
    ZEntityType** m_Key = nullptr;
    fr::Guid m_Original {};
    const fr::DeliveryCaseInfo* m_Swapped = nullptr;
};
