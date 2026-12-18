#pragma once

// Guarded raw reads of the game's keyword manager (ZGameKeywordManager), shared by the legal sniper rifles and the
// suspect look marks. WalkNodes and CopyZStringText dereference engine memory: call them only from a noinline worker
// behind a guard (Guard.h).

#include "Guard.h"

#include "../core/KeywordHolders.h"

#include <stdexcept> // THashMap.h throws std::out_of_range without including it

#include <Glacier/ZGameKeywordManager.h>
#include <Glacier/ZString.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

constexpr size_t kMaxKeywordNames = 8'192;
constexpr size_t kMaxMapNodes = 400'000;   // nodes one map walk visits at most
constexpr uint32_t kMaxBuckets = 1u << 22; // a bucket count above this is implausible
constexpr size_t kKeywordChars = 100;

inline void CopyZStringText(const ZString& p_String, char* p_Out, size_t p_Capacity) {
    const size_t s_Length = std::min<size_t>(p_String.size(), p_Capacity - 1);

    if (s_Length > 0)
        std::memcpy(p_Out, p_String.c_str(), s_Length);

    p_Out[s_Length] = '\0';
}

// Every node of a THashMap / THashSet (SHashMapInfo / SHashSetInfo: buckets of
// node indices, each node chaining to the next), visiting p_Visit(node data).
// A visitor that returns bool stops the walk by returning false.
// False when the walk was cut short (implausible bucket count, too many nodes,
// a visitor that said stop).
template <class TInfo, class TVisit>
bool WalkNodes(const TInfo& p_Info, TVisit&& p_Visit) {
    if (p_Info.m_nBuckets > kMaxBuckets)
        return false;

    size_t s_Steps = 0;

    for (uint32_t b = 0; b < p_Info.m_nBuckets; ++b) {
        uint32_t s_Index = p_Info.m_pBuckets[b];

        while (s_Index != UINT32_MAX) {
            if (++s_Steps > kMaxMapNodes)
                return false;

            const auto& s_Node = p_Info.m_pNodes[s_Index];
            if constexpr (std::is_same_v<decltype(p_Visit(s_Node.m_data)), bool>) {
                if (!p_Visit(s_Node.m_data))
                    return false;
            }
            else {
                p_Visit(s_Node.m_data);
            }
            s_Index = static_cast<uint32_t>(s_Node.m_iNext);
        }
    }

    return true;
}

struct KeywordNamesOut {
    bool noManager;
    bool capped;
    uint32_t counter; // m_nKeywordIDCounter
    uint32_t size;    // m_KeywordIDtoStringMap's size
    uint32_t count;
    struct Entry {
        int32_t id;
        char text[kKeywordChars];
    } entries[kMaxKeywordNames];
};

// Every registered keyword's id and text.
DWORD SafeKeywordNames(KeywordNamesOut* p_Out);

struct KeywordHoldersOut {
    bool noManager;
    // Fill its keywords and entities before the read; the read walks every holder of those keywords and records which
    // of the entities hold each. Capped: the node cap was hit or a map was implausible.
    fr::keywords::HolderTally tally;
};

// Which of p_Out's entities hold each of its keywords: one walk of the keyword -> holders map's keys, and of the holder
// sets of those ids only (not THashMap::find: its hash is unverified).
DWORD SafeKeywordHolders(KeywordHoldersOut* p_Out);
