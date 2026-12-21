#pragma once

// The entitlement book of this player (fr::EntitlementBook, randomizer/core/Entitlements.h), shared by the features
// that learn it (StockSteer at its steer, CrateGuns at each crate open: the option helpers' entitled flags) and those
// that use it (CrateGuns: no crate offers an item the player is not entitled to; RandomLoadout: an unentitled id
// is kept out of "Inventory items"). Kept in mods/freelancerrandomizer-entitlements.txt, so a safehouse load (whose
// hand-out runs before any flag is set) knows it. Also pro.repo's pack string of each item
// (Evergreen_UnlockEntitlement), noted from the scans the features make. Any thread; its own lock, which calls
// nothing outside (no lock order with the features' locks).

#include "Entitlements.h"
#include "Guid.h"

#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>

struct RepoLoadoutEntry;

class EntitlementStore {
public:
    // At init: reads the file.
    void Load();

    // One entitled flag reading of an item of pack `entitlement` (empty: ignored). The file is written when the book
    // changes; a new or changed pack is logged (log topic supplier_crates) with p_Source ("supplier option ...").
    void Learn(std::string_view p_Entitlement, bool p_Entitled, std::string_view p_Source);

    fr::EntitlementBook Book();
    fr::Entitled Of(std::string_view p_Entitlement);

    // pro.repo's pack string per item, from a scan (replaces what was noted).
    void NoteItems(std::span<const RepoLoadoutEntry> p_Entries);
    bool HasItems();
    // An item's pack string (empty: the base game, or not in the last scan).
    std::string EntitlementOf(const fr::Guid& p_Id);
    // Every item with a pack string.
    std::map<fr::Guid, std::string> ItemEntitlements();

private:
    void Save(); // under m_Mutex

    std::mutex m_Mutex;
    fr::EntitlementBook m_Book;
    std::map<fr::Guid, std::string> m_Items;
    bool m_HasItems = false;
};

// The one store of the mod.
EntitlementStore& Entitlements();
