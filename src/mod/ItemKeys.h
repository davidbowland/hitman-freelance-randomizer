#pragma once

// Item keys (ZItemRepositoryKeyEntity::m_RepositoryId: the item an item
// spawner spawns) and item resources (an item's template, by pro.repo's
// Runtime id), shared by the supply crates (CrateGuns), the loadout's
// delivery container (DeliveryCaseSwap) and the investigation helpers'
// templates (InvestigationFeatures). Every raw engine read and write follows
// the guard pattern in Guard.h.

#include "Guid.h"

#include <Common.h> // DWORD

#include <cstdint>
#include <optional>
#include <string>

class ZEntityType;

// A key's m_RepositoryId (the SDK offset), or empty.
std::optional<fr::Guid> KeyItem(ZEntityType** p_Key);

// Sets a key's item: SetProperty, else the 16 bytes straight into the
// property's storage. True when it reads back; *p_How says which way took.
bool WriteKeyItem(ZEntityType** p_Key, const fr::Guid& p_Item, std::string* p_How);

// GetResourcePtr for the item's runtime resource id; the reference it takes is
// kept in *p_Index (-1 when none): drop it with SafeRelease.
DWORD SafeAcquire(uint64_t p_Rid, int32_t* p_Index);
DWORD SafeRelease(int32_t p_Index);

struct ResourceState {
    uint64_t rid;
    int32_t status; // RESOURCE_STATUS_*
    void* data;     // the resource's data (a template's factory), or null
    long refs;
};

DWORD SafeResourceState(int32_t p_Index, ResourceState* p_Out);
// True when the resource at the index is the one asked for and loaded.
bool ResourceLoaded(int32_t p_Index, uint64_t p_Rid);
// "index N, valid (loaded), data present, 2 references", or why not.
std::string ResourceText(int32_t p_Index);
