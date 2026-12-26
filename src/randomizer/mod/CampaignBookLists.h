#pragma once

// The mod's common objectives in the safehouse's campaign books
// (client_reqs_mode campaign). A book's page lists its crime sector's
// requirements: ZEvergreenCrimeSectorDefinition .m_BonusRequirements -> the
// type's "Merged Requirements" ZEvergreenBonusRequirementCollection ->
// m_aBonusRequirements, read by the page at each update. Show points that
// array at a list of the mod's own (fr::MakeBookList), whose references are
// copied from the game's arrays, and Restore writes the original header back.
//
// The game's random draw of a campaign's objectives reads the same arrays, so
// they must be the game's own whenever a campaign is generated (the OnGenerate
// detour restores first).
//
// Game thread, except Restore at the mod's unload, which only does raw guarded
// reads and writes.

#include "CampaignBooks.h"

#include <Glacier/ZEntity.h>

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

inline constexpr const char* kBookCollectionClass = "ZEvergreenBonusRequirementCollection";

// A campaign type's entities: its crime sector and the collection its book
// shows. (fr::ClientReqBook is what the shelf tells about a campaign slot.)
struct CampaignBook {
    int32_t type = -1; // CrimeType (fr::CampaignTypeNameForIndex)
    ZEntityType** sector = nullptr;
    uint64_t sectorId = 0;
    ZEntityType** collection = nullptr;
    uint64_t collectionId = 0;
};

class CampaignBookLists {
public:
    // The safehouse walk's requirement collections, crime sectors and
    // objective definitions (each with its m_id). Reads every collection's
    // array, so nothing may be swapped then.
    void OnWalk(const std::vector<ZEntityType**>& p_Collections, const std::vector<ZEntityType**>& p_Sectors,
                const std::vector<std::pair<ZEntityType**, int32_t>>& p_Definitions);

    // The books as the sectors refer to them now (they are not reliably set
    // while the scene loads). Logs why a campaign type has none.
    std::vector<CampaignBook> Books() const;

    // Swaps in these lists, by CrimeType, after restoring the ones there.
    // Sick Games is skipped: its book shows a text. A book that is not as
    // expected is left alone (logged).
    void Show(const std::map<int32_t, std::vector<int32_t>>& p_Lists);

    // Puts the game's lists back wherever the mod's still are.
    void Restore(const char* p_When) noexcept;

    // Drops everything known without touching the game (the entities are gone).
    void Forget() noexcept;

private:
    // One swapped array.
    struct Swap {
        int32_t type;
        ZEntityType** collection;
        uint64_t collectionId;
        uintptr_t address; // of the array property
        fr::RawArrayHeader original;
        fr::RawArrayHeader written;
    };

    // Swaps one book's list; why not, or empty.
    std::string ShowBook(const CampaignBook& p_Book, const std::vector<int32_t>& p_Pool);

    std::vector<Swap> m_Swaps;
    std::set<ZEntityType**> m_Collections;
    std::vector<ZEntityType**> m_Sectors;
    std::set<uint64_t> m_Known; // the collections and definitions, as an array refers to them
    std::map<int32_t, fr::BookRef> m_Refs;
};
