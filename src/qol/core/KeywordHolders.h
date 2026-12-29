#pragma once

// The pure part of the keyword -> holders read (src/qol/mod/KeywordReads.h): which of a few given entities hold each of
// a few given keywords. The read walks every holder of each wanted keyword, however many there are (a showdown has
// 40-276 per look keyword), and keeps only the matches against the given entities, so its size is entities x keywords
// and not holders. A total-nodes cap guards against a corrupt map. No heap allocation: it is filled inside a guarded
// read of engine memory.

#include <cstddef>
#include <cstdint>

namespace fr::keywords {

inline constexpr size_t kMaxHolderKeywords = 64;   // keywords one read looks up
inline constexpr size_t kMaxHolderEntities = 64;   // entities one read looks for (a bit each)
inline constexpr size_t kMaxHolderNodes = 200'000; // holder nodes one read walks at most, over all its keywords

class HolderTally {
public:
    // Adds a keyword to look up; false when it is full (kMaxHolderKeywords) or already has it.
    bool AddKeyword(int32_t p_Id);
    // Adds an entity to look for; false when it is full (kMaxHolderEntities). Entities are compared, never read.
    bool AddEntity(const void* p_Entity);

    size_t KeywordCount() const { return m_KeywordCount; }
    int32_t KeywordAt(size_t p_Index) const { return m_Keywords[p_Index]; }
    size_t EntityCount() const { return m_EntityCount; }

    // Where p_Id is among the keywords; none (-1) when it is not one.
    int KeywordIndex(int32_t p_Id) const;

    // One holder of keyword p_Keyword (an index from KeywordIndex). False once the node cap is hit: the read is cut
    // short, the holder not counted, and the walk should stop.
    bool Visit(size_t p_Keyword, const void* p_Holder);
    // The read was cut short some other way (an implausible map); Capped() is true from then on.
    void MarkCapped() { m_Capped = true; }

    bool Capped() const { return m_Capped; }
    size_t Walked() const { return m_Walked; }
    // How many holders keyword p_Keyword had (all of them, not only the given entities).
    uint32_t Holders(size_t p_Keyword) const { return m_Holders[p_Keyword]; }
    // Whether entity p_Entity (in AddEntity's order) holds keyword p_Keyword.
    bool Holds(size_t p_Keyword, size_t p_Entity) const;
    // How many of the given entities hold keyword p_Keyword.
    size_t Matches(size_t p_Keyword) const;

private:
    size_t m_KeywordCount = 0;
    size_t m_EntityCount = 0;
    int32_t m_Keywords[kMaxHolderKeywords] = {};
    const void* m_Entities[kMaxHolderEntities] = {};
    uint32_t m_Holders[kMaxHolderKeywords] = {};
    uint64_t m_Held[kMaxHolderKeywords] = {}; // bit e: entity e holds the keyword
    size_t m_Walked = 0;
    bool m_Capped = false;
};

} // namespace fr::keywords
