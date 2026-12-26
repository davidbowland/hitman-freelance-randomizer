#include "CampaignBooks.h"

#include "ClientReqs.h" // ClientReqLabel

#include <algorithm>
#include <array>

namespace fr {

namespace {

// The merged collections' entity ids, by CrimeType.
constexpr std::array<uint64_t, 8> kMergedCollectionIds {
    0xf934e22962d2fd73ull, // Arms Trafficking
    0xb5bf3611a04a4049ull, // Assassination
    0xc45fb5022ce71baeull, // Organ Trafficking
    0x47fcd2f3d65ebe47ull, // Big Pharma
    0x2c60f2c0d68f16fdull, // Eco Crime
    0x76da581741af4534ull, // Psy Ops
    0x548987e37605509dull, // Espionage
    0x55b29e55d416b46aull, // Sick Games
};

constexpr uint64_t kNotOwned = 1ull << 63;

} // namespace

std::optional<int32_t> CampaignBookType(uint64_t collectionId) {
    const auto at = std::find(kMergedCollectionIds.begin(), kMergedCollectionIds.end(), collectionId);
    if (at == kMergedCollectionIds.end())
        return std::nullopt;
    return static_cast<int32_t>(at - kMergedCollectionIds.begin());
}

std::map<int32_t, BookRef> BookRefsById(std::span<const std::vector<BookRef>> collections,
                                        const std::map<uint64_t, int32_t>& definitionIds) {
    std::map<int32_t, BookRef> refs;
    for (const std::vector<BookRef>& elements : collections) {
        for (const BookRef& ref : elements) {
            if (!ref.entity || !ref.iface)
                continue;
            if (const auto id = definitionIds.find(ref.entity); id != definitionIds.end())
                refs.emplace(id->second, ref);
        }
    }
    return refs;
}

std::string BookArrayProblem(std::span<const BookRef> elements, const std::set<uint64_t>& known) {
    if (elements.empty())
        return "its list is empty";

    for (size_t i = 0; i < elements.size(); ++i) {
        if (!known.contains(elements[i].entity))
            return "entry " + std::to_string(i + 1) + " of its list is not a known objective or collection";
        if (!elements[i].iface)
            return "entry " + std::to_string(i + 1) + " of its list has no interface";
    }
    return {};
}

BookList MakeBookList(std::span<const int32_t> pool, const std::map<int32_t, BookRef>& refs) {
    if (pool.empty())
        return {{}, "the mod's list is empty"};

    BookList list;
    for (const int32_t id : pool) {
        const auto ref = refs.find(id);
        if (ref == refs.end())
            return {{}, "no reference to " + ClientReqLabel(id) + " in the game's lists"};
        list.refs.push_back(ref->second);
    }
    return list;
}

RawArrayHeader BookArrayHeader(uint64_t buffer, size_t count) {
    const uint64_t end = buffer + count * sizeof(BookRef);
    return {buffer, end, end | kNotOwned};
}

bool BookRestorable(std::optional<uint64_t> entityIdNow, uint64_t entityId, const std::optional<RawArrayHeader>& now,
                    const RawArrayHeader& written) {
    return entityIdNow == entityId && now == written;
}

} // namespace fr
