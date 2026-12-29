#pragma once

// Item resources (an item's template, by pro.repo's Runtime id): held while something spawns from them. The
// investigation helpers' templates (InvestigationFeatures) and, in the Randomizer, the supply crates (CrateGuns) and
// the loadout's delivery container (DeliveryCaseSwap). Every raw engine read follows the guard pattern in Guard.h.

#include <Common.h> // DWORD

#include <cstdint>
#include <string>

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
// "index N, valid (loaded), data present, 2 references", or why not.
std::string ResourceText(int32_t p_Index);
