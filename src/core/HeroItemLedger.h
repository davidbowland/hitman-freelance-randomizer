#pragma once

// 47's items by the game's own item events (HeroItemLedger), and his lockpick-like items at one moment
// (LockpickCarry): shared by the free items and the lockpick grant (ItemGrants.h, LockpickGrant.h) and the item
// ownership the pickup notice, the NPC labels and putting gear away (GearReturn.h) read.

#include "Guid.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// 47's lockpick-like items at one moment: his own and the given ones.
struct LockpickCarry {
    size_t own = 0;
    size_t given = 0;
};

// The game's item events for 47 (ZAchievementManagerSimple::OnEventSent).
enum class HeroItemEvent : uint8_t { PickedUp, Removed, Dropped, Thrown };

// "ItemPickedUp", "ItemRemovedFromInventory", "ItemDropped", "ItemThrown"; empty for any other name.
std::optional<HeroItemEvent> ParseHeroItemEvent(std::string_view name);

// A removal of another kind of the same id within this many seconds (the
// events' Timestamp) is the same removal: a throw sends ItemRemovedFromInventory
// and ItemThrown together.
inline constexpr double kHeroItemSameRemovalSeconds = 1.0;

// Game time after a delivery (a hand-out or a CreateItem) in which its own ItemPickedUp comes, when it sends one. The
// random loadout watches for its created items as long.
inline constexpr double kDeliveryPickupSeconds = 15.0;

// Where 47's own copies of one id came from (for the log): what the game's hand-out gave him, what the mod created
// for him (the random loadout), what he picked up, and how many of his own left him since.
struct OwnSources {
    size_t handedOut = 0;
    size_t created = 0;
    size_t pickedUp = 0;
    size_t removed = 0;
};

// Why 47 may have more copies of an id than the ledger counts: an event of it that doesn't add up, or one that never
// comes. The counts themselves are not changed by any of these.
struct LedgerDoubts {
    // A pickup taken for a delivery's own may have been a second copy: it came later than kDeliveryPickupSeconds, or
    // after a copy had left 47 that he can have picked up again.
    bool pickup = false;
    // An ItemRemovedFromInventory with no ItemDropped or ItemThrown of the same removal: put in a briefcase, where 47
    // still has it and the game saves it, or used up.
    bool bareRemoval = false;
    bool extraRemoval = false;      // more copies left him than were counted, so one had reached him unseen
    bool supplierBriefcase = false; // the supplier put one in a briefcase, whose ItemPickedUp names only the briefcase
    bool given = false;             // a free item with the same id: which one an event is about isn't known
    bool failedCreate = false;      // a CreateItem was taken back (Retract); it may have made the item all the same
    // An item event or a supplier's placement couldn't be read or watched, so any id's count may be short.
    bool unread = false;
    bool Any() const {
        return pickup || bareRemoval || extraRemoval || supplierBriefcase || given || failedCreate || unread;
    }
};

// "handed out 1", "picked up 1, 1 removed", "handed out 1, the mod's CreateItem 1"; "none" when all are 0.
std::string DescribeOwnSources(const OwnSources& sources);

// 47's items by the game's own events, per repository id: why the world
// inventory scan is not enough (ZWorldInventory::m_aItems reads 0 entries in
// every mission, so the scan sees no item). An item known to reach him (handed out by "Inventory items": HandedOut;
// the random loadout's CreateItem, the grant's: Expect) counts at once, and its ItemPickedUp, when
// one comes, is not counted again (a hand-out or CreateItem'd item often sends none: the
// Collector's Lockpick never did). Nothing is counted from the stored record of what he packed: only what the game
// hands out. Any other ItemPickedUp counts one more; a
// removal (ItemRemovedFromInventory, ItemDropped or ItemThrown, one per
// removal) one less, given items first (then a later pickup of the id is a
// given one coming back), never below 0. Unknown counts err toward "his
// own": a lockpick never seen to leave stays counted.
//
// The count can be short: see LedgerDoubts.
class HeroItemLedger {
public:
    void Clear() {
        m_Items.clear();
        m_Clock = 0;
        m_Unread = false;
    }

    // Game time passed (each frame): what tells a delivery's own pickup from a late one.
    void Tick(double seconds);

    // An item the mod is about to create in 47's inventory; `given`: one the grant gives.
    void Expect(const Guid& id, bool given = false);
    // "Inventory items" handed out one saved copy of id: his own.
    void HandedOut(const Guid& id);
    // An Expect whose CreateItem faulted.
    void Retract(const Guid& id, bool given = false);
    // An item event at `at` seconds (the event's Timestamp).
    void Event(HeroItemEvent event, const Guid& id, double at);

    // The supplier put a copy of id in a briefcase: not counted until its ItemPickedUp.
    void SupplierBriefcase(const Guid& id);
    // An item event or a supplier's placement couldn't be read or watched: any id's count may be short.
    void Unread() { m_Unread = true; }

    size_t Own(const Guid& id) const;
    size_t Given(const Guid& id) const;
    // Given items whose ItemPickedUp has not come (yet).
    size_t GivenPending(const Guid& id) const;
    // Where his own copies of id came from.
    OwnSources Sources(const Guid& id) const;

    // Whether Own may be short.
    LedgerDoubts Doubts(const Guid& id) const;

    // 47's items with an id isLockpick accepts (his lockpicks, or another
    // kind's items for the item grants): own = not given; given = given ones.
    LockpickCarry Carry(const std::function<bool(const Guid&)>& isLockpick) const;

    // Every id 47 carries now (own or given, counted as above), each once, by id.
    std::vector<Guid> Carried() const;

    // Every id with at least one copy of his own that was handed out, created or picked up, whether or not he still
    // has it; each once, by id.
    std::vector<Guid> Touched() const;

private:
    struct Entry {
        size_t own = 0;
        // Own items counted whose ItemPickedUp has not come: when each was delivered (m_Clock), oldest first.
        std::vector<double> ownPending;
        LedgerDoubts doubts; // but for an unpaired lastRemoval and m_Unread (Doubts adds them)
        size_t given = 0;
        size_t givenPending = 0;
        size_t givenOut = 0; // given items that left him (a pickup of the id brings one back)
        OwnSources sources;
        std::optional<HeroItemEvent> lastRemoval; // none once its pair came
        double lastRemovalAt = 0;
    };

    std::map<Guid, Entry> m_Items;
    double m_Clock = 0; // game time since Clear
    bool m_Unread = false;
};

} // namespace fr
