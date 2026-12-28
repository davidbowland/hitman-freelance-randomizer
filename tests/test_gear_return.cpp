#include "doctest.h"

#include "GearReturn.h"
#include "Guid.h"
#include "HeroItemLedger.h"
#include "LoadoutState.h"
#include "OwnershipState.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Putting gear away after a mission (GearReturn.h): what each item's plan is, what the rounds of signals leave in the
// game's lists, and what the save check says about it.

namespace {

using fr::GearHome;
using fr::GearVerdict;
using fr::PutAway;

constexpr std::array kModes {PutAway::All, PutAway::Owned, PutAway::Off};
constexpr std::array kActiveModes {PutAway::All, PutAway::Owned};

fr::Guid G(std::string_view text) {
    return *fr::ParseGuid(text);
}

const fr::Guid kCrowbarTool = G("736132de-78f3-4366-b927-ed9a401dbe26"); // the ICA Titanium Crowbar, a tool
const fr::Guid kCrowbarWall = G("4404fc8d-ffc0-472d-a63a-6480be973e74"); // its twin, a wall item
const fr::Guid kFish = G("4d0d6b2a-dd81-474c-a412-3bf19af8233d");        // no twin
const fr::Guid kPistol = G("11111111-0000-0000-0000-000000000001");
const fr::Guid kOther = G("22222222-0000-0000-0000-000000000002");

// A weapon 47 picked up and still has.
fr::GearFacts WallItem(size_t wall, size_t carried = 1) {
    fr::GearFacts facts;
    facts.home = GearHome::Wall;
    facts.wall = wall;
    facts.carried = carried;
    facts.touched = true;
    return facts;
}

// A tool 47 got hold of.
fr::GearFacts CaseItem(size_t inCase, size_t carried, size_t packed = 0) {
    fr::GearFacts facts;
    facts.home = GearHome::Case;
    facts.inCase = inCase;
    facts.carried = carried;
    facts.packed = packed;
    facts.touched = true;
    return facts;
}

// A weapon the Randomizer lent, carried out.
fr::GearFacts LentGun() {
    fr::GearFacts facts = WallItem(1);
    facts.lentWall = true;
    return facts;
}

// An item 47 got hold of, before the departure's lists are read.
fr::GearItem Got(const fr::Guid& id, bool tool, size_t carried = 1) {
    fr::GearItem item;
    item.id = id;
    item.storable = true;
    item.tool = tool;
    item.carried = carried;
    item.touched = true;
    return item;
}

using Ids = std::vector<fr::Guid>;

fr::LoadoutState Departure(Ids wall, std::optional<Ids> inCase, Ids loadout) {
    fr::LoadoutState state;
    state.lists["PersistentItems"] = std::move(wall);
    state.lists["InventoryItems"] = std::move(loadout);

    if (inCase)
        state.lists["TransientItems"] = std::move(*inCase);

    return state;
}

void CheckLeftAlone(PutAway mode, const fr::GearFacts& facts) {
    CAPTURE(mode);
    const fr::GearPlan plan = fr::PlanGear(mode, facts);
    CHECK_FALSE(plan.act);
    CHECK_FALSE(std::string(plan.why).empty()); // the log says why
    CHECK(fr::GearRoundSignals(plan, false).empty());
    CHECK(fr::GearRoundSignals(plan, true).empty());
}

// The item's home ends with one, the loadout with keep.
void CheckPutAway(PutAway mode, const fr::GearFacts& facts, GearHome list, size_t keep) {
    CAPTURE(mode);
    const fr::GearPlan plan = fr::PlanGear(mode, facts);
    CHECK(plan.act);
    CHECK(plan.list == list);
    CHECK(plan.trim);
    CHECK(plan.keep == keep);
    CHECK_FALSE(std::string(plan.why).empty());
}

// The case ends with one, the loadout is the game's.
void CheckCaseOnly(PutAway mode, const fr::GearFacts& facts) {
    CAPTURE(mode);
    const fr::GearPlan plan = fr::PlanGear(mode, facts);
    CHECK(plan.act);
    CHECK(plan.list == GearHome::Case);
    CHECK_FALSE(plan.trim);
}

// How many copies one RemoveRepositoryId takes: not known of the game, so every simulated case runs with both.
enum class RemoveTakes { One, All };

// The game's lists for one item.
struct Lists {
    size_t home = 0;
    size_t loadout = 0;
};

// One round on those lists. failAt: the signal, counted from 1, that faults and changes nothing (0: none).
bool SendRound(Lists& lists, const fr::GearPlan& plan, bool exitRound, RemoveTakes takes, size_t failAt = 0) {
    const fr::GearList home = plan.list == GearHome::Case ? fr::GearList::Case : fr::GearList::Wall;
    size_t sent = 0;

    return fr::SendGearRound(plan, exitRound, [&](fr::GearList list, bool push) {
        // Never the other home list.
        REQUIRE((list == home || list == fr::GearList::Loadout));

        if (++sent == failAt)
            return false;

        size_t& count = list == home ? lists.home : lists.loadout;

        if (push)
            ++count;
        else
            count = takes == RemoveTakes::All || count == 0 ? 0 : count - 1;

        return true;
    });
}

// How the game takes the item over at the exit.
struct GameFill {
    size_t copies = 0;     // 47's copies, added to the loadout
    bool strips = false;   // the home list loses its copy
    bool replaces = false; // the loadout is cleared first
};

void Fill(Lists& lists, const GameFill& fill) {
    lists.loadout = (fill.replaces ? 0 : lists.loadout) + fill.copies;

    if (fill.strips && lists.home > 0)
        --lists.home;
}

// Runs a mission's end for the plan with every number of frame rounds up to 4, the game's fill before each of them in
// turn (before the first: also before or after the exit round), and checks what the save holds each time.
void CheckEveryOrder(const fr::GearFacts& facts, PutAway mode, Lists start, size_t copies, size_t wantedLoadout) {
    const fr::GearPlan plan = fr::PlanGear(mode, facts);
    REQUIRE(plan.act);
    REQUIRE(plan.list == facts.home);

    for (const RemoveTakes takes : {RemoveTakes::One, RemoveTakes::All}) {
        for (const bool strips : {false, true}) {
            for (const bool replaces : {false, true}) {
                for (const bool exitRound : {false, true}) {
                    for (size_t rounds = 1; rounds <= 4; ++rounds) {
                        // 0: before the exit round; n: just before frame round n.
                        for (size_t fillAt = 0; fillAt <= rounds; ++fillAt) {
                            CAPTURE(takes);
                            CAPTURE(strips);
                            CAPTURE(replaces);
                            CAPTURE(exitRound);
                            CAPTURE(rounds);
                            CAPTURE(fillAt);
                            const GameFill fill {copies, strips, replaces};
                            Lists lists = start;

                            if (fillAt == 0)
                                Fill(lists, fill);

                            if (exitRound)
                                SendRound(lists, plan, true, takes);

                            for (size_t round = 1; round <= rounds; ++round) {
                                if (round == fillAt)
                                    Fill(lists, fill);

                                SendRound(lists, plan, false, takes);
                            }

                            CHECK(lists.home == 1);
                            CHECK(lists.loadout == wantedLoadout);
                            CHECK(fr::JudgeGearSave(plan, lists.home, lists.loadout) == GearVerdict::Ok);
                        }
                    }
                }
            }
        }
    }
}

} // namespace

TEST_CASE("gear home: the departure's lists decide, then what the item is") {
    // Listed: there, whatever pro.repo says (the repository may not be ready).
    CHECK(fr::GearHomeOf(1, 0, false, false) == GearHome::Case);
    CHECK(fr::GearHomeOf(0, 1, false, true) == GearHome::Wall);
    CHECK(fr::GearHomeOf(1, 1, true, false) == GearHome::Case);
    // Listed nowhere: by kind.
    CHECK(fr::GearHomeOf(0, 0, true, true) == GearHome::Case);
    CHECK(fr::GearHomeOf(0, 0, true, false) == GearHome::Wall);
    CHECK(fr::GearHomeOf(0, 0, false, true) == GearHome::None);
    CHECK(fr::GearHomeOf(0, 0, false, false) == GearHome::None);
}

TEST_CASE("gear twin: the home list holds the item under its other id only") {
    CHECK(fr::GearTwinOwned(std::vector {kFish, kCrowbarWall}, kCrowbarTool));
    CHECK(fr::GearTwinOwned(std::vector {kCrowbarTool}, kCrowbarWall));
    CHECK_FALSE(fr::GearTwinOwned(std::vector {kCrowbarWall, kCrowbarTool}, kCrowbarTool));
    CHECK_FALSE(fr::GearTwinOwned(std::vector {kFish}, kCrowbarTool));
    CHECK_FALSE(fr::GearTwinOwned(std::vector {kCrowbarWall}, kFish));
    CHECK_FALSE(fr::GearTwinOwned({}, kCrowbarTool));
}

TEST_CASE("gear plan: an excluded item, one with no home and a wiped wall are left alone in every mode") {
    for (const PutAway mode : kModes) {
        fr::GearFacts excluded = CaseItem(0, 1);
        excluded.excluded = true;
        CheckLeftAlone(mode, excluded);

        fr::GearFacts homeless = WallItem(0);
        homeless.home = GearHome::None;
        CheckLeftAlone(mode, homeless);

        fr::GearFacts wiped = WallItem(0);
        wiped.wallWiped = true;
        CheckLeftAlone(mode, wiped);
    }

    // A wiped wall says nothing about the case.
    fr::GearFacts tool = CaseItem(0, 1);
    tool.wallWiped = true;
    CheckPutAway(PutAway::Owned, tool, GearHome::Case, 0);
}

TEST_CASE("gear plan: a lent weapon goes back in every mode") {
    for (const PutAway mode : kModes) {
        CheckPutAway(mode, LentGun(), GearHome::Wall, 0);

        // Dropped, thrown or in a briefcase (no item event): still sent back.
        fr::GearFacts unseen = LentGun();
        unseen.carried = 0;
        CheckPutAway(mode, unseen, GearHome::Wall, 0);
        unseen.touched = false;
        CheckPutAway(mode, unseen, GearHome::Wall, 0);
    }
}

TEST_CASE("gear plan: a lent weapon with other copies about follows the setting") {
    // Packed too: the player's own, which stays.
    fr::GearFacts packed = LentGun();
    packed.packed = 1;
    // Not on the wall at departure, or more than one there.
    fr::GearFacts offWall = LentGun();
    offWall.wall = 0;
    fr::GearFacts twoOnWall = LentGun();
    twoOnWall.wall = 2;
    // 47 picked up another copy.
    fr::GearFacts extra = LentGun();
    extra.carried = 2;

    for (const fr::GearFacts& facts : {packed, offWall, twoOnWall, extra})
        CheckLeftAlone(PutAway::Off, facts);

    for (const PutAway mode : kActiveModes) {
        CheckLeftAlone(mode, packed);
        CheckLeftAlone(mode, twoOnWall);
        CheckPutAway(mode, extra, GearHome::Wall, 0);
    }

    CheckPutAway(PutAway::All, offWall, GearHome::Wall, 0);
    CheckLeftAlone(PutAway::Owned, offWall);
}

TEST_CASE("gear plan: with the setting off nothing but a lent weapon moves") {
    CheckLeftAlone(PutAway::Off, WallItem(1));
    CheckLeftAlone(PutAway::Off, WallItem(0));
    CheckLeftAlone(PutAway::Off, CaseItem(1, 2));
    CheckLeftAlone(PutAway::Off, CaseItem(0, 1));
}

TEST_CASE("gear plan: weapons") {
    for (const PutAway mode : kActiveModes) {
        // Brought: stays with 47, even with one on the wall or another picked up.
        for (const size_t wall : {0, 1}) {
            fr::GearFacts brought = WallItem(wall, 2);
            brought.packed = 1;
            CheckLeftAlone(mode, brought);
        }

        // On the wall already.
        CheckPutAway(mode, WallItem(1), GearHome::Wall, 0);
        CheckPutAway(mode, WallItem(1, 0), GearHome::Wall, 0); // the item events missed it, or he dropped it
        fr::GearFacts untouched = WallItem(1, 0);
        untouched.touched = false;
        CheckLeftAlone(mode, untouched);

        // Two there: a round would leave one. The same item there under its other id: never twice.
        CheckLeftAlone(mode, WallItem(2));
        fr::GearFacts twin = WallItem(0);
        twin.twinOwned = true;
        CheckLeftAlone(mode, twin);

        // Dropped or used up.
        CheckLeftAlone(mode, WallItem(0, 0));
    }

    // A weapon the player doesn't own: only All puts it up.
    CheckPutAway(PutAway::All, WallItem(0), GearHome::Wall, 0);
    CheckLeftAlone(PutAway::Owned, WallItem(0));
}

TEST_CASE("gear plan: tools, the same in both active modes") {
    for (const PutAway mode : kActiveModes) {
        // The case full: it keeps its own, and 47 every copy he has.
        for (const size_t carried : {0, 1, 2, 3})
            CheckCaseOnly(mode, CaseItem(1, carried));

        // The case empty: one goes in, 47 keeps the rest.
        CheckPutAway(mode, CaseItem(0, 1), GearHome::Case, 0);
        CheckPutAway(mode, CaseItem(0, 2), GearHome::Case, 1);
        CheckPutAway(mode, CaseItem(0, 3), GearHome::Case, 2);

        // Brought one: it stays with him; another he picked up goes in.
        CheckLeftAlone(mode, CaseItem(0, 1, 1));
        CheckPutAway(mode, CaseItem(0, 2, 1), GearHome::Case, 1);

        // Used up.
        CheckLeftAlone(mode, CaseItem(0, 0));

        // Never reached him.
        fr::GearFacts untouched = CaseItem(1, 0);
        untouched.touched = false;
        CheckLeftAlone(mode, untouched);

        // Two in the case, or the same tool there under its other id.
        CheckLeftAlone(mode, CaseItem(2, 1));
        fr::GearFacts twin = CaseItem(0, 1);
        twin.twinOwned = true;
        CheckLeftAlone(mode, twin);
    }
}

TEST_CASE("gear plan: an unsure tool's loadout copies are never touched, and the case gets back only its own") {
    for (const PutAway mode : kModes) {
        for (fr::GearFacts facts : {CaseItem(0, 1), CaseItem(0, 3), CaseItem(0, 2, 1)}) {
            facts.unsure = true;
            CheckLeftAlone(mode, facts);
        }

        // The case's own can't be relied on either.
        for (fr::GearFacts facts : {CaseItem(1, 1), CaseItem(0, 1)}) {
            facts.unsure = true;
            facts.caseUnsure = true;
            CheckLeftAlone(mode, facts);
        }
    }

    for (const PutAway mode : kActiveModes) {
        fr::GearFacts own = CaseItem(1, 1);
        own.unsure = true;
        CheckCaseOnly(mode, own);
    }
}

TEST_CASE("gear items: each item's facts come from the departure's lists") {
    // One on the wall; a tool in the case and in the loadout; another tool nowhere.
    const fr::LoadoutState departure = Departure({kPistol, kOther}, Ids {kFish}, {kFish});
    const auto plans = fr::PlanGearItems(
        PutAway::Owned, departure, std::vector {Got(kPistol, false), Got(kFish, true, 3), Got(kCrowbarTool, true)});
    REQUIRE(plans);
    REQUIRE(plans->size() == 3);

    const fr::GearItemPlan& pistol = (*plans)[0];
    CHECK(pistol.id == kPistol);
    CHECK(pistol.plan.act);
    CHECK(pistol.plan.list == GearHome::Wall);
    CHECK(pistol.plan.trim);

    // Its spot in the case is taken: 47 keeps his three.
    const fr::GearItemPlan& fish = (*plans)[1];
    CHECK(fish.facts.packed == 1);
    CHECK(fish.plan.act);
    CHECK(fish.plan.list == GearHome::Case);
    CHECK_FALSE(fish.plan.trim);

    const fr::GearItemPlan& crowbar = (*plans)[2];
    CHECK(crowbar.plan.act);
    CHECK(crowbar.plan.list == GearHome::Case);
    CHECK(crowbar.plan.newToHome);
}

TEST_CASE("gear items: a tool lent from the case goes back, one it already had stays with 47") {
    const fr::LoadoutState departure = Departure({kPistol}, Ids {kFish}, {});
    fr::GearItem lent = Got(kFish, true);
    lent.lentCase = true;
    const auto returned = fr::PlanGearItems(PutAway::Owned, departure, std::vector {lent});
    REQUIRE(returned);
    CHECK((*returned)[0].plan.act);
    CHECK((*returned)[0].plan.trim);
    CHECK((*returned)[0].plan.keep == 0);

    // pro.repo unread: the case lists it, so it still has a home.
    lent.storable = lent.tool = false;
    const auto unread = fr::PlanGearItems(PutAway::Owned, departure, std::vector {lent});
    REQUIRE(unread);
    CHECK((*unread)[0].plan.list == GearHome::Case);
}

TEST_CASE("gear items: after the mod was paused or off, tools wait for a new case list though the loadout matches") {
    // Stored with one tool in the case. While the mod was away, that one left and the other entered.
    fr::OwnershipState before;
    before.live = Departure({kPistol}, Ids {kFish}, {kOther});
    REQUIRE(before.FreezeForMission());
    const std::vector items {Got(kPistol, false), Got(kFish, true), Got(kCrowbarTool, true)};

    for (const bool paused : {false, true}) {
        CAPTURE(paused);
        std::string file = before.FileText();

        if (paused) {
            fr::OwnershipState running = before;
            REQUIRE(running.MarkCaseStale());
            file = running.FileText();
        }
        else {
            const auto marked = fr::MarkFileCaseStale(file);
            REQUIRE(marked);
            file = *marked;
        }

        // The mission is started anew, or the safehouse changed something else first: a new snapshot.
        for (const bool refrozen : {false, true}) {
            CAPTURE(refrozen);
            fr::OwnershipState back;
            back.LoadFileText(file);

            if (refrozen)
                back.ApplyCpdSet(R"({"Name":"CpdSet","Value":{"PersistentItems":[")" + fr::FormatGuid(kPistol) +
                                     R"("]}})",
                                 true, 30);

            CHECK(back.FreezeForMission() == refrozen);
            // The hand-out gives what is stored.
            REQUIRE_FALSE(back.HealInventoryItems({kOther}, {}, true, 40).Changed());
            const auto plans = fr::PlanGearItems(PutAway::Owned, *back.departure, items);
            REQUIRE(plans);
            CHECK((*plans)[0].plan.act); // the wall isn't in doubt
            CHECK_FALSE((*plans)[1].plan.act);
            CHECK_FALSE((*plans)[2].plan.act);

            // The true case comes: the next mission plans from it.
            back.ApplyCpdSet(R"({"Name":"CpdSet","Value":{"TransientItems":[")" + fr::FormatGuid(kCrowbarTool) +
                                 R"("]}})",
                             true, 50);
            REQUIRE(back.FreezeForMission());
            const auto next = fr::PlanGearItems(PutAway::Owned, *back.departure, items);
            REQUIRE(next);
            CHECK((*next)[1].plan.newToHome);
            CHECK((*next)[2].plan.act);
            CHECK_FALSE((*next)[2].plan.trim); // the case keeps its own, 47 his
        }
    }
}

TEST_CASE("gear items: no copy of a tool is lost or made up, whatever way the item events miscount") {
    using Event = fr::HeroItemEvent;

    struct Scenario {
        const char* what;
        size_t carried; // how many 47 really has at the exit
        std::function<void(fr::HeroItemLedger&)> events;
        bool lentCase = false;
        bool briefcase = false;
        bool putAway = false; // the count is certain, so an empty spot in the case is filled
    };
    const std::vector<Scenario> scenarios {
        {"one stowed in a briefcase, then another picked up", 2,
         [](fr::HeroItemLedger& ledger) {
             ledger.Event(Event::PickedUp, kFish, 100.0);
             ledger.Event(Event::Removed, kFish, 103.0);
             ledger.Event(Event::PickedUp, kFish, 200.0);
         }},
        {"two picked up, one stowed just before the exit", 2,
         [](fr::HeroItemLedger& ledger) {
             ledger.Event(Event::PickedUp, kFish, 100.0);
             ledger.Event(Event::PickedUp, kFish, 101.0);
             ledger.Event(Event::Removed, kFish, 200.0);
         }},
        {"one stowed, another picked up and thrown, a third picked up", 2,
         [](fr::HeroItemLedger& ledger) {
             ledger.Event(Event::PickedUp, kFish, 100.0);
             ledger.Event(Event::Removed, kFish, 103.0);
             ledger.Event(Event::PickedUp, kFish, 200.0);
             ledger.Event(Event::Removed, kFish, 210.0);
             ledger.Event(Event::Thrown, kFish, 210.0);
             ledger.Event(Event::PickedUp, kFish, 300.0);
         }},
        {"the supplier's still in its briefcase, another picked up", 2,
         [](fr::HeroItemLedger& ledger) {
             ledger.SupplierBriefcase(kFish);
             ledger.Event(Event::PickedUp, kFish, 200.0);
         }},
        {"two reached him unseen, one of them dropped, a third picked up", 2,
         [](fr::HeroItemLedger& ledger) {
             ledger.Event(Event::Dropped, kFish, 100.0);
             ledger.Event(Event::PickedUp, kFish, 200.0);
         }},
        {"one picked up with no readable id, another with one", 2,
         [](fr::HeroItemLedger& ledger) {
             ledger.Unread();
             ledger.Event(Event::PickedUp, kFish, 200.0);
         }},
        {"a free one dropped, then two others picked up", 2,
         [](fr::HeroItemLedger& ledger) {
             ledger.Expect(kFish, true);
             ledger.Event(Event::PickedUp, kFish, 1.0);
             ledger.Event(Event::Dropped, kFish, 100.0);
             ledger.Event(Event::PickedUp, kFish, 200.0);
             ledger.Event(Event::PickedUp, kFish, 201.0);
         }},
        {"two packed without pickups, one dropped and picked up again at once", 2,
         [](fr::HeroItemLedger& ledger) {
             ledger.HandedOut(kFish);
             ledger.HandedOut(kFish);
             ledger.Event(Event::Dropped, kFish, 3.0);
             ledger.Event(Event::PickedUp, kFish, 4.0);
         }},
        {"one lent in a briefcase and still in it, another picked up", 2,
         [](fr::HeroItemLedger& ledger) { ledger.Event(Event::PickedUp, kFish, 300.0); }, true, true},
        {"one the randomizer spawned into a briefcase and still in it, another picked up", 2,
         [](fr::HeroItemLedger& ledger) { ledger.Event(Event::PickedUp, kFish, 300.0); }, false, true},
        {"a lent one whose creation failed but made it, another picked up", 2,
         [](fr::HeroItemLedger& ledger) {
             ledger.Expect(kFish);
             ledger.Retract(kFish);
             ledger.Event(Event::PickedUp, kFish, 300.0);
         }},
        // These add up: a drop, a throw (its two events in either order) and a pickup each.
        {"one dropped, one thrown, one kept", 1,
         [](fr::HeroItemLedger& ledger) {
             for (const double at : {100.0, 101.0, 102.0})
                 ledger.Event(Event::PickedUp, kFish, at);
             ledger.Event(Event::Dropped, kFish, 200.0);
             ledger.Event(Event::Removed, kFish, 300.0);
             ledger.Event(Event::Thrown, kFish, 300.0);
         },
         false, false, true},
        {"one thrown, two kept", 2,
         [](fr::HeroItemLedger& ledger) {
             for (const double at : {100.0, 101.0, 102.0})
                 ledger.Event(Event::PickedUp, kFish, at);
             ledger.Event(Event::Thrown, kFish, 300.0);
             ledger.Event(Event::Removed, kFish, 300.0);
         },
         false, false, true},
    };

    for (const Scenario& scenario : scenarios) {
        fr::HeroItemLedger ledger;
        scenario.events(ledger);
        fr::GearItem item = Got(kFish, true, ledger.Own(kFish));
        item.lentCase = scenario.lentCase;
        item.briefcase = scenario.briefcase;
        item.doubts = ledger.Doubts(kFish);

        // The departure's case with and without one of its own; a lent one is that one, and left it with 47.
        for (const bool listed : {false, true}) {
            if (scenario.lentCase && !listed)
                continue;

            const size_t home = listed && !scenario.lentCase ? 1 : 0;
            const auto plans =
                fr::PlanGearItems(PutAway::Owned, Departure({kPistol}, listed ? Ids {kFish} : Ids {}, {}),
                                  std::vector {item, Got(kCrowbarTool, true)});
            REQUIRE(plans);
            const fr::GearPlan& plan = (*plans)[0].plan;
            CAPTURE(scenario.what);
            CAPTURE(listed);

            if (!listed)
                CHECK(plan.act == scenario.putAway);

            for (const RemoveTakes takes : {RemoveTakes::One, RemoveTakes::All}) {
                CAPTURE(takes);
                Lists lists {home, 0};
                SendRound(lists, plan, true, takes);
                // The game takes the item off the case only when a plan is there to put it back: else what it does
                // with the case is its own.
                Fill(lists, {scenario.carried, plan.act, false});

                for (size_t round = 0; round < 4; ++round)
                    SendRound(lists, plan, false, takes);

                CHECK(lists.home + lists.loadout == home + scenario.carried);
            }
        }
    }
}

TEST_CASE("gear items: one tool's doubts leave the others' plans alone") {
    fr::HeroItemLedger ledger;
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 100.0);
    ledger.Event(fr::HeroItemEvent::Removed, kFish, 103.0);
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 200.0);
    ledger.Event(fr::HeroItemEvent::PickedUp, kCrowbarTool, 201.0);
    std::vector items {Got(kFish, true, ledger.Own(kFish)), Got(kCrowbarTool, true, ledger.Own(kCrowbarTool))};

    for (fr::GearItem& item : items)
        item.doubts = ledger.Doubts(item.id);

    const auto plans = fr::PlanGearItems(PutAway::Owned, Departure({kPistol}, Ids {}, {}), items);
    REQUIRE(plans);
    CHECK_FALSE((*plans)[0].plan.act);
    CHECK((*plans)[1].plan.act);
}

TEST_CASE("gear items: the case isn't filled for a tool it may no longer have") {
    // Listed once at departure. Lent in a briefcase, or lent by a creation that failed but may have made it: 47 may
    // have that very copy.
    const fr::LoadoutState departure = Departure({kPistol}, Ids {kFish}, {});
    fr::GearItem loan = Got(kFish, true);
    loan.lentCase = true;
    loan.briefcase = true;
    fr::HeroItemLedger ledger;
    ledger.Expect(kFish);
    ledger.Retract(kFish);
    ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 1.0);
    fr::GearItem failed = Got(kFish, true, ledger.Own(kFish));
    failed.doubts = ledger.Doubts(kFish);

    for (const fr::GearItem& item : {loan, failed}) {
        const auto plans = fr::PlanGearItems(PutAway::Owned, departure, std::vector {item});
        REQUIRE(plans);
        CHECK_FALSE((*plans)[0].plan.act);
    }
}

TEST_CASE("gear items: after a heal, tools are left alone and weapons put away, until a CpdSet carries the case") {
    const std::vector items {Got(kPistol, false), Got(kFish, true), Got(kCrowbarTool, true)};

    // The save changed while the mod was away; found in the safehouse, or only once the mission hands out.
    for (const bool inMission : {false, true}) {
        CAPTURE(inMission);
        fr::OwnershipState state;
        state.live = Departure({kPistol}, Ids {kFish}, {kOther});
        state.safehouseCpdSinceFreeze = true;

        if (!inMission)
            state.HealInventoryItems({}, {}, false, 20);

        REQUIRE(state.FreezeForMission());

        if (inMission)
            state.HealInventoryItems({}, {}, true, 20);

        const std::string file = state.FileText(); // the game is restarted before the exit
        fr::OwnershipState reloaded;
        reloaded.LoadFileText(file);
        REQUIRE(reloaded.departure);
        const auto plans = fr::PlanGearItems(PutAway::Owned, *reloaded.departure, items);
        REQUIRE(plans);
        CHECK((*plans)[0].plan.act);
        CHECK_FALSE((*plans)[1].plan.act);
        CHECK_FALSE((*plans)[2].plan.act);

        reloaded.ApplyCpdSet(R"({"Name":"CpdSet","Value":{"TransientItems":[")" + fr::FormatGuid(kFish) + R"("]}})",
                             true, 30);
        REQUIRE(reloaded.FreezeForMission());
        const auto next = fr::PlanGearItems(PutAway::Owned, *reloaded.departure, items);
        REQUIRE(next);

        for (const fr::GearItemPlan& item : *next)
            CHECK(item.plan.act);
    }
}

TEST_CASE("gear items: a second copy of a delivered tool is never deleted, whatever the item events said") {
    // A tool lent from the case or packed, its own ItemPickedUp sent or not, and one more picked up minutes later.
    for (const bool packed : {false, true}) {
        for (const bool ownPickup : {false, true}) {
            CAPTURE(packed);
            CAPTURE(ownPickup);
            fr::HeroItemLedger ledger;

            if (packed)
                ledger.HandedOut(kFish);
            else
                ledger.Expect(kFish);

            ledger.Tick(1.0);

            if (ownPickup)
                ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 1.0);

            ledger.Tick(300.0);
            ledger.Event(fr::HeroItemEvent::PickedUp, kFish, 301.0);

            fr::GearItem item = Got(kFish, true, ledger.Own(kFish));
            item.lentCase = !packed;
            item.doubts = ledger.Doubts(kFish);
            const fr::LoadoutState departure =
                packed ? Departure({kPistol}, Ids {}, {kFish}) : Departure({kPistol}, Ids {kFish}, {});
            const auto plans = fr::PlanGearItems(PutAway::Owned, departure, std::vector {item});
            REQUIRE(plans);
            const fr::GearPlan& plan = (*plans)[0].plan;
            CHECK(plan.act == ownPickup); // the count is certain only then

            for (const RemoveTakes takes : {RemoveTakes::One, RemoveTakes::All}) {
                CAPTURE(takes);
                // The lent one was taken off the case; the game fills the loadout with both, then the rounds run.
                Lists lists {0, 0};
                SendRound(lists, plan, true, takes);
                Fill(lists, {2, false, false});

                for (size_t round = 0; round < 4; ++round)
                    SendRound(lists, plan, false, takes);

                CHECK(lists.home + lists.loadout == 2);
                CHECK(lists.home == (ownPickup ? 1 : 0));
            }
        }
    }
}

TEST_CASE("gear items: a lent tool with no pickup at all still goes back") {
    fr::HeroItemLedger ledger;
    ledger.Expect(kFish);
    ledger.Tick(300.0);
    fr::GearItem item = Got(kFish, true, ledger.Own(kFish));
    item.lentCase = true;
    item.doubts = ledger.Doubts(kFish);
    const auto plans = fr::PlanGearItems(PutAway::Owned, Departure({kPistol}, Ids {kFish}, {}), std::vector {item});
    REQUIRE(plans);
    CHECK((*plans)[0].plan.act);
    CHECK((*plans)[0].plan.keep == 0);
}

TEST_CASE("gear items: a lent weapon the item events never saw goes back with the setting off") {
    fr::GearItem lent;
    lent.id = kPistol;
    lent.lentWall = true;
    const auto plans = fr::PlanGearItems(PutAway::Off, Departure({kPistol}, Ids {}, {}), std::vector {lent});
    REQUIRE(plans);
    CHECK((*plans)[0].plan.act);
    CHECK((*plans)[0].plan.list == GearHome::Wall);
    CHECK((*plans)[0].plan.trim);
}

TEST_CASE("gear items: a departure without the wall or the loadout plans nothing") {
    const std::vector items {Got(kPistol, false), Got(kFish, true)};
    fr::LoadoutState noWall = Departure({kPistol}, Ids {}, {});
    noWall.lists.erase("PersistentItems");
    CHECK_FALSE(fr::PlanGearItems(PutAway::All, noWall, items));
    fr::LoadoutState noLoadout = Departure({kPistol}, Ids {}, {});
    noLoadout.lists.erase("InventoryItems");
    CHECK_FALSE(fr::PlanGearItems(PutAway::All, noLoadout, items));
}

TEST_CASE("gear items: a departure without the case leaves tools alone, not weapons") {
    const auto plans = fr::PlanGearItems(PutAway::All, Departure({kPistol}, std::nullopt, {}),
                                         std::vector {Got(kFish, true), Got(kPistol, false), Got(kOther, false)});
    REQUIRE(plans);
    CHECK_FALSE((*plans)[0].plan.act);
    CHECK((*plans)[1].plan.act);
    CHECK((*plans)[2].plan.act);
}

TEST_CASE("gear items: an empty wall stays empty") {
    const auto plans =
        fr::PlanGearItems(PutAway::All, Departure({}, Ids {}, {}), std::vector {Got(kPistol, false), Got(kFish, true)});
    REQUIRE(plans);
    CHECK_FALSE((*plans)[0].plan.act);
    CHECK((*plans)[1].plan.act);
}

TEST_CASE("gear items: of two twins new to one home, only the first goes there") {
    const std::vector both {Got(kCrowbarTool, true), Got(kCrowbarWall, true)};
    const auto plans = fr::PlanGearItems(PutAway::Owned, Departure({kPistol}, Ids {}, {}), both);
    REQUIRE(plans);
    CHECK((*plans)[0].plan.act);
    CHECK_FALSE((*plans)[1].plan.act);

    // The first is used up: the second goes in.
    const std::vector usedUp {Got(kCrowbarTool, true, 0), Got(kCrowbarWall, true)};
    const auto second = fr::PlanGearItems(PutAway::Owned, Departure({kPistol}, Ids {}, {}), usedUp);
    REQUIRE(second);
    CHECK_FALSE((*second)[0].plan.act);
    CHECK((*second)[1].plan.act);

    // The second was in the case already: it stays there, and the first with 47.
    const auto owned = fr::PlanGearItems(PutAway::Owned, Departure({kPistol}, Ids {kCrowbarWall}, {}), both);
    REQUIRE(owned);
    CHECK_FALSE((*owned)[0].plan.act);
    CHECK((*owned)[1].plan.act);

    // Both were: both stay.
    const auto bothOwned =
        fr::PlanGearItems(PutAway::Owned, Departure({kPistol}, Ids {kCrowbarTool, kCrowbarWall}, {}), both);
    REQUIRE(bothOwned);
    CHECK((*bothOwned)[0].plan.act);
    CHECK((*bothOwned)[1].plan.act);
}

TEST_CASE("gear items: twins with different homes both go home") {
    const auto plans = fr::PlanGearItems(PutAway::All, Departure({kPistol}, Ids {}, {}),
                                         std::vector {Got(kCrowbarTool, true), Got(kCrowbarWall, false)});
    REQUIRE(plans);
    CHECK((*plans)[0].plan.act);
    CHECK((*plans)[0].plan.list == GearHome::Case);
    CHECK((*plans)[1].plan.act);
    CHECK((*plans)[1].plan.list == GearHome::Wall);
}

TEST_CASE("gear rounds: a weapon ends on the wall and not in the loadout") {
    // The wall's own, with one or two carried copies; a new one under All; a lent one with the setting off.
    CheckEveryOrder(WallItem(1), PutAway::Owned, {1, 0}, 1, 0);
    CheckEveryOrder(WallItem(1, 2), PutAway::Owned, {1, 0}, 2, 0);
    CheckEveryOrder(WallItem(0), PutAway::All, {0, 0}, 1, 0);
    CheckEveryOrder(LentGun(), PutAway::Off, {1, 0}, 1, 0);
}

TEST_CASE("gear rounds: a weapon the item events missed is not doubled, and one 47 no longer has is not lost") {
    for (fr::GearFacts facts : {WallItem(1), LentGun()}) {
        facts.carried = 0;
        // In a closed briefcase: the game saves it all the same.
        CheckEveryOrder(facts, PutAway::Owned, {1, 0}, 1, 0);
        // Dropped.
        CheckEveryOrder(facts, PutAway::Owned, {1, 0}, 0, 0);
    }
}

TEST_CASE("gear rounds: a tool fills its empty spot and 47 keeps the rest") {
    for (const size_t carried : {1, 2, 3})
        CheckEveryOrder(CaseItem(0, carried), PutAway::Owned, {0, 0}, carried, carried - 1);

    // Packed one, picked up another; the loadout may still list the packed one when the game fills it.
    CheckEveryOrder(CaseItem(0, 2, 1), PutAway::Owned, {0, 0}, 2, 1);
    CheckEveryOrder(CaseItem(0, 2, 1), PutAway::Owned, {0, 1}, 2, 1);
}

TEST_CASE("gear rounds: a lent tool the case still lists goes back in the case") {
    // The departure's case has one, the lent one: inCase is 0.
    CheckEveryOrder(CaseItem(0, 1), PutAway::Owned, {1, 0}, 1, 0);
}

TEST_CASE("gear rounds: the case's own tool stays, and the loadout is what the game made it") {
    const fr::GearPlan plan = fr::PlanGear(PutAway::Owned, CaseItem(1, 2));

    for (const RemoveTakes takes : {RemoveTakes::One, RemoveTakes::All}) {
        CAPTURE(takes);
        Lists lists {1, 0};
        SendRound(lists, plan, true, takes);
        Fill(lists, {2, true, false});
        SendRound(lists, plan, false, takes);
        SendRound(lists, plan, false, takes);
        CHECK(lists.home == 1);
        CHECK(lists.loadout == 2);
    }
}

TEST_CASE("gear rounds: the exit round leaves out copies 47 keeps and items new to their home") {
    // 47 keeps copies.
    CHECK(fr::GearRoundSignals(fr::PlanGear(PutAway::Owned, CaseItem(0, 2)), true).empty());
    CHECK(fr::GearRoundSignals(fr::PlanGear(PutAway::Owned, CaseItem(0, 2, 1)), true).empty());
    // The home had none.
    CHECK(fr::GearRoundSignals(fr::PlanGear(PutAway::Owned, CaseItem(0, 1)), true).empty());
    CHECK(fr::GearRoundSignals(fr::PlanGear(PutAway::All, WallItem(0)), true).empty());

    // Every other plan's exit round is a frame round.
    for (const fr::GearFacts& facts : {WallItem(1), LentGun(), CaseItem(1, 2)}) {
        const fr::GearPlan plan = fr::PlanGear(PutAway::Owned, facts);
        CHECK_FALSE(fr::GearRoundSignals(plan, true).empty());
        CHECK(fr::GearRoundSignals(plan, true) == fr::GearRoundSignals(plan, false));
    }
}

TEST_CASE("gear rounds: a save right after the exit round never holds a double of a weapon the wall had") {
    // The save came before any frame, so the exit round is all there was. The game moves the item, so the wall loses
    // its copy: filled before the round, all is put away; filled after it, the result is the game's own.
    for (const fr::GearFacts& facts : {WallItem(1), LentGun()}) {
        const fr::GearPlan plan = fr::PlanGear(PutAway::Owned, facts);

        for (const RemoveTakes takes : {RemoveTakes::One, RemoveTakes::All}) {
            CAPTURE(takes);
            Lists before {1, 0};
            Fill(before, {1, true, false});
            SendRound(before, plan, true, takes);
            CHECK(fr::JudgeGearSave(plan, before.home, before.loadout) == GearVerdict::Ok);

            Lists after {1, 0};
            SendRound(after, plan, true, takes);
            Fill(after, {1, true, false});
            CHECK(after.home + after.loadout == 1);
            CHECK(fr::JudgeGearSave(plan, after.home, after.loadout) == GearVerdict::NotPutAway);
        }
    }
}

TEST_CASE("gear rounds: a save right after the exit round never holds a double of an item new to its home") {
    // The game may leave a home copy that was not there at departure, so none may be added before it fills the loadout.
    const std::vector<std::pair<PutAway, fr::GearFacts>> cases {
        {PutAway::All, WallItem(0)},
        {PutAway::Owned, CaseItem(0, 1)},
        {PutAway::Owned, CaseItem(0, 3)},
    };

    for (const auto& [mode, facts] : cases) {
        const fr::GearPlan plan = fr::PlanGear(mode, facts);

        for (const RemoveTakes takes : {RemoveTakes::One, RemoveTakes::All}) {
            for (const bool strips : {false, true}) {
                for (const bool filledFirst : {false, true}) {
                    CAPTURE(facts.carried);
                    CAPTURE(takes);
                    CAPTURE(strips);
                    CAPTURE(filledFirst);
                    const GameFill fill {facts.carried, strips, false};
                    Lists lists {0, 0};

                    if (filledFirst)
                        Fill(lists, fill);

                    SendRound(lists, plan, true, takes);

                    if (!filledFirst)
                        Fill(lists, fill);

                    CHECK(lists.home + lists.loadout == facts.carried);
                    CHECK(fr::JudgeGearSave(plan, lists.home, lists.loadout) == GearVerdict::NotPutAway);
                }
            }
        }
    }
}

TEST_CASE("gear rounds: a signal that faults never costs the only copy, and the next round puts it right") {
    const std::vector<std::pair<PutAway, fr::GearFacts>> cases {
        {PutAway::Owned, WallItem(1)},
        {PutAway::All, WallItem(0)},
        {PutAway::Owned, CaseItem(0, 1)},
        {PutAway::Owned, CaseItem(0, 3)},
    };

    for (const auto& [mode, facts] : cases) {
        const fr::GearPlan plan = fr::PlanGear(mode, facts);
        const size_t signals = 2 + plan.removes + plan.keep;

        for (const RemoveTakes takes : {RemoveTakes::One, RemoveTakes::All}) {
            for (size_t failAt = 1; failAt <= signals; ++failAt) {
                CAPTURE(facts.carried);
                CAPTURE(takes);
                CAPTURE(failAt);
                // The game has moved 47's copies to the loadout.
                Lists lists {0, facts.carried};
                CHECK_FALSE(SendRound(lists, plan, false, takes, failAt));
                CHECK(lists.home + lists.loadout >= 1);

                // The home list's edit failed: the loadout still has every copy.
                if (failAt <= 2)
                    CHECK(lists.loadout == facts.carried);

                CHECK(SendRound(lists, plan, false, takes));
                CHECK(fr::JudgeGearSave(plan, lists.home, lists.loadout) == GearVerdict::Ok);
            }
        }
    }
}

TEST_CASE("gear save: the verdict on an item put away whole") {
    const fr::GearPlan plan = fr::PlanGear(PutAway::Owned, WallItem(1));
    CHECK(fr::JudgeGearSave(plan, 1, 0) == GearVerdict::Ok);
    CHECK(fr::JudgeGearSave(plan, 0, 1) == GearVerdict::NotPutAway);
    CHECK(fr::JudgeGearSave(plan, 0, 0) == GearVerdict::Missing);
    CHECK(fr::JudgeGearSave(plan, 2, 0) == GearVerdict::Doubled);
    CHECK(fr::JudgeGearSave(plan, 1, 1) == GearVerdict::Doubled);
    CHECK(fr::JudgeGearSave(plan, std::nullopt, 0) == GearVerdict::Unknown);
}

TEST_CASE("gear save: the verdict on a tool 47 keeps copies of") {
    const fr::GearPlan plan = fr::PlanGear(PutAway::Owned, CaseItem(0, 3)); // one in the case, two on him
    CHECK(fr::JudgeGearSave(plan, 1, 2) == GearVerdict::Ok);
    CHECK(fr::JudgeGearSave(plan, 0, 3) == GearVerdict::NotPutAway);
    CHECK(fr::JudgeGearSave(plan, 0, 2) == GearVerdict::Missing);
    CHECK(fr::JudgeGearSave(plan, 1, 1) == GearVerdict::Missing);
    CHECK(fr::JudgeGearSave(plan, 1, 3) == GearVerdict::Doubled);
    CHECK(fr::JudgeGearSave(plan, 2, 2) == GearVerdict::Doubled);
}

TEST_CASE("gear save: the verdict on a case tool whose loadout copies are the game's") {
    const fr::GearPlan plan = fr::PlanGear(PutAway::Owned, CaseItem(1, 2));

    // Any number on 47 is fine.
    for (const size_t loadout : {0, 1, 2, 3})
        CHECK(fr::JudgeGearSave(plan, 1, loadout) == GearVerdict::Ok);

    CHECK(fr::JudgeGearSave(plan, 0, 2) == GearVerdict::NotPutAway);
    CHECK(fr::JudgeGearSave(plan, 0, 0) == GearVerdict::Missing);
    CHECK(fr::JudgeGearSave(plan, 2, 2) == GearVerdict::Doubled);
}
