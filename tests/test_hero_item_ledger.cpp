#include "doctest.h"

#include "Guid.h"
#include "HeroItemLedger.h"
#include "LockpickGrant.h"

#include <algorithm>
#include <string_view>
#include <vector>

// The item ledger (HeroItemLedger.h): what 47 carries, his own and the given items, as the lockpick grant and the
// free items read it.

namespace {

fr::Guid G(std::string_view text) {
    return *fr::ParseGuid(text);
}

const fr::Guid kNail = G(fr::kRustyNailId);
const fr::Guid kMk3 = G(fr::kLockpickMk3Id);
const fr::Guid kCollectors = G(fr::kCollectorsLockpickId);
const fr::Guid kClassic = G("2eacd4f6-0018-41a5-800d-5fd85f9ecefe");
const fr::Guid kFish = G("4d0d6b2a-dd81-474c-a412-3bf19af8233d");

bool IsPick(const fr::Guid& id) {
    return id == kNail || id == kMk3 || id == kCollectors || id == kClassic;
}

} // namespace

TEST_CASE("item event names") {
    CHECK(fr::ParseHeroItemEvent("ItemPickedUp") == fr::HeroItemEvent::PickedUp);
    CHECK(fr::ParseHeroItemEvent("ItemRemovedFromInventory") == fr::HeroItemEvent::Removed);
    CHECK(fr::ParseHeroItemEvent("ItemDropped") == fr::HeroItemEvent::Dropped);
    CHECK(fr::ParseHeroItemEvent("ItemThrown") == fr::HeroItemEvent::Thrown);
    CHECK_FALSE(fr::ParseHeroItemEvent("ItemStashed"));
    CHECK_FALSE(fr::ParseHeroItemEvent("CpdSet"));
}

TEST_CASE("ledger: the random loadout's Collector's Lockpick blocks the grant") {
    fr::HeroItemLedger ledger;
    ledger.HandedOut(kFish);
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 1.0);
    // The random loadout's CreateItem of the Collector's Lockpick: no ItemPickedUp ever came.
    ledger.Expect(kCollectors);
    const auto carry = ledger.Carry(IsPick);
    CHECK(carry.own == 1);
    CHECK(carry.given == 0);
}

TEST_CASE("ledger: the given nail, its ItemPickedUp not counted twice; his own lockpick counts apart") {
    fr::HeroItemLedger ledger;
    CHECK(ledger.Carry(IsPick).own == 0);
    CHECK(ledger.Carry(IsPick).given == 0);

    ledger.Expect(kNail, true);
    CHECK(ledger.GivenPending(kNail) == 1);
    ledger.Event(fr::HeroItemEvent::PickedUp, kNail, 19.2); // the grant's ItemPickedUp
    CHECK(ledger.GivenPending(kNail) == 0);
    CHECK(ledger.Given(kNail) == 1);
    CHECK(ledger.Own(kNail) == 0);
    CHECK(ledger.Carry(IsPick).own == 0);
    CHECK(ledger.Carry(IsPick).given == 1);

    // He buys a Lockpick Mk III: his own.
    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 90.0);
    CHECK(ledger.Carry(IsPick).own == 1);
    CHECK(ledger.Carry(IsPick).given == 1);

    // He throws it away (ItemRemovedFromInventory and ItemThrown together: one removal).
    ledger.Event(fr::HeroItemEvent::Removed, kMk3, 120.0);
    ledger.Event(fr::HeroItemEvent::Thrown, kMk3, 120.0);
    CHECK(ledger.Own(kMk3) == 0);
    CHECK(ledger.Carry(IsPick).own == 0);
    CHECK(ledger.Carry(IsPick).given == 1);

    // Non-lockpicks never count as lockpicks.
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 130.0);
    CHECK(ledger.Carry(IsPick).own == 0);
}

TEST_CASE("ledger: a dropped given nail picked up again is given, not his own") {
    fr::HeroItemLedger ledger;
    ledger.Expect(kNail, true);
    ledger.Event(fr::HeroItemEvent::PickedUp, kNail, 19.0);
    ledger.Event(fr::HeroItemEvent::Dropped, kNail, 40.0);
    CHECK(ledger.Given(kNail) == 0);
    CHECK(ledger.Carry(IsPick).own == 0); // no lockpick at all
    CHECK(ledger.Carry(IsPick).given == 0);
    ledger.Event(fr::HeroItemEvent::PickedUp, kNail, 50.0);
    CHECK(ledger.Given(kNail) == 1);
    CHECK(ledger.Own(kNail) == 0);
}

TEST_CASE("ledger: two removals of one id seconds apart are two; never below zero") {
    fr::HeroItemLedger ledger;
    ledger.Expect(kMk3);
    ledger.Expect(kMk3);
    ledger.Event(fr::HeroItemEvent::Removed, kMk3, 10.0);
    ledger.Event(fr::HeroItemEvent::Removed, kMk3, 10.5); // the same kind twice: two items
    CHECK(ledger.Own(kMk3) == 0);
    ledger.Event(fr::HeroItemEvent::Dropped, kMk3, 30.0);
    CHECK(ledger.Own(kMk3) == 0);
    // A removal long after another of the other kind is its own.
    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 40.0);
    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 41.0);
    ledger.Event(fr::HeroItemEvent::Removed, kMk3, 50.0);
    ledger.Event(fr::HeroItemEvent::Dropped, kMk3, 60.0);
    CHECK(ledger.Own(kMk3) == 0);
}

TEST_CASE("ledger: a packed lockpick's own ItemPickedUp is not a second lockpick; a retracted expect is gone") {
    fr::HeroItemLedger ledger;
    ledger.HandedOut(kMk3);
    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 0.5);
    CHECK(ledger.Own(kMk3) == 1);

    ledger.Expect(kNail, true);
    ledger.Retract(kNail, true); // the CreateItem faulted
    CHECK(ledger.Given(kNail) == 0);
    CHECK(ledger.GivenPending(kNail) == 0);

    ledger.Clear();
    CHECK(ledger.Carry(IsPick).own == 0);
}

TEST_CASE("ledger: Carried lists what 47 carries now") {
    fr::HeroItemLedger ledger;
    CHECK(ledger.Carried().empty());

    // Picked up: listed; dropped: gone.
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 1.0);
    CHECK(ledger.Carried() == std::vector<fr::Guid> {kFish});
    ledger.Event(fr::HeroItemEvent::Dropped, kFish, 2.0);
    CHECK(ledger.Carried().empty());

    // Expected: listed before its pickup, and once after it.
    ledger.Expect(kCollectors);
    CHECK(ledger.Carried() == std::vector<fr::Guid> {kCollectors});
    ledger.Event(fr::HeroItemEvent::PickedUp, kCollectors, 3.0);
    CHECK(ledger.Carried() == std::vector<fr::Guid> {kCollectors});

    // Given: listed.
    fr::HeroItemLedger given;
    given.Expect(kNail, true);
    CHECK(given.Carried() == std::vector<fr::Guid> {kNail});
}

TEST_CASE("ledger: Touched lists every id whose own copy reached 47, still his or not") {
    fr::HeroItemLedger ledger;
    CHECK(ledger.Touched().empty());

    // Picked up, then gone: still listed.
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 1.0);
    ledger.Event(fr::HeroItemEvent::Thrown, kFish, 2.0);
    CHECK(ledger.Carried().empty());
    CHECK(ledger.Touched() == std::vector<fr::Guid> {kFish});

    // Handed out and created ones count, each id once.
    ledger.HandedOut(kMk3);
    ledger.HandedOut(kMk3);
    ledger.Expect(kCollectors);
    std::vector<fr::Guid> all {kFish, kMk3, kCollectors};
    std::sort(all.begin(), all.end());
    CHECK(ledger.Touched() == all);

    ledger.Clear();
    CHECK(ledger.Touched().empty());

    // A given item is not his own, even dropped and picked up again; one more of it from the level is.
    ledger.Expect(kNail, true);
    ledger.Event(fr::HeroItemEvent::PickedUp, kNail, 3.0);
    ledger.Event(fr::HeroItemEvent::Dropped, kNail, 9.0);
    ledger.Event(fr::HeroItemEvent::PickedUp, kNail, 12.0);
    CHECK(ledger.Touched().empty());
    ledger.Event(fr::HeroItemEvent::PickedUp, kNail, 15.0);
    CHECK(ledger.Touched() == std::vector<fr::Guid> {kNail});

    // Created but the game's call faulted, or a removal of something never seen to arrive: nothing reached him.
    fr::HeroItemLedger none;
    none.Expect(kCollectors);
    none.Retract(kCollectors);
    none.Event(fr::HeroItemEvent::Removed, kClassic, 20.0);
    CHECK(none.Touched().empty());
}

TEST_CASE("ledger: a pickup long after a delivery that sent none may be a second copy") {
    // Created or handed out, then the same item picked up: soon, it is the delivery's own; minutes later, unknown.
    for (const bool packed : {false, true}) {
        CAPTURE(packed);
        const auto deliver = [&](fr::HeroItemLedger& ledger) {
            if (packed)
                ledger.HandedOut(kFish);
            else
                ledger.Expect(kFish);
        };

        fr::HeroItemLedger soon;
        soon.Tick(100.0);
        deliver(soon);
        soon.Tick(1.0);
        soon.Event(fr::HeroItemEvent::PickedUp, kFish, 101.0);
        CHECK_FALSE(soon.Doubts(kFish).pickup);
        // One more, however late, is counted.
        soon.Tick(300.0);
        soon.Event(fr::HeroItemEvent::PickedUp, kFish, 401.0);
        CHECK(soon.Own(kFish) == 2);
        CHECK_FALSE(soon.Doubts(kFish).pickup);

        fr::HeroItemLedger late;
        deliver(late);
        late.Tick(300.0);
        CHECK_FALSE(late.Doubts(kFish).pickup); // no pickup, no doubt
        late.Event(fr::HeroItemEvent::PickedUp, kFish, 300.0);
        CHECK(late.Own(kFish) == 1); // the count the grants read is the same
        CHECK(late.Doubts(kFish).pickup);
        CHECK_FALSE(late.Doubts(kMk3).pickup);

        // Still so once it is gone; not in the next mission.
        late.Event(fr::HeroItemEvent::Dropped, kFish, 310.0);
        CHECK(late.Doubts(kFish).pickup);
        late.Clear();
        CHECK_FALSE(late.Doubts(kFish).pickup);
    }
}

TEST_CASE("ledger: a pickup is a recent delivery's before an old one's") {
    fr::HeroItemLedger ledger;
    ledger.HandedOut(kFish);
    ledger.Tick(300.0);
    ledger.Expect(kFish);
    ledger.Tick(1.0);
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 301.0);
    CHECK_FALSE(ledger.Doubts(kFish).pickup);

    // The old one's never came: the next may be a third copy.
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 302.0);
    CHECK(ledger.Own(kFish) == 2);
    CHECK(ledger.Doubts(kFish).pickup);
}

TEST_CASE("ledger: a removal with no drop or throw may be a stowed copy; the count is the same") {
    using Event = fr::HeroItemEvent;

    // A throw's two events, in either order, and a drop.
    fr::HeroItemLedger paired;
    for (const double at : {1.0, 2.0, 3.0})
        paired.Event(Event::PickedUp, kFish, at);
    paired.Event(Event::Removed, kFish, 10.0);
    paired.Event(Event::Thrown, kFish, 10.0);
    paired.Event(Event::Dropped, kFish, 20.0);
    paired.Event(Event::Thrown, kFish, 30.0);
    paired.Event(Event::Removed, kFish, 30.0);
    CHECK(paired.Own(kFish) == 0);
    CHECK_FALSE(paired.Doubts(kFish).Any());

    // Nothing after it, a pickup after it, or a later drop of another copy.
    fr::HeroItemLedger bare;
    bare.Event(Event::PickedUp, kFish, 1.0);
    bare.Event(Event::Removed, kFish, 10.0);
    CHECK(bare.Own(kFish) == 0);
    CHECK(bare.Doubts(kFish).bareRemoval);
    CHECK_FALSE(bare.Doubts(kMk3).Any());
    bare.Event(Event::PickedUp, kFish, 20.0);
    CHECK(bare.Doubts(kFish).bareRemoval);
    bare.Event(Event::Dropped, kFish, 30.0);
    CHECK(bare.Own(kFish) == 0);
    CHECK(bare.Doubts(kFish).bareRemoval);

    bare.Clear();
    CHECK_FALSE(bare.Doubts(kFish).Any());
}

TEST_CASE("ledger: an event with no readable id puts every id in doubt until the next mission") {
    fr::HeroItemLedger ledger;
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 1.0);
    CHECK_FALSE(ledger.Doubts(kFish).Any());
    ledger.Unread();
    CHECK(ledger.Doubts(kFish).unread);
    CHECK(ledger.Own(kFish) == 1);
    ledger.Clear();
    CHECK_FALSE(ledger.Doubts(kFish).Any());
}

TEST_CASE("ledger: the supplier's copy in a briefcase isn't his until it is picked up") {
    fr::HeroItemLedger ledger;
    ledger.SupplierBriefcase(kMk3);
    CHECK(ledger.Carry(IsPick).own == 0);
    CHECK(ledger.Touched().empty());
    CHECK(ledger.Doubts(kMk3).supplierBriefcase);
    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 1.0);
    CHECK(ledger.Carry(IsPick).own == 1);
}

TEST_CASE("ledger: a handed-out lockpick is his own with no ItemPickedUp; each copy counts") {
    fr::HeroItemLedger ledger;
    ledger.HandedOut(kMk3);
    CHECK(ledger.Carry(IsPick).own == 1);
    CHECK(ledger.Carry(IsPick).given == 0);

    ledger.HandedOut(kMk3);
    CHECK(ledger.Own(kMk3) == 2);

    // The late pickups of both are the same two items; a third is another one.
    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 3.0);
    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 4.0);
    CHECK(ledger.Own(kMk3) == 2);
    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 5.0);
    CHECK(ledger.Own(kMk3) == 3);
}

TEST_CASE("ledger: the log says where his own copies came from") {
    fr::HeroItemLedger ledger;
    CHECK(fr::DescribeOwnSources(ledger.Sources(kMk3)) == "none");

    ledger.HandedOut(kMk3);
    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 1.0); // the handed-out one arriving
    CHECK(fr::DescribeOwnSources(ledger.Sources(kMk3)) == "handed out 1");

    ledger.Event(fr::HeroItemEvent::PickedUp, kMk3, 2.0);
    ledger.Event(fr::HeroItemEvent::Dropped, kMk3, 9.0);
    CHECK(fr::DescribeOwnSources(ledger.Sources(kMk3)) == "handed out 1, picked up 1, 1 removed");

    ledger.Expect(kCollectors);
    ledger.Expect(kCollectors);
    ledger.Retract(kCollectors);
    CHECK(fr::DescribeOwnSources(ledger.Sources(kCollectors)) == "the mod's CreateItem 1");

    // Given items are not his own.
    ledger.Expect(kNail, true);
    CHECK(fr::DescribeOwnSources(ledger.Sources(kNail)) == "none");
}
