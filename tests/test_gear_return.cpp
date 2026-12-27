#include "doctest.h"

#include "GearReturn.h"
#include "Guid.h"
#include "PickupNotice.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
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

void SendRound(Lists& lists, const fr::GearPlan& plan, bool exitRound, RemoveTakes takes) {
    const fr::GearList home = plan.list == GearHome::Case ? fr::GearList::Case : fr::GearList::Wall;

    for (const fr::GearListEdit& edit : fr::GearRoundSignals(plan, exitRound)) {
        // Never the other home list.
        REQUIRE((edit.list == home || edit.list == fr::GearList::Loadout));
        size_t& count = edit.list == home ? lists.home : lists.loadout;

        for (size_t i = 0; i < edit.removes; ++i)
            count = takes == RemoveTakes::All || count == 0 ? 0 : count - 1;

        count += edit.pushes;
    }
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

TEST_CASE("gear rounds: the exit round leaves out an item 47 keeps copies of") {
    CHECK(fr::GearRoundSignals(fr::PlanGear(PutAway::Owned, CaseItem(0, 2)), true).empty());
    CHECK(fr::GearRoundSignals(fr::PlanGear(PutAway::Owned, CaseItem(0, 2, 1)), true).empty());

    // Every other plan's exit round is a frame round.
    for (const fr::GearFacts& facts : {WallItem(1), CaseItem(0, 1), CaseItem(1, 2)}) {
        const fr::GearPlan plan = fr::PlanGear(PutAway::Owned, facts);
        CHECK_FALSE(fr::GearRoundSignals(plan, true).empty());
        CHECK(fr::GearRoundSignals(plan, true) == fr::GearRoundSignals(plan, false));
    }
}

TEST_CASE("gear rounds: a save right after the exit round never holds a double") {
    // The save came before any frame, so the exit round is all there was. The game moves the item, so its home loses
    // the copy: filled before the round, all is put away; filled after it, the result is the game's own.
    for (const fr::GearFacts& facts : {WallItem(1), LentGun(), CaseItem(0, 1)}) {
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

TEST_CASE("gear save: the verdict on an item put away whole") {
    const fr::GearPlan plan = fr::PlanGear(PutAway::Owned, WallItem(1));
    CHECK(fr::JudgeGearSave(plan, 1, 0) == GearVerdict::Ok);
    CHECK(fr::JudgeGearSave(plan, 0, 1) == GearVerdict::NotPutAway);
    CHECK(fr::JudgeGearSave(plan, 0, 0) == GearVerdict::Missing);
    CHECK(fr::JudgeGearSave(plan, 2, 0) == GearVerdict::Doubled);
    CHECK(fr::JudgeGearSave(plan, 1, 1) == GearVerdict::Doubled);
    CHECK(fr::JudgeGearSave(plan, std::nullopt, 0) == GearVerdict::Unknown);
    CHECK(fr::JudgeGearSave(plan, 1, std::nullopt) == GearVerdict::Unknown);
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
