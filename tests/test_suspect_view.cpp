#include "doctest.h"

#include "SuspectView.h"

#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using fr::looks::Pick;
using fr::looks::Sight;
using fr::looks::SuspectInView;
using fr::tells::Act;
using fr::tells::ActSet;
using fr::tells::Notes;
using fr::view::Actor;
using fr::view::Drawn;
using fr::view::Helper;
using fr::view::SteadyBox;

namespace {

// Stand-ins for the suspects' actors: only their addresses count.
constexpr std::array<char, 4> kActors {};
const Actor kAnn = &kActors[0];
const Actor kBob = &kActors[1];
const Actor kCat = &kActors[2];
const Actor kStranger = &kActors[3]; // an actor who is not on our list

constexpr SuspectInView kPlainView {true, Sight::Judged, true, true, true};
constexpr SuspectInView kBlocked {true, Sight::Judged, false, false, true}; // our rays do not reach it
constexpr SuspectInView kOutside {false, Sight::Unjudged, false, false, true};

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

// Ann, Bob and Cat (targets 1, 2 and 3), all doing the same, at one poll: what each has earned after it.
std::array<ActSet, 3> EarnedBy(const std::array<SuspectInView, 3>& p_Views, std::span<const Helper> p_Helpers,
                               bool p_Alive = true) {
    const std::array<Actor, 3> actors {kAnn, kBob, kCat};
    const fr::looks::PickResult pick = fr::looks::PickOf(p_Views);
    Notes notes;

    for (size_t i = 0; i < actors.size(); ++i) {
        if (fr::view::SeenByAny(actors[i], pick.confirmed[i], p_Helpers))
            fr::tells::Earn(notes, {p_Alive, static_cast<int>(i) + 1}, SetOf({Act::Handover}));
    }

    return {notes.Of(1), notes.Of(2), notes.Of(3)};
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

TEST_CASE("a suspect the game has in view earns though our own check does not reach it") {
    // The meeting of the 30 December run: both in the game's view, one hidden from our rays.
    const std::array<ActSet, 3> earned = EarnedBy({kBlocked, kPlainView, kOutside}, LookingAt({kAnn, kBob}));
    CHECK(earned[0] == SetOf({Act::Handover}));
    CHECK(earned[1] == SetOf({Act::Handover}));
    CHECK(earned[2] == ActSet {}); // in nobody's view
}

TEST_CASE("a suspect only our own check confirms earns, with the game looking at another, at nobody, or not read") {
    for (const std::vector<Helper>& helpers : {LookingAt({kStranger}), LookingAt({}), std::vector<Helper> {}}) {
        CAPTURE(helpers.size());
        const std::array<ActSet, 3> earned = EarnedBy({kOutside, kPlainView, kBlocked}, helpers);
        CHECK(earned[0] == ActSet {});
        CHECK(earned[1] == SetOf({Act::Handover}));
        CHECK(earned[2] == ActSet {});
    }
}

TEST_CASE("a suspect in the game's view earns nothing when knocked out or dead") {
    CHECK(EarnedBy({kBlocked, kOutside, kOutside}, LookingAt({kAnn}), false)[0] == ActSet {});
}

TEST_CASE("a helper with no actor puts no suspect in view") {
    const std::array<Helper, 1> helpers {{{nullptr, true}}};
    CHECK_FALSE(fr::view::SeenByAny(kAnn, false, helpers));
    CHECK_FALSE(fr::view::SeenByAny(nullptr, false, helpers));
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
    const std::array<Actor, 3> list {kAnn, kBob, kCat};
    CHECK(fr::view::IndexOf(list, kAnn) == size_t {0});
    CHECK(fr::view::IndexOf(list, kCat) == size_t {2});
    CHECK_FALSE(fr::view::IndexOf(list, kStranger));
    CHECK_FALSE(fr::view::IndexOf(std::array<Actor, 2> {nullptr, kBob}, nullptr));
}

TEST_CASE("the box's suspect is drawn, with its own checks, whoever our pick has") {
    const std::array<std::array<bool, 3>, 3> checks {{{true, false, false}, {false, true, false}, {true, true, true}}};

    for (const std::array<SuspectInView, 3>& views : {
             std::array {kPlainView, kPlainView, kOutside}, // two or more
             std::array {kPlainView, kBlocked, kOutside},   // our pick is another
             std::array {kOutside, kOutside, kOutside},     // our circle has nobody
         }) {
        const fr::looks::PickResult pick = fr::looks::PickOf(views);
        CAPTURE(static_cast<int>(pick.pick));
        const Drawn drawn = fr::view::WhatToDraw(pick, 1, checks);
        CHECK(drawn.suspect == size_t {1});
        CHECK(drawn.fromBox);
        CHECK(drawn.tellChecks == checks[1]);
    }
}

TEST_CASE("with nobody in the box, or a place past the list, our own pick is drawn, and shared checks with several") {
    const std::array<std::array<bool, 3>, 3> checks {{{true, false, true}, {false, true, true}, {true, true, true}}};

    for (const std::optional<size_t> box : {std::optional<size_t> {}, std::optional<size_t> {3}}) {
        CAPTURE(box.has_value());
        const Drawn sole =
            fr::view::WhatToDraw(fr::looks::PickOf(std::array {kBlocked, kPlainView, kOutside}), box, checks);
        CHECK(sole.suspect == size_t {1});
        CHECK_FALSE(sole.fromBox);
        CHECK(sole.tellChecks == checks[1]);

        // No look marks, and only the check both have.
        const Drawn several =
            fr::view::WhatToDraw(fr::looks::PickOf(std::array {kPlainView, kPlainView, kOutside}), box, checks);
        CHECK_FALSE(several.suspect);
        CHECK(several.tellChecks == std::array {false, false, true});

        const Drawn nobody =
            fr::view::WhatToDraw(fr::looks::PickOf(std::array {kOutside, kBlocked, kOutside}), box, checks);
        CHECK_FALSE(nobody.suspect);
        CHECK(nobody.tellChecks == std::array {false, false, false});

        // Picked, but with looks not read: no marks.
        SuspectInView unread = kPlainView;
        unread.hasMarks = false;
        CHECK_FALSE(
            fr::view::WhatToDraw(fr::looks::PickOf(std::array {unread, kOutside, kOutside}), box, checks).suspect);
    }
}
