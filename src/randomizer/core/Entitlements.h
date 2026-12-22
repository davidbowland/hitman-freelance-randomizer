#pragma once

// Entitlements: which DLC / pack items the player may hold, the pure part. The
// game part is src/randomizer/mod/EntitlementStore.* (the book on disk and pro.repo's
// strings), fed by the supplier steer (StockSteer) and the supply crates
// (CrateGuns); used by the crates (crate_items, crate_guns: never offer an
// item the player is not entitled to) and by the loadout (RandomLoadout: keep
// such an item out of "Inventory items").
//
// Why: a crate offered Mumbai's "Pyrotechnic Device" ((Gadget) Rockstar_Pyro,
// 7638f4e3-..., Evergreen_UnlockEntitlement H3_VANITY_EG06) to a player
// without that pack. He carried it out, it was saved in InventoryItems, and at
// the next safehouse load the "Inventory items" hand-out emitted its id, the
// item never reached 47, and the hand-out stopped there (no OnDone): the five
// items saved after it were never handed out
// (docs/research/lost-items/NOTES.md).
//
// Where the truth comes from: every option helper (the supplier's stock, the
// supply and reward crates' options) has an entitled flag (ZInvertedCondition
// member fr::kEntitledFlagId, StockSteerMath.h) that reads false on an item
// whose pack the player does not own; the supplier's eligibility
// (fr::StockEligible: not owned and entitled) is built on it. pro.repo names
// each item's pack (Evergreen_UnlockEntitlement: "H3_VANITY_EG06",
// "H3_ET_SHAMROCK", "LOCATION_GOLDEN", ...; empty for the base game). The
// flags are read per option, so the book learns per pack string ("the player
// owns H3_VANITY_EG05, not H3_VANITY_EG06") and judges any item by its
// string, including items no option helper holds (an item lying around the
// level, a saved id at a safehouse load). The book is kept on disk, since the
// safehouse hands out the packed items before any flag is set.

#include "Guid.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

enum class Entitled : uint8_t {
    Yes,     // the base game (no pack string), or the pack is owned
    No,      // the pack is not owned
    Unknown, // a pack string the book has not learned yet
};

const char* EntitledName(Entitled entitled);

// What the player is entitled to, per pack string (Evergreen_UnlockEntitlement).
class EntitlementBook {
public:
    enum class Learned : uint8_t { Ignored, New, Changed, Same };

    // One reading of an entitled flag of an item with this pack string (empty: ignored, the base game needs
    // none). A true reading wins: once any read says entitled the pack is owned, and a false reading never
    // overrides it (a flag read before the game set it reads false; the safehouse recovery takes items away
    // on a false, so a stray false must not stick over a true).
    Learned Learn(std::string_view entitlement, bool entitled);

    Entitled Of(std::string_view entitlement) const;

    // "H3_VANITY_EG05=1,H3_VANITY_EG06=0" (sorted); Parse reads it back, skipping malformed entries.
    std::string Serialize() const;
    static EntitlementBook Parse(std::string_view text);

    size_t size() const { return m_Known.size(); }
    bool empty() const { return m_Known.empty(); }
    const std::map<std::string, bool, std::less<>>& Known() const { return m_Known; }

private:
    std::map<std::string, bool, std::less<>> m_Known;
};

// "owned: H3_VANITY_EG05, H3_VANITY_SPORT; not owned: H3_VANITY_EG06" ("none learned" when empty).
std::string DescribeEntitlementBook(const EntitlementBook& book);

// One item: the base game (no pack string) is always entitled; else the item's own entitled flag when read (an
// option helper holding it), else the book.
Entitled JudgeEntitled(std::string_view entitlement, std::optional<bool> ownFlag, const EntitlementBook& book);

// A crate offers an item only when it is entitled for sure (Unknown is left out).
inline bool CrateMayOffer(Entitled entitled) {
    return entitled == Entitled::Yes;
}

// --- keeping unentitled ids out of "Inventory items" ------------------------------------------------------------

// Why an id of the saved list is taken out (or kept).
enum class HandoutRemoval : uint8_t {
    Keep,       // entitled (or unknown: never taken away on a guess)
    Unentitled, // the book says its pack is not owned
    OnWall,     // its pack reads not owned, but the gear wall (PersistentItems) lists it: kept, the player has it
};

struct HandoutCheck {
    Guid id;
    std::string entitlement; // its pack string (empty: base game)
    Entitled entitled = Entitled::Yes;
    HandoutRemoval removal = HandoutRemoval::Keep;
};

// The saved ids (InventoryItems, in order; each id judged once) against the book: entitlementOf maps an id to its
// pack string (an id not in it is the base game's or unknown to pro.repo: kept). wall: the PersistentItems ids.
std::vector<HandoutCheck> CheckHandoutIds(std::span<const Guid> ids, const std::map<Guid, std::string>& entitlementOf,
                                          const EntitlementBook& book, std::span<const Guid> wall);

// The ids to remove (removal Unentitled), in list order.
std::vector<Guid> HandoutRemovals(std::span<const HandoutCheck> checks);

// --- watching the hand-out ---------------------------------------------------------------------------------------
//
// "Inventory items" hands out the saved ids one at a time (OnRepositoryId per id, then OnDone). Each handed-out
// item that reaches 47 raises ItemPickedUp (its landing). A hand-out with no next id and no OnDone for
// kHandoutStallSeconds of game time after the scene plays has stalled on its last id.

// Game time after the last id (and after scene playing) with no next id and no OnDone: a stall. The longest gap
// seen in a normal hand-out is about 6.5 s (a mission's first id, during the load).
inline constexpr double kHandoutStallSeconds = 15.0;

class HandoutWatch {
public:
    void Reset();
    // An id handed out (in order).
    void Emitted(const Guid& id);
    // ItemPickedUp of this id: the first handed-out copy not yet landed lands.
    void Landed(const Guid& id);
    void Done();
    // Game time passed (counted only once playing is true, and only toward the last id).
    void Advance(double seconds, bool playing);

    // The stalled id, reported once: the last emitted one, kHandoutStallSeconds after it with no next id and no
    // OnDone (landed or not: IsLanded says).
    std::optional<Guid> TakeStall();

    bool done() const { return m_Done; }
    bool stalled() const { return m_StallReported; }
    size_t emitted() const { return m_Ids.size(); }
    size_t landed() const;
    bool IsLanded(size_t index) const { return index < m_Landed.size() && m_Landed[index]; }
    const std::vector<Guid>& ids() const { return m_Ids; }
    // The emitted ids with no landing yet, in order.
    std::vector<Guid> NotLanded() const;

private:
    std::vector<Guid> m_Ids;
    std::vector<bool> m_Landed;
    bool m_Done = false;
    double m_SinceLast = 0.0;
    bool m_StallReported = false;
};

// A stall on an id that never landed, of a pack the book does not know as owned (No or Unknown), and not on the
// gear wall: the item is taken as one the player is not entitled to (its pack learned as not owned, the id
// removed). This is how the first load after the fact recovers, before any flag taught the book. A base-game id
// (no pack string), a landed one, a known-owned pack or a wall item: never (the stall is only reported).
bool StallMeansUnentitled(std::string_view entitlement, bool landed, bool onWall, const EntitlementBook& book);

// "7 handed out, 6 landed (ItemPickedUp), NO OnDone: stalled on 7638f4e3-..." and similar, for the log.
std::string DescribeHandout(const HandoutWatch& watch);

} // namespace fr
