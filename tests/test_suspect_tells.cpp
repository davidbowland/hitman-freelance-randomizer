#include "doctest.h"

#include "SuspectTells.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

using fr::looks::Look;
using fr::looks::Pick;
using fr::looks::PickResult;
using fr::looks::Sight;
using fr::looks::SuspectInView;
using fr::tells::Act;
using fr::tells::ActSet;
using fr::tells::Notes;
using fr::tells::ParseRows;
using fr::tells::Rows;
using fr::tells::Viewing;

namespace {

using Bytes = std::array<int8_t, 7>;

// The camera's looks in the probe's showdown, "0 1 2 6".
constexpr std::array<Look, 4> kClues {Look::Glasses, Look::Earrings, Look::Necklace, Look::BlackHair};

// The provider's bytes with those looks and the given agenda and tells.
Bytes RowsOf(int8_t p_Agenda, int8_t p_TellA, int8_t p_TellB) {
    return {p_Agenda, p_TellA, p_TellB, 0, 1, 2, 6};
}

ActSet SetOf(std::initializer_list<Act> p_Acts) {
    ActSet s_Set;

    for (const Act s_Act : p_Acts)
        s_Set.Add(s_Act);

    return s_Set;
}

// The checks shown for a suspect with p_Notes beside the rows p_Bytes describe.
std::array<bool, 3> ChecksFor(const Bytes& p_Bytes, const ActSet& p_Notes) {
    const std::optional<Rows> rows = ParseRows(p_Bytes, kClues);
    REQUIRE(rows);
    return fr::tells::RowChecks(*rows, p_Notes);
}

// A suspect at one poll: how the camera has it, and what it is doing.
struct Person {
    SuspectInView view;
    std::optional<int> target;
    ActSet performing;
    bool alive = true;
};

constexpr SuspectInView kInView {true, Sight::Judged, true, true, true};
constexpr SuspectInView kComingIntoView {true, Sight::Judged, false, true, true}; // ray clear, gate not settled
constexpr SuspectInView kNotRayedYet {true, Sight::Unjudged, false, false, true};
constexpr SuspectInView kTooFar {true, Sight::OutOfRange, false, false, true};
constexpr SuspectInView kBehindWall {true, Sight::Judged, false, false, true};
constexpr SuspectInView kOutsideCircle {false, Sight::Judged, true, true, true};

PickResult PickAmong(const std::vector<Person>& p_People) {
    std::vector<SuspectInView> views;

    for (const Person& person : p_People)
        views.push_back(person.view);

    return fr::looks::PickOf(views);
}

// One poll by our own check alone, the game having no one in view: every confirmed suspect earns what it is doing.
void EarnAll(Notes& p_Notes, const std::vector<Person>& p_People) {
    const PickResult pick = PickAmong(p_People);

    for (size_t i = 0; i < p_People.size(); ++i) {
        if (pick.confirmed[i])
            fr::tells::Earn(p_Notes, {p_People[i].alive, p_People[i].target}, p_People[i].performing);
    }
}

// The checks drawn for our own pick, the camera's STATUS box naming nobody, beside the rows handover, thirsty, hungry.
std::array<bool, 3> Shown(const Notes& p_Notes, const std::vector<Person>& p_People) {
    std::vector<std::array<bool, 3>> checks;

    for (const Person& person : p_People)
        checks.push_back(ChecksFor(RowsOf(0, 5, 6), person.target ? p_Notes.Of(*person.target) : ActSet {}));

    return fr::tells::ShownChecks(PickAmong(p_People), checks);
}

} // namespace

TEST_CASE("TargetNumber reads the 12 target keywords in any case") {
    using fr::tells::TargetNumber;
    CHECK(TargetNumber("EVERGREEN_TARGET_01") == 1);
    CHECK(TargetNumber("EVERGREEN_TARGET_09") == 9);
    CHECK(TargetNumber("EVERGREEN_TARGET_10") == 10);
    CHECK(TargetNumber("EVERGREEN_TARGET_12") == 12);
    CHECK(TargetNumber("evergreen_Target_04") == 4);
}

TEST_CASE("TargetNumber takes no other keyword") {
    for (const std::string_view keyword :
         {"", "EVERGREEN_TARGET_", "EVERGREEN_TARGET_00", "EVERGREEN_TARGET_13", "EVERGREEN_TARGET_99",
          "EVERGREEN_TARGET_1", "EVERGREEN_TARGET_001", "EVERGREEN_TARGET_011", "EVERGREEN_TARGET_1A",
          "EVERGREEN_TARGET_A1", "EVERGREEN_TARGET_-1", "EVERGREEN_TARGET_ 1", "EVERGREEN_TARGET_01 ",
          "XEVERGREEN_TARGET_01", "EVERGREEN_SUSPECT_TARGET"}) {
        CAPTURE(keyword);
        CHECK_FALSE(fr::tells::TargetNumber(keyword));
    }
}

TEST_CASE("ActSet holds each act apart from the others") {
    for (size_t i = 0; i < fr::tells::kActCount; ++i) {
        const ActSet one = SetOf({static_cast<Act>(i)});

        for (size_t j = 0; j < fr::tells::kActCount; ++j) {
            CAPTURE(i);
            CAPTURE(j);
            CHECK(one.Has(static_cast<Act>(j)) == (i == j));
        }
    }

    CHECK(SetOf({Act::Smoker, Act::Secret}) == SetOf({Act::Secret, Act::Smoker, Act::Smoker}));
    CHECK_FALSE(SetOf({Act::Smoker}) == SetOf({Act::Secret}));
}

TEST_CASE("ParseRows reads the rows in the order they are shown") {
    // As read in the probe run: handover, thirsty, hungry.
    const std::optional<Rows> rows = ParseRows(RowsOf(0, 5, 6), kClues);
    REQUIRE(rows);
    CHECK(rows->acts[0] == Act::Handover);
    CHECK(rows->acts[1] == Act::Thirsty);
    CHECK(rows->acts[2] == Act::Hungry);
}

TEST_CASE("ParseRows knows every agenda and tell the game numbers") {
    constexpr std::array<Act, 3> agendas {Act::Handover, Act::Business, Act::Secret};
    constexpr std::array<Act, 7> tells {Act::Smoker,  Act::Allergic, Act::SweetTooth, Act::Bookworm,
                                        Act::Nervous, Act::Thirsty,  Act::Hungry};

    for (size_t i = 0; i < agendas.size(); ++i) {
        CAPTURE(i);
        const std::optional<Rows> rows = ParseRows(RowsOf(static_cast<int8_t>(i), -1, -1), kClues);
        REQUIRE(rows);
        CHECK(rows->acts[0] == agendas[i]);
    }

    for (size_t i = 0; i < tells.size(); ++i) {
        CAPTURE(i);
        const auto byte = static_cast<int8_t>(i);
        const std::optional<Rows> asA = ParseRows(RowsOf(-1, byte, -1), kClues);
        const std::optional<Rows> asB = ParseRows(RowsOf(-1, -1, byte), kClues);
        REQUIRE(asA);
        REQUIRE(asB);
        CHECK(asA->acts[1] == tells[i]);
        CHECK_FALSE(asA->acts[2]);
        CHECK(asB->acts[2] == tells[i]);
        CHECK_FALSE(asB->acts[1]);
    }
}

TEST_CASE("ParseRows: a row not revealed yet, or no meeting, holds no act") {
    for (const int8_t agenda : {int8_t {-1}, int8_t {3}}) {
        CAPTURE(agenda);
        const std::optional<Rows> rows = ParseRows(RowsOf(agenda, -1, -1), kClues);
        REQUIRE(rows);
        CHECK_FALSE(rows->acts[0]);
        CHECK_FALSE(rows->acts[1]);
        CHECK_FALSE(rows->acts[2]);
    }
}

TEST_CASE("ParseRows refuses an agenda or tell byte out of range, and one tell listed twice") {
    for (const Bytes& bytes : {RowsOf(4, 0, 1), RowsOf(-2, 0, 1), RowsOf(0, 7, 1), RowsOf(0, -2, 1), RowsOf(0, 1, 7),
                               RowsOf(0, 1, -2), RowsOf(127, 0, 1), RowsOf(0, -128, 1), RowsOf(0, 4, 4)}) {
        CAPTURE(int {bytes[0]});
        CAPTURE(int {bytes[1]});
        CAPTURE(int {bytes[2]});
        CHECK_FALSE(ParseRows(bytes, kClues));
    }
}

TEST_CASE("ParseRows trusts the bytes only when their looks are the clue list, in order") {
    CHECK(ParseRows({0, 5, 6, 0, 1, 2, 6}, kClues));
    CHECK_FALSE(ParseRows({0, 5, 6, 0, 1, 2, 7}, kClues));  // another hair
    CHECK_FALSE(ParseRows({0, 5, 6, 1, 0, 2, 6}, kClues));  // another order
    CHECK_FALSE(ParseRows({0, 5, 6, 0, 1, 2, -1}, kClues)); // one still unknown
    CHECK_FALSE(ParseRows({-1, -1, -1, -1, -1, -1, -1}, kClues));
    CHECK_FALSE(ParseRows({0, 0, 0, 0, 0, 0, 0}, kClues));

    // A clue list of any other length matches nothing.
    CHECK_FALSE(ParseRows(RowsOf(0, 5, 6), {}));
    CHECK_FALSE(ParseRows(RowsOf(0, 5, 6), std::span(kClues).first(3)));
    const std::vector<Look> five {Look::Glasses, Look::Earrings, Look::Necklace, Look::BlackHair, Look::Bald};
    CHECK_FALSE(ParseRows(RowsOf(0, 5, 6), five));
}

TEST_CASE("Notes keep each target's acts apart and say which are new") {
    Notes notes;
    CHECK(notes.Add(1, Act::Smoker));
    CHECK_FALSE(notes.Add(1, Act::Smoker));
    CHECK(notes.Add(1, Act::Business));
    CHECK(notes.Add(12, Act::Smoker));

    CHECK(notes.Of(1) == SetOf({Act::Smoker, Act::Business}));
    CHECK(notes.Of(12) == SetOf({Act::Smoker}));
    CHECK(notes.Of(2) == ActSet {});
}

TEST_CASE("Notes ignore numbers outside 1 to 12") {
    Notes notes;

    for (const int target : {0, 13, -1, 1000}) {
        CAPTURE(target);
        CHECK_FALSE(notes.Add(target, Act::Hungry));
        CHECK(notes.Of(target) == ActSet {});
    }

    for (int target = 1; target <= 12; ++target)
        CHECK(notes.Of(target) == ActSet {});
}

TEST_CASE("Earn notes what a suspect is seen doing, and returns only what is new") {
    Notes notes;
    const Viewing viewing {true, 4};
    CHECK(fr::tells::Earn(notes, viewing, SetOf({Act::Hungry})) == SetOf({Act::Hungry}));
    CHECK(notes.Of(4) == SetOf({Act::Hungry}));

    // Still eating at the next poll, now in a meeting too.
    CHECK(fr::tells::Earn(notes, viewing, SetOf({Act::Hungry, Act::Secret})) == SetOf({Act::Secret}));
    CHECK(fr::tells::Earn(notes, viewing, SetOf({Act::Hungry, Act::Secret})) == ActSet {});

    // The act over, its note stays; another suspect's notes are their own.
    CHECK(fr::tells::Earn(notes, viewing, {}) == ActSet {});
    CHECK(notes.Of(4) == SetOf({Act::Hungry, Act::Secret}));
    CHECK(fr::tells::Earn(notes, {true, 5}, SetOf({Act::Hungry})) == SetOf({Act::Hungry}));
    CHECK(notes.Of(5) == SetOf({Act::Hungry}));
}

TEST_CASE("Earn adds nothing unless the suspect is alive and numbered") {
    Notes notes;
    REQUIRE(notes.Add(4, Act::Smoker));

    for (const Viewing& viewing : {Viewing {false, 4}, Viewing {true, std::nullopt}, Viewing {true, 13}}) {
        CAPTURE(viewing.alive);
        CHECK(fr::tells::Earn(notes, viewing, SetOf({Act::Hungry})) == ActSet {});
    }

    // Knocked out or not, what was earned before stays.
    CHECK(notes.Of(4) == SetOf({Act::Smoker}));
}

TEST_CASE("a check follows its act as rows are revealed and move") {
    const ActSet seen = SetOf({Act::Hungry, Act::Business});
    CHECK(ChecksFor(RowsOf(-1, -1, -1), seen) == std::array {false, false, false});
    CHECK(ChecksFor(RowsOf(-1, 6, -1), seen) == std::array {false, true, false});
    CHECK(ChecksFor(RowsOf(-1, 0, 6), seen) == std::array {false, false, true});
    CHECK(ChecksFor(RowsOf(1, 0, 6), seen) == std::array {true, false, true});
}

TEST_CASE("an act the camera does not list checks no row") {
    CHECK(ChecksFor(RowsOf(0, 5, 6), SetOf({Act::Smoker, Act::Secret})) == std::array {false, false, false});
    CHECK(ChecksFor(RowsOf(3, 5, 6), SetOf({Act::Handover, Act::Business, Act::Secret})) ==
          std::array {false, false, false});
}

TEST_CASE("two suspects in plain view at one meeting both earn it, and its check is drawn") {
    Notes notes;
    const std::vector<Person> meeting {{kInView, 3, SetOf({Act::Handover})}, {kInView, 7, SetOf({Act::Handover})}};
    EarnAll(notes, meeting);
    CHECK(notes.Of(3) == SetOf({Act::Handover}));
    CHECK(notes.Of(7) == SetOf({Act::Handover}));
    CHECK(Shown(notes, meeting) == std::array {true, false, false});

    // Our own pick singles no one out.
    CHECK(PickAmong(meeting).pick == Pick::TwoOrMore);
    CHECK_FALSE(PickAmong(meeting).index);
}

TEST_CASE("of two suspects at a meeting, one not in confirmed plain view earns nothing; the other does") {
    for (const SuspectInView& other : {kComingIntoView, kNotRayedYet, kTooFar, kBehindWall, kOutsideCircle}) {
        CAPTURE(other.inCircle);
        CAPTURE(static_cast<int>(other.sight));
        CAPTURE(other.clearNow);
        Notes notes;
        EarnAll(notes, {{other, 3, SetOf({Act::Handover})}, {kInView, 7, SetOf({Act::Handover})}});
        CHECK(notes.Of(3) == ActSet {});
        CHECK(notes.Of(7) == SetOf({Act::Handover}));
    }
}

TEST_CASE("of two suspects in plain view, one knocked out or without a number earns nothing; the other does") {
    Notes notes;
    EarnAll(notes, {{kInView, 3, SetOf({Act::Hungry}), false},
                    {kInView, std::nullopt, SetOf({Act::Hungry})},
                    {kInView, 7, SetOf({Act::Hungry})}});

    for (int target = 1; target <= fr::tells::kTargetCount; ++target) {
        CAPTURE(target);
        CHECK(notes.Of(target) == (target == 7 ? SetOf({Act::Hungry}) : ActSet {}));
    }
}

TEST_CASE("with two or more suspects, a check only some of them earned is not drawn") {
    Notes notes;
    REQUIRE(notes.Add(3, Act::Thirsty));
    REQUIRE(notes.Add(3, Act::Hungry));
    REQUIRE(notes.Add(7, Act::Hungry));
    REQUIRE(notes.Add(7, Act::Handover));
    CHECK(Shown(notes, {{kInView, 3, {}}, {kInView, 7, {}}}) == std::array {false, false, true});

    // A third who earned none of them, or has no number.
    CHECK(Shown(notes, {{kInView, 3, {}}, {kInView, 7, {}}, {kInView, 9, {}}}) == std::array {false, false, false});
    CHECK(Shown(notes, {{kInView, 3, {}}, {kInView, std::nullopt, {}}}) == std::array {false, false, false});
}

TEST_CASE("a suspect who may be seen holds back checks it has not earned; one hidden or outside does not") {
    Notes notes;
    REQUIRE(notes.Add(3, Act::Hungry));

    for (const SuspectInView& other : {kComingIntoView, kNotRayedYet, kTooFar}) {
        CAPTURE(static_cast<int>(other.sight));
        CHECK(Shown(notes, {{kInView, 3, {}}, {other, 7, {}}}) == std::array {false, false, false});
    }

    for (const SuspectInView& other : {kBehindWall, kOutsideCircle}) {
        CAPTURE(other.inCircle);
        CHECK(Shown(notes, {{kInView, 3, {}}, {other, 7, {}}}) == std::array {false, false, true});
    }

    // Once it has earned the check too, the check is drawn while it is still coming into view.
    REQUIRE(notes.Add(7, Act::Hungry));
    CHECK(Shown(notes, {{kInView, 3, {}}, {kComingIntoView, 7, {}}}) == std::array {false, false, true});
}

TEST_CASE("one suspect alone earns and shows its own checks only once in plain view") {
    Notes notes;
    EarnAll(notes, {{kComingIntoView, 3, SetOf({Act::Hungry})}});
    CHECK(notes.Of(3) == ActSet {});

    const std::vector<Person> alone {{kInView, 3, SetOf({Act::Hungry})}};
    EarnAll(notes, alone);
    CHECK(PickAmong(alone).pick == Pick::Sole);
    CHECK(Shown(notes, alone) == std::array {false, false, true});

    // Its check waits while it is not seen for sure, or is not in the circle.
    CHECK(Shown(notes, {{kComingIntoView, 3, {}}}) == std::array {false, false, false});
    CHECK(Shown(notes, {{kOutsideCircle, 3, {}}}) == std::array {false, false, false});
    CHECK(Shown(notes, {}) == std::array {false, false, false});

    // Looks not read: not picked, so nothing earned or drawn.
    SuspectInView unread = kInView;
    unread.hasMarks = false;
    EarnAll(notes, {{unread, 5, SetOf({Act::Hungry})}});
    CHECK(notes.Of(5) == ActSet {});
    CHECK(Shown(notes, {{unread, 3, {}}}) == std::array {false, false, false});
}
