// The campaign books' lists (see CampaignBookLists.h). Every engine read and
// write is guarded (Guard.h, EntityWalk.h).

#include "CampaignBookLists.h"

#include "ClientReqs.h"  // fr::CampaignTypeNameForIndex
#include "Collections.h" // fr::ArrayElements
#include "EngineText.h"
#include "EntityWalk.h" // LocateProperty, ReadEngineBytes
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace {

constexpr std::string_view kTag = "client reqs: books";
constexpr std::string_view kArrayName = "m_aBonusRequirements";
constexpr std::string_view kSectorRefName = "m_BonusRequirements";
constexpr size_t kMaxElements = 256; // a longer list is implausible

std::string LocateWhy(const PropertyLocation& p_Location, std::string_view p_Name) {
    switch (p_Location.status) {
        case PropertyLocation::Status::Ok: return {};
        case PropertyLocation::Status::Missing: return fmt::format("no {}", p_Name);
        case PropertyLocation::Status::HasGetter: return fmt::format("{} has a getter", p_Name);
        case PropertyLocation::Status::Fault: return fmt::format("{} {}", p_Name, FaultText(p_Location.faultCode));
    }

    return fmt::format("{}: ?", p_Name);
}

uint64_t AddressOf(ZEntityType** p_Entity) {
    return reinterpret_cast<uintptr_t>(p_Entity);
}

// A collection's m_aBonusRequirements: where it is, its header and elements.
struct CollectionArray {
    std::string why; // empty when read
    uintptr_t address = 0;
    fr::RawArrayHeader header;
    std::vector<fr::BookRef> refs;
};

CollectionArray ReadCollection(ZEntityType** p_Collection) {
    CollectionArray s_Out;
    const PropertyLocation s_Location = LocateProperty(p_Collection, kArrayName);

    if (s_Location.status != PropertyLocation::Status::Ok) {
        s_Out.why = LocateWhy(s_Location, kArrayName);
        return s_Out;
    }

    // Told by its size: the engine names these types bare "TArray" and "TEntityRef".
    if (!s_Location.isArray || s_Location.elementSize != sizeof(fr::BookRef)) {
        s_Out.why = fmt::format("{} is not an array of {}-byte references (element size {})", kArrayName,
                                sizeof(fr::BookRef), s_Location.elementSize);
        return s_Out;
    }

    s_Out.address = s_Location.address;

    if (const uint32_t s_Code = ReadEngineBytes(s_Out.address, &s_Out.header, sizeof(s_Out.header))) {
        s_Out.why = fmt::format("{}: reading the array {}", kArrayName, FaultText(s_Code));
        return s_Out;
    }

    const auto s_Span = fr::ArrayElements(s_Out.address, s_Out.header.begin, s_Out.header.end, s_Out.header.third,
                                          sizeof(fr::BookRef), kMaxElements);

    if (!s_Span) {
        s_Out.why = fmt::format("{}: implausible array (begin 0x{:X}, end 0x{:X}, third 0x{:X})", kArrayName,
                                s_Out.header.begin, s_Out.header.end, s_Out.header.third);
        return s_Out;
    }

    s_Out.refs.resize(s_Span->count);

    if (s_Span->count) {
        if (const uint32_t s_Code =
                ReadEngineBytes(s_Span->begin, s_Out.refs.data(), s_Span->count * sizeof(fr::BookRef))) {
            s_Out.why = fmt::format("{}: reading the elements {}", kArrayName, FaultText(s_Code));
            s_Out.refs.clear();
        }
    }

    return s_Out;
}

} // namespace

void CampaignBookLists::OnWalk(const std::vector<ZEntityType**>& p_Collections,
                               const std::vector<ZEntityType**>& p_Sectors,
                               const std::vector<std::pair<ZEntityType**, int32_t>>& p_Definitions) {
    m_Collections = std::set<ZEntityType**>(p_Collections.begin(), p_Collections.end());
    m_Sectors = p_Sectors;
    m_Known.clear();
    m_Refs.clear();
    std::map<uint64_t, int32_t> s_Ids;

    for (const auto& [s_Entity, s_Id] : p_Definitions) {
        s_Ids.emplace(AddressOf(s_Entity), s_Id);
        m_Known.insert(AddressOf(s_Entity));
    }

    std::vector<std::vector<fr::BookRef>> s_Arrays;
    size_t s_Unread = 0;
    std::string s_FirstWhy;

    for (ZEntityType** s_Collection : p_Collections) {
        m_Known.insert(AddressOf(s_Collection));
        CollectionArray s_Array = ReadCollection(s_Collection);

        if (s_Array.why.empty()) {
            s_Arrays.push_back(std::move(s_Array.refs));
            continue;
        }

        if (++s_Unread == 1)
            s_FirstWhy = std::move(s_Array.why);
    }

    m_Refs = fr::BookRefsById(s_Arrays, s_Ids);
    LogTo(fr::LogTopic::CommonObjectives,
          "client reqs: books: {} requirement collections read, {} not read{}; {} objective ids have a reference; {} "
          "crime sectors",
          s_Arrays.size(), s_Unread, s_Unread ? fmt::format(" (first: {})", s_FirstWhy) : std::string(), m_Refs.size(),
          m_Sectors.size());
}

std::vector<CampaignBook> CampaignBookLists::Books() const {
    std::map<int32_t, CampaignBook> s_ByType;
    std::set<int32_t> s_Twice;
    std::string s_Class;

    for (ZEntityType** s_Sector : m_Sectors) {
        CampaignBook s_Book;
        s_Book.sector = s_Sector;
        std::string s_Why;
        const PropertyLocation s_Location = LocateProperty(s_Sector, kSectorRefName);

        if (const uint32_t s_Code = ReadEntityClassName(s_Sector, s_Class, &s_Book.sectorId)) {
            s_Why = FaultText(s_Code);
        }
        else if (s_Location.status != PropertyLocation::Status::Ok) {
            s_Why = LocateWhy(s_Location, kSectorRefName);
        }
        else if (s_Location.isArray || s_Location.typeSize < sizeof(s_Book.collection)) {
            s_Why = fmt::format("{} is not a reference (size {})", kSectorRefName, s_Location.typeSize);
        }
        else if (const uint32_t s_ReadCode =
                     ReadEngineBytes(s_Location.address, &s_Book.collection, sizeof(s_Book.collection))) {
            s_Why = fmt::format("{} {}", kSectorRefName, FaultText(s_ReadCode));
        }
        else if (!s_Book.collection) {
            s_Why = fmt::format("{} is not set", kSectorRefName);
        }
        // Before the target itself is read: only an entity the walk found.
        else if (!m_Collections.contains(s_Book.collection)) {
            s_Why = fmt::format("{} is none of the walk's collections", kSectorRefName);
        }
        else if (const uint32_t s_IdCode = ReadEntityClassName(s_Book.collection, s_Class, &s_Book.collectionId)) {
            s_Why = fmt::format("its collection {}", FaultText(s_IdCode));
        }
        else if (const std::optional<int32_t> s_Type = fr::CampaignBookType(s_Book.collectionId)) {
            s_Book.type = *s_Type;
        }
        else {
            s_Why = fmt::format("its collection {} is no campaign type's", IdText(s_Book.collectionId));
        }

        if (!s_Why.empty())
            LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: crime sector {}: {}", IdText(s_Book.sectorId),
                  s_Why);
        else if (!s_ByType.emplace(s_Book.type, s_Book).second)
            s_Twice.insert(s_Book.type);
    }

    std::vector<CampaignBook> s_Books;

    for (int32_t s_Type = 0; s_Type <= fr::kSickGamesType; ++s_Type) {
        const auto s_Book = s_ByType.find(s_Type);

        if (s_Book != s_ByType.end() && !s_Twice.contains(s_Type))
            s_Books.push_back(s_Book->second);
        else
            LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: {} left as the game has it: {}",
                  fr::CampaignTypeNameForIndex(s_Type),
                  s_Book == s_ByType.end() ? "no crime sector refers to its list"
                                           : "more than one crime sector refers to its list");
    }

    return s_Books;
}

void CampaignBookLists::Show(const std::map<int32_t, std::vector<int32_t>>& p_Lists) {
    Restore("before new lists");

    // Restore dropped every swap, so each one below has its room: recording it can't throw.
    m_Swaps.reserve(p_Lists.size());
    std::string s_Shown;

    for (const CampaignBook& s_Book : Books()) {
        const auto s_List = p_Lists.find(s_Book.type);

        if (s_Book.type == fr::kSickGamesType || s_List == p_Lists.end())
            continue;

        const std::string_view s_Name = fr::CampaignTypeNameForIndex(s_Book.type);
        const std::string s_Why = ShowBook(s_Book, s_List->second);

        if (s_Why.empty())
            s_Shown += fmt::format("{}{}", s_Shown.empty() ? "" : ", ", s_Name);
        else
            LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: {} left as the game has it: {}", s_Name, s_Why);
    }

    if (!s_Shown.empty())
        LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: showing the mod's lists: {}", s_Shown);
}

std::string CampaignBookLists::ShowBook(const CampaignBook& p_Book, const std::vector<int32_t>& p_Pool) {
    const fr::BookList s_List = fr::MakeBookList(p_Pool, m_Refs);

    if (!s_List.why.empty())
        return s_List.why;

    const CollectionArray s_Array = ReadCollection(p_Book.collection);

    if (!s_Array.why.empty())
        return s_Array.why;

    if (std::string s_Problem = fr::BookArrayProblem(s_Array.refs, m_Known); !s_Problem.empty())
        return s_Problem;

    // Never freed, on purpose, also when the write below fails or the mod unloads: the game may still hold a pointer
    // into it. 128 bytes a list.
    fr::BookRef* const s_Buffer = new fr::BookRef[s_List.refs.size()];

    for (size_t i = 0; i < s_List.refs.size(); ++i)
        s_Buffer[i] = s_List.refs[i];

    const fr::RawArrayHeader s_Written = fr::BookArrayHeader(reinterpret_cast<uintptr_t>(s_Buffer), s_List.refs.size());

    // Recorded before the write, so nothing thrown after it can lose the original.
    m_Swaps.push_back(
        {p_Book.type, p_Book.collection, p_Book.collectionId, s_Array.address, s_Array.header, s_Written});

    const uint32_t s_WriteCode = WriteEngineBytes(s_Array.address, &s_Written, sizeof(s_Written));
    fr::RawArrayHeader s_Now;
    const uint32_t s_ReadCode = ReadEngineBytes(s_Array.address, &s_Now, sizeof(s_Now));

    if (!s_WriteCode && !s_ReadCode && s_Now == s_Written)
        return {};

    // Where even this faults, the swap stays recorded for the next Restore.
    const uint32_t s_BackCode = WriteEngineBytes(s_Array.address, &s_Array.header, sizeof(s_Array.header));

    if (!s_BackCode)
        m_Swaps.pop_back();

    return fmt::format("writing its list {}{}",
                       s_WriteCode  ? FaultText(s_WriteCode)
                       : s_ReadCode ? "could not be checked: " + FaultText(s_ReadCode)
                                    : std::string("did not take"),
                       s_BackCode ? "; putting the game's back " + FaultText(s_BackCode) : std::string());
}

void CampaignBookLists::Restore(const char* p_When) noexcept {
    if (m_Swaps.empty())
        return;

    size_t s_Back = 0;

    for (const Swap& s_Swap : m_Swaps) {
        // Nothing here allocates before the write, so no exception can leave the mod's list in.
        EntityClassCheck s_Check {};
        std::optional<uint64_t> s_Id;
        std::optional<fr::RawArrayHeader> s_Now;
        fr::RawArrayHeader s_Header;

        if (!CheckEntityClass(s_Swap.collection, kBookCollectionClass, &s_Check) && s_Check.matches)
            s_Id = s_Check.id;

        if (!ReadEngineBytes(s_Swap.address, &s_Header, sizeof(s_Header)))
            s_Now = s_Header;

        const bool s_Restorable = fr::BookRestorable(s_Id, s_Swap.collectionId, s_Now, s_Swap.written);
        const uint32_t s_Code =
            s_Restorable ? WriteEngineBytes(s_Swap.address, &s_Swap.original, sizeof(s_Swap.original)) : 0;

        if (s_Restorable && !s_Code) {
            ++s_Back;
            continue;
        }

        Contained(kTag, "logging a restore", [&] {
            LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: {} not put back ({}): {}",
                  fr::CampaignTypeNameForIndex(s_Swap.type), p_When,
                  s_Restorable ? "the write " + FaultText(s_Code)
                  : !s_Id      ? std::string("its collection is gone")
                  : !s_Now     ? std::string("its list is no longer readable")
                               : std::string("its collection or list changed since"));
        });
    }

    m_Swaps.clear();
    Contained(kTag, "logging a restore", [&] {
        LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: {} lists put back ({})", s_Back, p_When);
    });
}

void CampaignBookLists::Forget() noexcept {
    m_Swaps.clear();
    m_Collections.clear();
    m_Sectors.clear();
    m_Known.clear();
    m_Refs.clear();
}
