#include "KeywordHolders.h"

#include <bit>

namespace fr::keywords {

bool HolderTally::AddKeyword(int32_t p_Id) {
    if (m_KeywordCount >= kMaxHolderKeywords || KeywordIndex(p_Id) >= 0)
        return false;

    m_Keywords[m_KeywordCount++] = p_Id;
    return true;
}

bool HolderTally::AddEntity(const void* p_Entity) {
    if (m_EntityCount >= kMaxHolderEntities)
        return false;

    m_Entities[m_EntityCount++] = p_Entity;
    return true;
}

int HolderTally::KeywordIndex(int32_t p_Id) const {
    for (size_t k = 0; k < m_KeywordCount; ++k) {
        if (m_Keywords[k] == p_Id)
            return static_cast<int>(k);
    }

    return -1;
}

bool HolderTally::Visit(size_t p_Keyword, const void* p_Holder) {
    if (m_Walked >= kMaxHolderNodes) {
        m_Capped = true;
        return false;
    }

    ++m_Walked;

    if (p_Keyword >= m_KeywordCount)
        return true;

    ++m_Holders[p_Keyword];

    for (size_t e = 0; e < m_EntityCount; ++e) {
        if (m_Entities[e] == p_Holder)
            m_Held[p_Keyword] |= uint64_t {1} << e;
    }

    return true;
}

bool HolderTally::Holds(size_t p_Keyword, size_t p_Entity) const {
    if (p_Keyword >= m_KeywordCount || p_Entity >= m_EntityCount)
        return false;

    return (m_Held[p_Keyword] >> p_Entity) & 1u;
}

size_t HolderTally::Matches(size_t p_Keyword) const {
    return p_Keyword < m_KeywordCount ? static_cast<size_t>(std::popcount(m_Held[p_Keyword])) : 0;
}

} // namespace fr::keywords
