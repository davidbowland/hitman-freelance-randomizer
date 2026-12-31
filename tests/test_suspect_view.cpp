#include "doctest.h"

#include "SuspectTells.h"
#include "SuspectView.h"

#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using fr::tells::Act;
using fr::tells::ActSet;
using fr::tells::Notes;
using fr::view::Actor;
using fr::view::Helper;
using fr::view::SteadyBox;

namespace {

// Stand-ins for the suspects' actors: only their addresses count.
constexpr std::array<char, 4> kActors {};
const Actor kAnn = &kActors[0];
const Actor kBob = &kActors[1];
const Actor kCat = &kActors[2];
const Actor kStranger = &kActors[3]; // an actor who is not on our list
const std::array<Actor, 3> kList {kAnn, kBob, kCat};

ActSet SetOf(std::initializer_list<Act> p_Acts) {
    ActSet s_Set;

    for (const Act s_Act : p_Acts)
        s_Set.Add(s_Act);

    return s_Set;
}

// The game's helpers in an order of their own, unlike our list's (Ann, Bob, Cat), with those of p_Looking looking.
std::vector<Helper> LookingAt(std::initializer_list<Actor> p_Looking) {
    std::vector<Helper> s_Helpers {{kCat, false}, {nullptr, false}, {kAnn, false}, {kBob, false}, {kStranger, false}};

    for (const Actor s_Actor : p_Looking) {
        for (Helper& s_Helper : s_Helpers)
            s_Helper.looking = s_Helper.looking || s_Helper.actor == s_Actor;
    }

    return s_Helpers;
}

// Ann, Bob and Cat (targets 1, 2 and 3), all in one meeting, at one poll: what each has earned after it.
std::array<ActSet, 3> EarnedBy(std::span<const Helper> p_Helpers, bool p_Alive = true) {
    Notes notes;

    for (size_t i = 0; i < kList.size(); ++i) {
        if (fr::view::InView(kList[i], p_Helpers))
            fr::tells::Earn(notes, {p_Alive, static_cast<int>(i) + 1}, SetOf({Act::Handover}));
    }

    return {notes.Of(1), notes.Of(2), notes.Of(3)};
}

// Whose marks are drawn, by place in the list, once the same readings have come in for a second.
std::optional<size_t> DrawnFor(std::span<const Helper> p_Helpers, Actor p_Camera) {
    SteadyBox box;

    for (int i = 0; i <= 10; ++i)
        box.Update(0.1 * i, fr::view::BoxSuspect(p_Helpers, p_Camera));

    return fr::view::IndexOf(kList, box.Shown());
}

// Feeds one reading every 0.1 s and gives what is shown after each: a letter a suspect, '-' for nobody.
std::string ShownOver(SteadyBox& p_Box, std::string_view p_Readings, double p_From = 0.0) {
    std::string s_Shown;

    for (size_t i = 0; i < p_Readings.size(); ++i) {
        const Actor read = p_Readings[i] == 'A' ? kAnn : p_Readings[i] == 'B' ? kBob : nullptr;
        const Actor shown = p_Box.Update(p_From + 0.1 * static_cast<double>(i), read);
        s_Shown += shown == kAnn ? 'A' : shown == kBob ? 'B' : '-';
    }

    return s_Shown;
}

} // namespace

TEST_CASE("every suspect in view earns, but only the one the box is about is drawn") {
    const std::vector<Helper> helpers = LookingAt({kAnn, kBob});
    const std::array<ActSet, 3> earned = EarnedBy(helpers);
    CHECK(earned[0] == SetOf({Act::Handover}));
    CHECK(earned[1] == SetOf({Act::Handover}));
    CHECK(earned[2] == ActSet {}); // not in view
    CHECK(DrawnFor(helpers, kBob) == size_t {1});
}

TEST_CASE("with nobody in view, or no helpers read, nobody earns and nothing is drawn") {
    for (const std::vector<Helper>& helpers : {LookingAt({}), std::vector<Helper> {}}) {
        CAPTURE(helpers.size());

        for (const ActSet& earned : EarnedBy(helpers))
            CHECK(earned == ActSet {});

        CHECK_FALSE(DrawnFor(helpers, kAnn)); // though the camera was last handed Ann
    }
}

TEST_CASE("several in view with no known camera actor: they earn, and nothing is drawn") {
    const std::vector<Helper> helpers = LookingAt({kAnn, kBob});
    CHECK(EarnedBy(helpers)[0] == SetOf({Act::Handover}));
    CHECK_FALSE(DrawnFor(helpers, nullptr));
}

TEST_CASE("a suspect in the game's view earns nothing when knocked out or dead") {
    CHECK(EarnedBy(LookingAt({kAnn}), false)[0] == ActSet {});
}

TEST_CASE("a helper with no actor puts no suspect in view") {
    const std::array<Helper, 1> helpers {{{nullptr, true}}};
    CHECK_FALSE(fr::view::InView(kAnn, helpers));
    CHECK_FALSE(fr::view::InView(nullptr, helpers));
}

TEST_CASE("the box is about the one suspect looked at, whoever the camera was last handed") {
    for (const Actor camera : {kAnn, kBob, Actor {nullptr}})
        CHECK(fr::view::BoxSuspect(LookingAt({kAnn}), camera) == kAnn);
}

TEST_CASE("with several looked at, the box is about the one the camera was handed, if it is among them") {
    CHECK(fr::view::BoxSuspect(LookingAt({kAnn, kBob}), kAnn) == kAnn);
    CHECK(fr::view::BoxSuspect(LookingAt({kAnn, kBob}), kBob) == kBob);
    CHECK(fr::view::BoxSuspect(LookingAt({kAnn, kBob}), kCat) == nullptr);
    CHECK(fr::view::BoxSuspect(LookingAt({kAnn, kBob}), nullptr) == nullptr);

    // One of them unknown: it may be the one the camera has, but no one can tell.
    const std::array<Helper, 2> unknown {{{nullptr, true}, {kBob, true}}};
    CHECK(fr::view::BoxSuspect(unknown, nullptr) == nullptr);
    CHECK(fr::view::BoxSuspect(unknown, kBob) == kBob);
}

TEST_CASE("the box is about nobody when nobody is looked at") {
    CHECK(fr::view::BoxSuspect(LookingAt({}), kAnn) == nullptr);
    CHECK(fr::view::BoxSuspect({}, kAnn) == nullptr);
}

TEST_CASE("a gap or another suspect of up to two readings does not change who is shown") {
    SteadyBox box;
    CHECK(ShownOver(box, "AAA") == "--A");
    CHECK(ShownOver(box, "-AABAA--ABBA-BA", 0.3) == "AAAAAAAAAAAAAAA");
}

TEST_CASE("a suspect read once while nobody is shown does not show") {
    SteadyBox box;
    CHECK(ShownOver(box, "--A---B--AB-") == "------------");
}

TEST_CASE("a new suspect, or nobody, shows at its third reading in a row, 0.2 s after the first") {
    SteadyBox box;
    CHECK(ShownOver(box, "AAABBBB---") == "--AAABBBB-");
}

TEST_CASE("a gap on the way to another suspect does not delay it or show nobody in between") {
    SteadyBox box;
    CHECK(ShownOver(box, "AAA-BBB") == "--AAAAB");
}

TEST_CASE("a suspect not read for 0.3 s is not shown, though nothing else has settled") {
    SteadyBox box;
    CHECK(ShownOver(box, "AAA-B-B-B-") == "--AAAA----");

    // Read again, it has to settle again.
    CHECK(ShownOver(box, "AAA", 1.0) == "--A");
}

TEST_CASE("the box's suspect is found on our list by actor; one not listed, or nobody, is not") {
    CHECK(fr::view::IndexOf(kList, kAnn) == size_t {0});
    CHECK(fr::view::IndexOf(kList, kCat) == size_t {2});
    CHECK_FALSE(fr::view::IndexOf(kList, kStranger));
    CHECK_FALSE(fr::view::IndexOf(std::array<Actor, 2> {nullptr, kBob}, nullptr));
}
