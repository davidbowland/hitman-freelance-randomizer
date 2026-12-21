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
    const fr::InventoryHeal heal = state.HealInventoryItems(list.saved(), true, 20);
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

    fr::HandoutList empty;
    CHECK(empty.End(false));
    CHECK(empty.done());
    CHECK(empty.saved().empty());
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
    CHECK_FALSE(state.HealInventoryItems(list.saved(), true, 20).Changed());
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

    const fr::InventoryHeal heal = state.HealInventoryItems({kDart, kDart}, false, 30);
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
    CHECK_FALSE(state.HealInventoryItems({kSaber, kDart}, false, 30).Changed());
    CHECK(state.live.updatedUnix == 10);
    CHECK_FALSE(state.safehouseCpdSinceFreeze);
}

TEST_CASE("heal: a restart's hand-out leaves the live list the game wrote since the departure") {
    fr::OwnershipState state = Stored({kDart, kLockpickS3});
    REQUIRE(state.FreezeForMission());
    state.live.lists["InventoryItems"] = {kSaber}; // the mission's CpdSet

    const fr::InventoryHeal heal = state.HealInventoryItems({kDart}, true, 30);
    CHECK(heal.departure);
    CHECK_FALSE(heal.live);
    CHECK(Items(*state.departure) == Ids {kDart});
    CHECK(Items(state.live) == Ids {kSaber});
}

TEST_CASE("heal: only a complete, fully read hand-out the game has not overtaken may heal") {
    CHECK(fr::HandoutHealBlock(true, 0, false, false).empty());
    CHECK_FALSE(fr::HandoutHealBlock(false, 0, false, false).empty());
    CHECK_FALSE(fr::HandoutHealBlock(true, 1, false, false).empty());
    CHECK_FALSE(fr::HandoutHealBlock(true, 0, true, false).empty());
    CHECK_FALSE(fr::HandoutHealBlock(true, 0, false, true).empty());
}
