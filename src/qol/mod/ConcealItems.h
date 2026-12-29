#pragma once

// What pro.repo says about how each item is carried, for the concealable mace (MaceConceal.h) and the long melee
// holster (MeleeHolster.h).

#include "Guid.h"
#include "Repository.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class ZString;

// One pro.repo item (an entry with an "InventoryCategoryIcon" key),
// copied out of engine memory by ScanConcealItems. The ZString pointers point into engine
// memory (the entry's ItemSize / HolsterAbility values, null when the key is
// missing or not a ZString) and are used only right after the scan.
struct RepoConcealEntry {
    fr::Guid guid;
    char title[80];
    char commonName[80];
    char icon[40];     // InventoryCategoryIcon
    char itemSize[48]; // ItemSize (a ZString), else empty
    char holster[48];  // HolsterAbility (a ZString), else empty
    int8_t canConceal; // HitmanCanConceal: 1 true, 0 false, -1 missing or not a bool
    int8_t frisked;    // IsCheckedWhenFrisked: the same
    ZString* itemSizeValue;
    ZString* holsterValue;
};

// One pass over every entry, collecting each entry with an "InventoryCategoryIcon" key (at most
// ProRepository::kMaxItemEntries). Same return and contract as ProRepository::ScanItems.
uint32_t ScanConcealItems(ProRepository& p_Repo, std::vector<RepoConcealEntry>& p_Out, size_t* p_Overflow,
                          size_t* p_Scanned);
