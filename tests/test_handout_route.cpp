#include "doctest.h"

#include "HandoutRoute.h"

#include <optional>
#include <vector>

TEST_CASE("handout route: only 'exited to menu' sends the item to 47") {
    CHECK(fr::JudgeHandoutRoute(10) == fr::HandoutRoute::ToHero);
    CHECK(fr::JudgeHandoutRoute(fr::kGameflowExitedToMenu) == fr::HandoutRoute::ToHero);
}

TEST_CASE("handout route: the showdown's lost and won, other indexes and an unreadable one are left to the game") {
    // 15 and 16 also make the game's poll true; they are not this fix's case.
    CHECK(fr::JudgeHandoutRoute(15) == fr::HandoutRoute::Keep);
    CHECK(fr::JudgeHandoutRoute(16) == fr::HandoutRoute::Keep);

    for (int32_t s_Index : {0, 2, 3, 12, 13, 17, 21, 31, -1})
        CHECK(fr::JudgeHandoutRoute(s_Index) == fr::HandoutRoute::Keep);

    CHECK(fr::JudgeHandoutRoute(std::nullopt) == fr::HandoutRoute::Keep);
}

TEST_CASE("handout route: gameflow indexes are named for the log") {
    CHECK(fr::DescribeGameflowIndex(10) == "10 (exited to menu)");
    CHECK(fr::DescribeGameflowIndex(13) == "13 (mild mission won)");
    CHECK(fr::DescribeGameflowIndex(16) == "16 (showdown won)");
    CHECK(fr::DescribeGameflowIndex(7) == "7");
}

TEST_CASE("handout route: the entity ids are the evergreen_setup ones") {
    CHECK(fr::kGameflowPollId == 0xd709ad3ad59c486eull);
    CHECK(fr::kGameflowIndexId == 0x8b7ec53cdb27b412ull);
}

namespace {

fr::HandoutItemArrival Arrival(const char* text, std::optional<int32_t> cost, bool pickedUp = false) {
    return {text, cost, pickedUp};
}

} // namespace

TEST_CASE("handout route: hand-out arrival by GearSlotsUsed, with ItemPickedUp only as detail") {
    // The hand-out route's case: 6 handed out, only the ICA 19 sent ItemPickedUp, GearSlotsUsed 0 -> 10.
    const std::vector<fr::HandoutItemArrival> s_Route {
        Arrival("Emetic", 1),  Arrival("Rope", 1),    Arrival("Kalmer", 2),
        Arrival("Syringe", 1), Arrival("Bartoli", 2), Arrival("ICA 19", 2, true),
    };
    const fr::HandoutArrival s_All = fr::JudgeHandoutArrival(s_Route, 0, 10);
    CHECK(s_All.verdict == fr::HandoutVerdict::AllBySlots);
    CHECK(s_All.text == "all 6 arrived: GearSlotsUsed went from 0 to 10, which covers the 9 slots they cost "
                        "(ItemPickedUp for 1 of them)");

    // Exactly covered counts too.
    CHECK(fr::JudgeHandoutArrival(s_Route, 1, 10).verdict == fr::HandoutVerdict::AllBySlots);

    // Short, and more than one item could be the missing one: the shortfall in slots, no names claimed.
    const fr::HandoutArrival s_Short = fr::JudgeHandoutArrival(s_Route, 0, 7);
    CHECK(s_Short.verdict == fr::HandoutVerdict::Short);
    CHECK(s_Short.text == "NOT all arrived: GearSlotsUsed went from 0 to 7, 2 slots short of the 9 slots they cost; "
                          "one or more of these may be missing (no ItemPickedUp): Emetic, Rope, Kalmer, Syringe, "
                          "Bartoli");

    // No slots left beyond the ItemPickedUp item: every costly item without ItemPickedUp is missing.
    const fr::HandoutArrival s_None = fr::JudgeHandoutArrival(s_Route, 0, 2);
    CHECK(s_None.verdict == fr::HandoutVerdict::Short);
    CHECK(s_None.text == "NOT all arrived: GearSlotsUsed went from 0 to 2, 7 slots short of the 9 slots they cost; "
                         "missing: Emetic, Rope, Kalmer, Syringe, Bartoli (no ItemPickedUp, and no slots are left for "
                         "them)");

    // A cost unknown: no judgment, and no claim that the items failed.
    std::vector<fr::HandoutItemArrival> s_Unknown = s_Route;
    s_Unknown[1].cost.reset();
    const fr::HandoutArrival s_NoCost = fr::JudgeHandoutArrival(s_Unknown, 0, 10);
    CHECK(s_NoCost.verdict == fr::HandoutVerdict::Unknown);
    CHECK(s_NoCost.text == "no ItemPickedUp for: Emetic, Rope, Kalmer, Syringe, Bartoli; GearSlotsUsed went from 0 to "
                           "10 (some slot costs are unknown), so they may still have arrived");

    // GearSlotsUsed not seen (a mission): the same.
    const fr::HandoutArrival s_NoSlots = fr::JudgeHandoutArrival(s_Route, 0, std::nullopt);
    CHECK(s_NoSlots.verdict == fr::HandoutVerdict::Unknown);
    CHECK(s_NoSlots.text == "no ItemPickedUp for: Emetic, Rope, Kalmer, Syringe, Bartoli; GearSlotsUsed was not seen, "
                            "so they may still have arrived");
}

TEST_CASE("handout route: hand-out arrival edge cases") {
    CHECK(fr::JudgeHandoutArrival({}, 0, 0).verdict == fr::HandoutVerdict::None);

    // Every item sent ItemPickedUp: arrived, whatever the slots say.
    const std::vector<fr::HandoutItemArrival> s_Picked {Arrival("A", 1, true), Arrival("B", std::nullopt, true)};
    const fr::HandoutArrival s_All = fr::JudgeHandoutArrival(s_Picked, 0, std::nullopt);
    CHECK(s_All.verdict == fr::HandoutVerdict::AllPickedUp);
    CHECK(s_All.text == "all 2 arrived (each sent ItemPickedUp)");

    // Only one item without ItemPickedUp costs slots: it is the missing one.
    const std::vector<fr::HandoutItemArrival> s_One {Arrival("A", 2, true), Arrival("B", 3), Arrival("Free", 0)};
    const fr::HandoutArrival s_Short = fr::JudgeHandoutArrival(s_One, 0, 4);
    CHECK(s_Short.verdict == fr::HandoutVerdict::Short);
    CHECK(s_Short.text == "NOT all arrived: GearSlotsUsed went from 0 to 4, 1 slot short of the 5 slots they cost; "
                          "missing: B (the only item without ItemPickedUp that costs slots)");

    // Covered, but a free item without ItemPickedUp can't be confirmed by slots.
    const fr::HandoutArrival s_Covered = fr::JudgeHandoutArrival(s_One, 0, 5);
    CHECK(s_Covered.verdict == fr::HandoutVerdict::AllBySlots);
    CHECK(s_Covered.text == "2 of 3 arrived: GearSlotsUsed went from 0 to 5, which covers the 5 slots they cost "
                            "(ItemPickedUp for 1 of them); these cost no slots and sent no ItemPickedUp, so neither "
                            "can confirm them: Free");

    // Short although every costly item sent ItemPickedUp: the costs are suspect, nothing is named.
    const std::vector<fr::HandoutItemArrival> s_Odd {Arrival("A", 2, true), Arrival("Free", 0)};
    const fr::HandoutArrival s_Off = fr::JudgeHandoutArrival(s_Odd, 0, 1);
    CHECK(s_Off.verdict == fr::HandoutVerdict::Short);
    CHECK(s_Off.text == "NOT all arrived: GearSlotsUsed went from 0 to 1, 1 slot short of the 2 slots they cost; yet "
                        "every item that costs slots sent ItemPickedUp, so the costs may be off");
}
