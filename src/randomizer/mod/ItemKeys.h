#pragma once

// Item keys (ZItemRepositoryKeyEntity::m_RepositoryId: the item an item
// spawner spawns), shared by the supply crates (CrateGuns) and the loadout's
// delivery container (DeliveryCaseSwap). Every raw engine read and write follows
// the guard pattern in Guard.h.

#include "Guid.h"
#include "ItemResources.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

class ZEntityType;

// A key's m_RepositoryId (the SDK offset), or empty.
std::optional<fr::Guid> KeyItem(ZEntityType** p_Key);

// Sets a key's item: SetProperty, else the 16 bytes straight into the
// property's storage. True when it reads back; *p_How says which way took:
// kKeySetProperty (the engine ran the key's change handlers) or text for the
// log (a raw write runs none; a SetProperty that faulted may not have).
inline constexpr std::string_view kKeySetProperty = "SetProperty";
bool WriteKeyItem(ZEntityType** p_Key, const fr::Guid& p_Item, std::string* p_How);

// True when the resource at the index is the one asked for and loaded.
bool ResourceLoaded(int32_t p_Index, uint64_t p_Rid);
