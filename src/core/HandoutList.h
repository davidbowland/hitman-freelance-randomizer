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

class HandoutList {
public:
    void Reset() { *this = HandoutList {}; }

    // The mod is about to CreateItem id in 47's inventory while the list has not ended: the game may push it onto
    // the list, which may then hand it out (each create is one copy). Retract: that CreateItem faulted.
    void ModCreate(const Guid& id);
    void ModRetract(const Guid& id);

    // OnRepositoryId with id. A copy matching an earlier ModCreate is the mod's own (counted at its CreateItem).
    HandoutCopy HandedOut(const Guid& id);

    // OnDone (onDone) or NoValue: true when it ends the list. A NoValue after ids is not the end; one before any id
    // is (the list was empty).
    bool End(bool onDone);

    bool done() const { return m_Done; }
    size_t handedOut() const { return m_Count; }               // every copy, the mod's included
    const std::vector<Guid>& saved() const { return m_Saved; } // the saved copies, in order

private:
    std::vector<Guid> m_Saved;
    std::vector<Guid> m_ModPending; // the mod's creates not handed out (yet), one entry per copy
    size_t m_Count = 0;
    bool m_Done = false;
};

// Why a finished or unfinished hand-out must not rewrite the stored InventoryItems, or empty when it may: it did not
// finish (no OnDone), an id was unreadable, the list was found after it may have started (some ids missed), or the
// game wrote InventoryItems itself in this scene before the hand-out ended (its own value is fresh).
std::string HandoutHealBlock(bool done, size_t unreadable, bool foundLate, bool gameWrote);

// "351c144c, 808ebdcb, d3387f28" (each id's first 8 hex digits); "none" when empty.
std::string CompactIds(std::span<const Guid> ids);

} // namespace fr
