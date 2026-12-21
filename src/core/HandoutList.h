#pragma once

// The pure part of watching evergreen_setup's "Inventory items" hand 47 his saved items (the mod's ItemOwnership):
// which ids it handed out in one scene, whether it finished, and which of them were saved items rather than the mod's
// own creations. What it hands out is the game's own InventoryItems: the item ledger counts those as 47's own, and the
// stored record of InventoryItems is healed from them (OwnershipState::HealInventoryItems).

#include "Guid.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace fr {

// What one OnRepositoryId was.
enum class HandoutCopy : uint8_t {
    Saved,    // one of the saved items: 47's own
    ModOwn,   // one the mod created in 47's inventory while the list still handed out (pushed onto it by the game)
    AfterEnd, // after the list ended: ignored
};

// Whether the game may push an item the mod creates in 47's inventory onto the list.
enum class ListPush : uint8_t {
    Possible,
    Blocked, // its pushes are blocked (the free items' save guard): a copy handed out is always a saved one
};

class HandoutList {
public:
    void Reset() { *this = HandoutList {}; }

    // The mod is about to CreateItem id in 47's inventory while the list has not ended: the game may push it onto
    // the list, which may then hand it out (each create is one copy). Retract: that CreateItem faulted.
    // Nothing to match when its push is Blocked.
    void ModCreate(const Guid& id, ListPush push = ListPush::Possible);
    void ModRetract(const Guid& id, ListPush push = ListPush::Possible);

    // OnRepositoryId with id. A copy matching an earlier ModCreate is the mod's own (counted at its CreateItem).
    HandoutCopy HandedOut(const Guid& id);
    // OnRepositoryId whose id could not be read: handed out all the same.
    void Unreadable();

    // OnDone (onDone) or NoValue: true when it ends the list for good, which only OnDone does (an empty list sends it
    // too). A NoValue before any id, readable or not, means nothing to wait for (done) until an id comes after all;
    // one after ids means nothing.
    bool End(bool onDone);

    bool done() const { return m_Ended || m_Empty; } // nothing (more) to wait for
    bool ended() const { return m_Ended; }           // OnDone: every id was handed out
    size_t handedOut() const { return m_Count; }     // every copy, the mod's and the unreadable ones included
    size_t unreadable() const { return m_Unreadable; }
    const std::vector<Guid>& saved() const { return m_Saved; } // the saved copies, in order

private:
    std::vector<Guid> m_Saved;
    std::vector<Guid> m_ModPending; // the mod's creates not handed out (yet), one entry per copy
    size_t m_Count = 0;
    size_t m_Unreadable = 0;
    bool m_Ended = false;
    bool m_Empty = false; // a NoValue before any id
};

// Why a scene's hand-out must not rewrite the stored InventoryItems, or empty when it may: it did not finish (no
// OnDone), an id was unreadable, the list was found after it may have started (some ids missed), or the
// game wrote InventoryItems itself in this scene before the hand-out ended (its own value is fresh).
std::string HandoutHealBlock(const HandoutList& list, bool foundLate, bool gameWrote);

// "351c144c, 808ebdcb, d3387f28" (each id's first 8 hex digits); "none" when empty.
std::string CompactIds(std::span<const Guid> ids);

} // namespace fr
