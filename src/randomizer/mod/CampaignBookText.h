#pragma once

// client_reqs_mode mission has no list per campaign, so this makes every
// campaign book show the text Sick Games' book has in place of a list
// (its objectives are "completely unpredictable"), by setting
// ZEvergreenCrimeSectorDefinition .m_HasAllBonusRequirements.
//
// Seen in the game: the bool selects the text. Sick Games' is the only crime
// sector the game sets it for.
//
// To remove it: delete CampaignBookText.{h,cpp}, and in ClientReqShuffle.{h,cpp}
// the include, m_BookText with its calls in RestoreBooks, ForgetBooks and
// ShowDueBooks, and BooksQueued::showText with its uses in ShowDueBooks and
// QueueBooks (which then returns early in mission mode).
//
// Game thread, except Restore at the mod's unload, which only does raw guarded
// reads and writes.

#include "CampaignBookLists.h" // CampaignBook

#include <Glacier/ZEntity.h>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

class CampaignBookText {
public:
    // Sets the bool of these books' crime sectors, after restoring the ones
    // set before. Sick Games is skipped, and one already true is left alone. A
    // sector that is not as expected is left alone (logged).
    void Show(std::span<const CampaignBook> p_Books);

    // Puts false back wherever the mod's true still is.
    void Restore(const char* p_When) noexcept;

    // Drops everything known without touching the game (the entities are gone).
    void Forget() noexcept;

private:
    // One bool set, which was false.
    struct Swap {
        int32_t type;
        ZEntityType** sector;
        uint64_t sectorId;
        uintptr_t address; // of the bool
    };

    // Sets one book's bool unless it is true already; why not, or empty.
    std::string ShowBook(const CampaignBook& p_Book);

    std::vector<Swap> m_Swaps;
};
