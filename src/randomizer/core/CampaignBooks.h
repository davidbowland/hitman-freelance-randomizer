#pragma once

// Pure logic of the campaign books' objective lists (glue in
// mod/CampaignBookLists.cpp). A book of the safehouse shows its campaign
// type's "Merged Requirements" collection
// (ZEvergreenBonusRequirementCollection), whose m_aBonusRequirements refers to
// other collections or to the objectives' definitions. The mod points that
// array at a list of its own, made of references copied from the game's
// arrays.

#include "LegalSniper.h" // RawArrayHeader

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace fr {

// One element of m_aBonusRequirements as stored: the entity's pointer and its
// interface's.
struct BookRef {
    uint64_t entity = 0;
    uint64_t iface = 0;

    bool operator==(const BookRef&) const = default;
};
static_assert(sizeof(BookRef) == 16);

// Sick Games' CrimeType: its book shows a text in place of a list.
inline constexpr int32_t kSickGamesType = 7;

// The CrimeType (CampaignTypeNameForIndex) whose merged collection has this
// entity id, or empty.
std::optional<int32_t> CampaignBookType(uint64_t collectionId);

// The first reference found to each objective, by its id. definitionIds: the
// definitions' ids by entity pointer; other entities (nested collections) and
// references with a null pointer are skipped.
std::map<int32_t, BookRef> BookRefsById(std::span<const std::vector<BookRef>> collections,
                                        const std::map<uint64_t, int32_t>& definitionIds);

// Why a collection's elements are not what the mod knows how to replace, or
// empty: there must be at least one, each a known entity (a collection or a
// definition) with an interface.
std::string BookArrayProblem(std::span<const BookRef> elements, const std::set<uint64_t>& known);

// A book's new list: the pool's references in the pool's order, or why there
// is none. Never a partial list.
struct BookList {
    std::vector<BookRef> refs;
    std::string why;
};
BookList MakeBookList(std::span<const int32_t> pool, const std::map<int32_t, BookRef>& refs);

// The array header of count elements at buffer. Bit 63 of the third value
// seems to keep the game from freeing the buffer, which isn't from its
// allocator.
RawArrayHeader BookArrayHeader(uint64_t buffer, size_t count);

// Whether the game's own array may be written back: the entity still has its
// id (empty: not readable), and the array still is exactly what the mod wrote.
bool BookRestorable(std::optional<uint64_t> entityIdNow, uint64_t entityId, const std::optional<RawArrayHeader>& now,
                    const RawArrayHeader& written);

} // namespace fr
