#include "doctest.h"

#include "HandoutList.h"
#include "HeroItemLedger.h"
#include "ItemGrants.h"
#include "LockpickGrant.h"
#include "OwnershipState.h"

#include <string>
#include <string_view>
#include <vector>

// "Inventory items" handing 47 his saved items (HandoutList.h), what the item ledger counts from it, and the stored
// InventoryItems healed from it (OwnershipState::HealInventoryItems).

namespace {

using Ids = std::vector<fr::Guid>;

fr::Guid G(std::string_view text) {
    return *fr::ParseGuid(text);
}

const fr::Guid kDart = G("351c144c-8687-426a-a6f0-c4abd7021062");
const fr::Guid kSaber = G("fba6e133-78d1-4af1-8450-1ff30466c553");
const fr::Guid kLockpickS3 = G("d3387f28-866d-4262-88cb-6e5b1076bac0");
const fr::Guid kPoison = G("5fed2bb2-4fe9-4613-9f21-fedc19ba5eb7"); // a random loadout pick

bool IsPick(const fr::Guid& id) {
    return id == kLockpickS3;
}

fr::OwnershipState Stored(const Ids& items, int64_t at = 10) {
    fr::OwnershipState state;
    state.live.lists["InventoryItems"] = items;
    state.live.updatedUnix = at;
    return state;
}

Ids Items(const fr::LoadoutState& state) {
    const auto* list = state.List("InventoryItems");
    return list ? *list : Ids {};
}

// As ItemOwnership does at each OnRepositoryId in a mission.
void HandOut(fr::HandoutList& list, fr::HeroItemLedger& ledger, const Ids& ids) {
    for (const fr::Guid& id : ids) {
        if (list.HandedOut(id) == fr::HandoutCopy::Saved)
            ledger.HandedOut(id);
    }
}

} // namespace

TEST_CASE("hand-out: a stale stored lockpick that is not handed out is not his own, so the nails come") {
    fr::OwnershipState state = Stored({kDart, kLockpickS3, kSaber});
    REQUIRE(state.FreezeForMission());

    fr::HandoutList list;
    fr::HeroItemLedger ledger;
    HandOut(list, ledger, {kDart, kSaber});
    REQUIRE(list.End(true));

    CHECK(ledger.Own(kDart) == 1);
    CHECK(fr::DecideGrant(true, ledger.Carry(IsPick).own) == fr::GrantVerdict::Give);

    // Both records lose it, so a restart plans without it.
    const fr::InventoryHeal heal = state.HealInventoryItems(list.saved(), {}, true, 20);
    CHECK(heal.live);
    CHECK(heal.departure);
    CHECK(heal.dropped == Ids {kLockpickS3});
    CHECK(heal.added.empty());
    CHECK(Items(state.live) == Ids {kDart, kSaber});
    CHECK(Items(*state.departure) == Ids {kDart, kSaber});
}

TEST_CASE("hand-out: a handed-out lockpick keeps the nails away without any ItemPickedUp") {
    fr::HandoutList list;
    fr::HeroItemLedger ledger;
    HandOut(list, ledger, {kDart, kLockpickS3});
    CHECK(fr::DecideGrant(true, ledger.Carry(IsPick).own) == fr::GrantVerdict::Carried);
}

TEST_CASE("hand-out: OnDone ends it, NoValue only before any id; ids after the end are ignored") {
    fr::HandoutList list;
    CHECK(list.HandedOut(kDart) == fr::HandoutCopy::Saved);
    CHECK_FALSE(list.End(false)); // mid-list
    CHECK_FALSE(list.done());
    CHECK(list.HandedOut(kDart) == fr::HandoutCopy::Saved);
    CHECK(list.End(true));
    CHECK_FALSE(list.End(true));
    CHECK(list.HandedOut(kSaber) == fr::HandoutCopy::AfterEnd);
    CHECK(list.saved() == Ids {kDart, kDart});

    // An empty list: nothing to wait for after a NoValue, complete only at its OnDone.
    fr::HandoutList empty;
    CHECK_FALSE(empty.End(false));
    CHECK(empty.done());
    CHECK_FALSE(empty.ended());
    CHECK(empty.End(true));
    CHECK(empty.ended());
    CHECK(empty.saved().empty());

    // An id after that early NoValue still counts, and is waited for again.
    fr::HandoutList late;
    CHECK_FALSE(late.End(false));
    CHECK(late.HandedOut(kDart) == fr::HandoutCopy::Saved);
    CHECK_FALSE(late.done());
}

TEST_CASE("hand-out: a NoValue after an unreadable id does not end the list") {
    fr::HandoutList list;
    list.Unreadable();
    CHECK_FALSE(list.End(false));
    CHECK_FALSE(list.done());
    CHECK(list.HandedOut(kDart) == fr::HandoutCopy::Saved);
    CHECK(list.handedOut() == 2);
}

TEST_CASE("hand-out: a free item whose list push is blocked never hides a packed copy of the same id") {
    // After the timeout the grant created the item; the packed copy is handed out later.
    fr::HandoutList list;
    fr::HeroItemLedger ledger;
    ledger.Expect(kPoison, true);
    list.ModCreate(kPoison, fr::ListPush::Blocked);
    HandOut(list, ledger, {kPoison});
    CHECK(ledger.Own(kPoison) == 1);
    CHECK(ledger.Given(kPoison) == 1);
    CHECK(list.saved() == Ids {kPoison});

    // Its faulted create takes back nothing of an unblocked create of the same id.
    fr::HandoutList both;
    both.ModCreate(kPoison);
    both.ModCreate(kPoison, fr::ListPush::Blocked);
    both.ModRetract(kPoison, fr::ListPush::Blocked);
    CHECK(both.HandedOut(kPoison) == fr::HandoutCopy::ModOwn);
}

TEST_CASE("hand-out: the random loadout's created items stay out of the ledger's hand-out and the healed record") {
    fr::OwnershipState state = Stored({kDart});
    REQUIRE(state.FreezeForMission());

    fr::HandoutList list;
    fr::HeroItemLedger ledger;
    HandOut(list, ledger, {kDart});
    // Its CreateItem came before the list ended, and the game pushed the item onto the list.
    ledger.Expect(kPoison);
    list.ModCreate(kPoison);
    HandOut(list, ledger, {kPoison});
    REQUIRE(list.End(true));

    CHECK(ledger.Own(kPoison) == 1); // counted at its CreateItem only
    CHECK(list.handedOut() == 2);
    CHECK(list.saved() == Ids {kDart});
    CHECK_FALSE(state.HealInventoryItems(list.saved(), {}, true, 20).Changed());
    CHECK(Items(*state.departure) == Ids {kDart});

    // A create that faulted hides no saved item.
    fr::HandoutList faulted;
    faulted.ModCreate(kPoison);
    faulted.ModRetract(kPoison);
    CHECK(faulted.HandedOut(kPoison) == fr::HandoutCopy::Saved);
}

TEST_CASE("heal: the safehouse rewrites the live record, and the next mission freezes it") {
    fr::OwnershipState state = Stored({kDart, kLockpickS3});
    REQUIRE(state.FreezeForMission());

    const fr::InventoryHeal heal = state.HealInventoryItems({kDart, kDart}, {}, false, 30);
    CHECK(heal.live);
    CHECK_FALSE(heal.departure);
    CHECK(heal.dropped == Ids {kLockpickS3});
    CHECK(heal.added == Ids {kDart}); // the second copy
    CHECK(state.live.updatedUnix == 30);

    CHECK(state.FreezeForMission());
    CHECK(Items(*state.departure) == Ids {kDart, kDart});
}

TEST_CASE("heal: a matching hand-out changes nothing, whatever its order") {
    fr::OwnershipState state = Stored({kDart, kSaber});
    CHECK_FALSE(state.HealInventoryItems({kSaber, kDart}, {}, false, 30).Changed());
    CHECK(state.live.updatedUnix == 10);
    CHECK_FALSE(state.safehouseCpdSinceFreeze);
}

TEST_CASE("heal: a restart's hand-out leaves the live list the game wrote since the departure") {
    fr::OwnershipState state = Stored({kDart, kLockpickS3});
    REQUIRE(state.FreezeForMission());
    state.live.lists["InventoryItems"] = Ids {kSaber}; // the mission's CpdSet

    const fr::InventoryHeal heal = state.HealInventoryItems({kDart}, {}, true, 30);
    CHECK(heal.departure);
    CHECK_FALSE(heal.live);
    CHECK(Items(*state.departure) == Ids {kDart});
    CHECK(Items(state.live) == Ids {kSaber});
}

TEST_CASE("heal: an id the mod took off the list stays stored; a plain stale one goes") {
    for (const bool mission : {false, true}) {
        CAPTURE(mission);
        fr::OwnershipState state = Stored({kDart, kPoison, kLockpickS3});
        REQUIRE(state.FreezeForMission());

        const fr::InventoryHeal heal = state.HealInventoryItems({kDart}, {kPoison}, mission, 30);
        CHECK(heal.kept == Ids {kPoison});
        CHECK(heal.dropped == Ids {kLockpickS3});
        CHECK(Items(state.live) == Ids {kDart, kPoison});

        if (mission)
            CHECK(Items(*state.departure) == Ids {kDart, kPoison});

        // The next load's hand-out, the id taken off again: nothing left to heal.
        CHECK_FALSE(state.HealInventoryItems({kDart}, {kPoison}, mission, 40).Changed());
    }

    // An id the mod removed but the record never held is not added.
    fr::OwnershipState state = Stored({kDart});
    CHECK_FALSE(state.HealInventoryItems({kDart}, {kPoison}, false, 30).Changed());
    CHECK(Items(state.live) == Ids {kDart});
}

TEST_CASE("heal: only a complete, fully read hand-out the game has not overtaken may heal") {
    fr::HandoutList list;
    CHECK_FALSE(fr::HandoutHealBlock(list, false, false).empty());
    list.End(false); // NoValue before any id: no complete hand-out
    CHECK_FALSE(fr::HandoutHealBlock(list, false, false).empty());

    list.End(true);
    CHECK(fr::HandoutHealBlock(list, false, false).empty());
    CHECK_FALSE(fr::HandoutHealBlock(list, true, false).empty());
    CHECK_FALSE(fr::HandoutHealBlock(list, false, true).empty());

    fr::HandoutList unread;
    unread.HandedOut(kDart);
    unread.Unreadable();
    unread.End(true);
    CHECK_FALSE(fr::HandoutHealBlock(unread, false, false).empty());
}
