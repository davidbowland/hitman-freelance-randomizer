#include "doctest.h"

#include "SuspectLooks.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

using fr::looks::Look;
using fr::looks::LookSet;

namespace {

LookSet SetOf(std::initializer_list<Look> p_Looks) {
    LookSet s_Set;

    for (const Look s_Look : p_Looks)
        s_Set.Add(s_Look);

    return s_Set;
}

// A rectangle on a screenshot, its edges in pixels.
struct Box {
    float left;
    float top;
    float right;
    float bottom;
};

// The camera's HUD as measured on one screenshot, in pixels: its icons and the four corner brackets around the reticle.
struct Hud {
    float width;
    float height;
    std::array<Box, 3> tellIcons;
    std::array<Box, 4> lookIcons;
    std::array<Box, 4> brackets;
};

constexpr std::array<Hud, 3> kHuds {{
    {1920.0f,
     1080.0f,
     {{{541, 430, 606, 493}, {541, 530, 606, 592}, {541, 629, 606, 692}}},
     {{{1313, 357, 1378, 420}, {1313, 456, 1378, 519}, {1313, 556, 1378, 619}, {1313, 653, 1378, 716}}},
     {{{654, 327, 702, 374}, {1219, 327, 1266, 374}, {654, 705, 702, 752}, {1219, 705, 1266, 752}}}},
    {1280.0f, // the Steam Deck
     800.0f,
     {{{361, 327, 404, 369}, {361, 393, 404, 435}, {361, 459, 404, 502}}},
     {{{876, 278, 919, 320}, {876, 344, 919, 386}, {876, 410, 919, 453}, {876, 475, 919, 518}}},
     {{{437, 259, 468, 289}, {813, 259, 843, 289}, {437, 511, 468, 541}, {813, 511, 843, 541}}}},
    {1264.0f,
     774.0f,
     {{{356, 314, 399, 356}, {356, 380, 399, 422}, {356, 445, 399, 488}}},
     {{{865, 266, 908, 308}, {865, 331, 908, 373}, {865, 397, 908, 439}, {865, 461, 908, 503}}},
     {{{431, 247, 462, 278}, {802, 247, 833, 278}, {431, 496, 462, 527}, {802, 496, 833, 527}}}},
}};

// Whether a mark, its outline included, touches a rectangle.
bool Touches(const fr::looks::ScreenPoint& p_Center, float p_Diameter, float p_ViewHeight, const Box& p_Box) {
    const fr::looks::MarkShape shape = fr::looks::ShapeOfMark(true, p_Center, p_Diameter, p_ViewHeight);
    const float dx = p_Center.x - std::clamp(p_Center.x, p_Box.left, p_Box.right);
    const float dy = p_Center.y - std::clamp(p_Center.y, p_Box.top, p_Box.bottom);
    return std::hypot(dx, dy) <= shape.radius + shape.outline / 2;
}

// Each mark level with its row's icon, and clear of every icon and bracket.
void CheckBesideIcons(const Hud& p_Hud, const fr::looks::MarkRows& p_Rows, std::span<const Box> p_Icons) {
    REQUIRE(p_Rows.place == fr::looks::MarkPlace::Rows);
    REQUIRE(p_Rows.centers.size() == p_Icons.size());
    REQUIRE(p_Rows.diameter > 0.0f);

    for (size_t i = 0; i < p_Icons.size(); ++i) {
        CAPTURE(i);
        const fr::looks::ScreenPoint& center = p_Rows.centers[i];
        CHECK(std::abs(center.y - (p_Icons[i].top + p_Icons[i].bottom) / 2) <= 4.0f);

        for (const std::span<const Box> boxes :
             {std::span<const Box>(p_Hud.tellIcons), std::span<const Box>(p_Hud.lookIcons),
              std::span<const Box>(p_Hud.brackets)}) {
            for (const Box& box : boxes) {
                CAPTURE(box.left);
                CAPTURE(box.top);
                CHECK_FALSE(Touches(center, p_Rows.diameter, p_Hud.height, box));
            }
        }
    }
}

} // namespace

TEST_CASE("looks are read from identity keywords in any case") {
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_GLASSES") == Look::Glasses);
    CHECK(fr::looks::ParseLook("evergreen_suspect_identity_earrings") == Look::Earrings);
    CHECK(fr::looks::ParseLook("Evergreen_Suspect_Identity_Necklace") == Look::Necklace);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_WATCH") == Look::Watch);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_HAT") == Look::Hat);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_TATTOO") == Look::Tattoo);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_HAIR_BLACK") == Look::BlackHair);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_HAIR_BROWN") == Look::BrownHair);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_HAIR_BLONDE") == Look::BlondeHair);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_HAIR_GREY") == Look::GrayHair);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_HAIR_GRAY") == Look::GrayHair);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_HAIR_RED") == Look::RedHair);
    CHECK(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_HAIR_BALD") == Look::Bald);
}

TEST_CASE("other keywords name no look") {
    CHECK_FALSE(fr::looks::ParseLook("EVERGREEN_SUSPECT_TARGET"));
    CHECK_FALSE(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_"));
    CHECK_FALSE(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_BALD"));
    CHECK_FALSE(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_HAIR"));
    CHECK_FALSE(fr::looks::ParseLook("EVERGREEN_SUSPECT_IDENTITY_GLASSES_01"));
    CHECK_FALSE(fr::looks::ParseLook("SUSPECT_IDENTITY_GLASSES"));
    CHECK_FALSE(fr::looks::ParseLook("GLASSES"));
    CHECK_FALSE(fr::looks::ParseLook(""));
}

TEST_CASE("the target keyword is told apart in any case") {
    CHECK(fr::looks::IsTargetKeyword("EVERGREEN_SUSPECT_TARGET"));
    CHECK(fr::looks::IsTargetKeyword("evergreen_suspect_target"));
    CHECK_FALSE(fr::looks::IsTargetKeyword("EVERGREEN_SUSPECT_TARGET_2"));
    CHECK_FALSE(fr::looks::IsTargetKeyword("EVERGREEN_SUSPECT_IDENTITY_HAT"));
}

TEST_CASE("an outfit one digit off a suspect's, or no outfit, is not a suspect's") {
    CHECK_FALSE(fr::looks::IsSuspectOutfit(*fr::ParseGuid("f7b58eca-996c-426f-81a2-1a16310b5195")));
    CHECK_FALSE(fr::looks::IsSuspectOutfit(fr::Guid {}));
}

TEST_CASE("the leader holds the target keyword and is a contract target") {
    using F = fr::looks::SuspectFlags;
    const std::array<F, 4> one {{{true, false}, {false, true}, {true, true}, {false, false}}};
    const fr::looks::LeaderPick pick = fr::looks::LeaderOf(one);
    CHECK(pick.index == 2u);

    const std::array<F, 3> none {{{true, false}, {false, true}, {false, false}}};
    const fr::looks::LeaderPick nobody = fr::looks::LeaderOf(none);
    CHECK_FALSE(nobody.index);
    CHECK(nobody.why.find("no suspect") != std::string_view::npos);

    const std::array<F, 3> two {{{true, true}, {false, false}, {true, true}}};
    const fr::looks::LeaderPick several = fr::looks::LeaderOf(two);
    CHECK_FALSE(several.index);
    CHECK(several.why.find("more than one") != std::string_view::npos);

    CHECK_FALSE(fr::looks::LeaderOf({}).index);
}

TEST_CASE("the clue list leaves out the watch and puts hair last") {
    const LookSet leader = SetOf({Look::BrownHair, Look::Watch, Look::Tattoo, Look::Glasses, Look::Hat});
    const fr::looks::CluePick pick = fr::looks::ClueList(leader);
    CHECK(pick.clues == std::vector<Look> {Look::Glasses, Look::Hat, Look::Tattoo, Look::BrownHair});

    const fr::looks::CluePick bald =
        fr::looks::ClueList(SetOf({Look::Bald, Look::Earrings, Look::Necklace, Look::Watch, Look::Tattoo}));
    CHECK(bald.clues == std::vector<Look> {Look::Earrings, Look::Necklace, Look::Tattoo, Look::Bald});
}

TEST_CASE("the watch is never a clue") {
    for (const Look hair :
         {Look::BlackHair, Look::BrownHair, Look::BlondeHair, Look::GrayHair, Look::RedHair, Look::Bald}) {
        const fr::looks::CluePick pick =
            fr::looks::ClueList(SetOf({Look::Watch, Look::Glasses, Look::Necklace, Look::Hat, hair}));
        REQUIRE(pick.clues.size() == 4);
        CHECK(pick.clues.back() == hair);

        for (const Look clue : pick.clues)
            CHECK(clue != Look::Watch);
    }
}

TEST_CASE("a clue list of other than 4 looks gives none, with the reason") {
    const fr::looks::CluePick five = fr::looks::ClueList(
        SetOf({Look::Glasses, Look::Earrings, Look::Necklace, Look::Hat, Look::RedHair, Look::Watch}));
    CHECK(five.clues.empty());
    CHECK(five.why.find("more than 4") != std::string_view::npos);

    // The watch does not count toward the 4.
    const fr::looks::CluePick three = fr::looks::ClueList(SetOf({Look::Glasses, Look::Hat, Look::Watch, Look::Bald}));
    CHECK(three.clues.empty());
    CHECK(three.why.find("fewer than 4") != std::string_view::npos);

    CHECK(fr::looks::ClueList(LookSet {}).clues.empty());
}

TEST_CASE("marks say per clue whether the suspect has the look") {
    const std::array<Look, 4> clues {Look::Glasses, Look::Earrings, Look::Hat, Look::BlondeHair};
    const std::vector<fr::looks::Mark> marks =
        fr::looks::Marks(clues, SetOf({Look::Hat, Look::Earrings, Look::BrownHair, Look::Watch}));
    REQUIRE(marks.size() == 4);
    CHECK(marks[0].clue == Look::Glasses);
    CHECK_FALSE(marks[0].has);
    CHECK(marks[1].clue == Look::Earrings);
    CHECK(marks[1].has);
    CHECK(marks[2].clue == Look::Hat);
    CHECK(marks[2].has);
    CHECK(marks[3].clue == Look::BlondeHair);
    CHECK_FALSE(marks[3].has);
}

TEST_CASE("no marks when either side is unknown or empty") {
    const std::array<Look, 4> clues {Look::Glasses, Look::Earrings, Look::Hat, Look::BlondeHair};
    CHECK(fr::looks::Marks(clues, std::nullopt).empty());
    CHECK(fr::looks::Marks(clues, LookSet {}).empty());
    CHECK(fr::looks::Marks({}, SetOf({Look::Glasses, Look::RedHair})).empty());
}

TEST_CASE("a looks read counts only with exactly one hair look") {
    for (const Look hair :
         {Look::BlackHair, Look::BrownHair, Look::BlondeHair, Look::GrayHair, Look::RedHair, Look::Bald}) {
        CAPTURE(static_cast<int>(hair));
        CHECK(fr::looks::CountsAsRead(SetOf({hair})));
        CHECK(fr::looks::CountsAsRead(SetOf({Look::Glasses, Look::Watch, hair})));
    }

    CHECK_FALSE(fr::looks::CountsAsRead(LookSet {}));
    CHECK_FALSE(fr::looks::CountsAsRead(SetOf({Look::Glasses, Look::Hat, Look::Tattoo})));
    CHECK_FALSE(fr::looks::CountsAsRead(SetOf({Look::Glasses, Look::RedHair, Look::Bald})));
    CHECK_FALSE(fr::looks::CountsAsRead(SetOf({Look::BlackHair, Look::BrownHair})));
}

TEST_CASE("looks are kept only once two reads in a row count and agree") {
    fr::looks::LooksAgreement reads;
    const LookSet early = SetOf({Look::Glasses, Look::BrownHair});
    const LookSet full = SetOf({Look::Glasses, Look::Hat, Look::BrownHair});

    // One read alone is never kept, even when it counts.
    CHECK_FALSE(reads.Offer(early));
    // A differing read (a look added since) replaces it.
    CHECK_FALSE(reads.Offer(full));
    // The same read again is kept.
    const std::optional<LookSet> kept = reads.Offer(full);
    REQUIRE(kept);
    CHECK(*kept == full);
}

TEST_CASE("a read that does not count breaks the run of agreeing reads") {
    fr::looks::LooksAgreement reads;
    const LookSet looks = SetOf({Look::Tattoo, Look::Bald});

    CHECK_FALSE(reads.Offer(looks));
    CHECK_FALSE(reads.Offer(SetOf({Look::Tattoo}))); // no hair look: does not count
    CHECK_FALSE(reads.Offer(looks));                 // the run starts over
    CHECK(reads.Offer(looks) == looks);

    // Two agreeing reads that do not count are never kept.
    fr::looks::LooksAgreement partial;
    CHECK_FALSE(partial.Offer(SetOf({Look::Hat})));
    CHECK_FALSE(partial.Offer(SetOf({Look::Hat})));
}

TEST_CASE("a partial looks read gives no marks rather than wrong Xs") {
    const std::array<Look, 4> clues {Look::Glasses, Look::Earrings, Look::Hat, Look::BlondeHair};

    // The hair keyword not read yet: every clue would show an X it may not deserve.
    CHECK(fr::looks::Marks(clues, SetOf({Look::Glasses, Look::Hat})).empty());
    // Two hair looks: a mixed-up read.
    CHECK(fr::looks::Marks(clues, SetOf({Look::Glasses, Look::BlondeHair, Look::GrayHair})).empty());
    CHECK(fr::looks::Marks(clues, SetOf({Look::Glasses, Look::BlondeHair})).size() == 4);
}

TEST_CASE("every look has its own uppercase name for the fallback list") {
    std::set<std::string_view> seen;

    for (size_t i = 0; i < fr::looks::kLookCount; ++i) {
        const std::string_view name = fr::looks::LookName(static_cast<Look>(i));
        CAPTURE(i);
        CHECK_FALSE(name.empty());
        CHECK(std::none_of(name.begin(), name.end(), [](char c) { return c >= 'a' && c <= 'z'; }));
        CHECK(std::any_of(name.begin(), name.end(), [](char c) { return c >= 'A' && c <= 'Z'; }));
        CHECK(seen.insert(name).second);
    }
}

TEST_CASE("look marks sit beside their icons, toward the reticle, touching no icon or bracket") {
    for (const Hud& hud : kHuds) {
        CAPTURE(hud.width);
        const fr::looks::MarkRows rows = fr::looks::MarkLayout(hud.width, hud.height, 4);
        CheckBesideIcons(hud, rows, hud.lookIcons);

        // Between the reticle and the icon, and closer to the icon than one mark's width.
        for (size_t i = 0; i < rows.centers.size(); ++i) {
            CHECK(rows.centers[i].x > hud.width / 2);
            CHECK(hud.lookIcons[i].left - rows.centers[i].x > 0.0f);
            CHECK(hud.lookIcons[i].left - rows.centers[i].x < rows.diameter);
        }
    }
}

TEST_CASE("mark rows run top to bottom, evenly spaced and the same size across") {
    const fr::looks::MarkRows rows = fr::looks::MarkLayout(2560.0f, 1440.0f, 4);
    REQUIRE(rows.place == fr::looks::MarkPlace::Rows);
    REQUIRE(rows.centers.size() == 4);

    for (size_t i = 1; i < 4; ++i) {
        CHECK(rows.centers[i].y > rows.centers[i - 1].y);
        CHECK(rows.centers[i].y - rows.centers[i - 1].y == doctest::Approx(rows.centers[1].y - rows.centers[0].y));
        CHECK(rows.centers[i].x == doctest::Approx(rows.centers[0].x));
    }

    // Far enough apart that neighboring marks never touch.
    CHECK(rows.centers[1].y - rows.centers[0].y > rows.diameter);
}

TEST_CASE("screen shapes outside the measured range get the fallback") {
    using fr::looks::MarkPlace;
    const auto place = [](float w, float h) { return fr::looks::MarkLayout(w, h, 4).place; };
    CHECK(place(1024.0f, 768.0f) == MarkPlace::Fallback);  // 4:3
    CHECK(place(2560.0f, 1080.0f) == MarkPlace::Fallback); // 21:9
    CHECK(place(1500.0f, 1000.0f) == MarkPlace::Fallback); // 1.5
    CHECK(place(1800.0f, 1000.0f) == MarkPlace::Fallback); // 1.8
    CHECK(place(2560.0f, 1600.0f) == MarkPlace::Rows);     // 1.60
    CHECK(place(1780.0f, 1000.0f) == MarkPlace::Rows);     // 1.78
    CHECK(fr::looks::MarkLayout(1024.0f, 768.0f, 4).centers.empty());
}

TEST_CASE("an unusable viewport gives nothing to draw, not the fallback") {
    using fr::looks::MarkPlace;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const std::array<std::pair<float, float>, 8> bad {{
        {0.0f, 0.0f},
        {1920.0f, 0.0f},
        {0.0f, 1080.0f},
        {-1920.0f, -1080.0f},
        {1920.0f, -1080.0f},
        {nan, 1080.0f},
        {1920.0f, nan},
        {inf, inf},
    }};

    for (const auto& [w, h] : bad) {
        CAPTURE(w);
        CAPTURE(h);
        const fr::looks::MarkRows rows = fr::looks::MarkLayout(w, h, 4);
        CHECK(rows.place == MarkPlace::Nothing);
        CHECK(rows.centers.empty());
        CHECK_FALSE(fr::looks::FallbackLayout(w, h, 4));
    }

    // No rows: nothing to mark either.
    CHECK(fr::looks::MarkLayout(1920.0f, 1080.0f, 0).place == MarkPlace::Nothing);
}

TEST_CASE("tell checks sit beside their icons, toward the reticle, touching no icon or bracket") {
    for (const Hud& hud : kHuds) {
        CAPTURE(hud.width);
        const fr::looks::MarkRows rows = fr::looks::TellLayout(hud.width, hud.height);
        CheckBesideIcons(hud, rows, hud.tellIcons);

        for (size_t i = 0; i < rows.centers.size(); ++i) {
            CHECK(rows.centers[i].x < hud.width / 2);
            CHECK(rows.centers[i].x - hud.tellIcons[i].right > 0.0f);
            CHECK(rows.centers[i].x - hud.tellIcons[i].right < rows.diameter);
        }
    }
}

TEST_CASE("tell checks are the size of the look marks") {
    for (const auto& [w, h] : std::array<std::pair<float, float>, 2> {{{1920.0f, 1080.0f}, {1280.0f, 800.0f}}})
        CHECK(fr::looks::TellLayout(w, h).diameter == doctest::Approx(fr::looks::MarkLayout(w, h, 4).diameter));
}

TEST_CASE("tell checks have no fallback: nothing on a screen shape the rows were not measured on") {
    using fr::looks::MarkPlace;
    const float nan = std::numeric_limits<float>::quiet_NaN();

    for (const auto& [w, h] : std::array<std::pair<float, float>, 7> {{{1024.0f, 768.0f},
                                                                       {2560.0f, 1080.0f},
                                                                       {1500.0f, 1000.0f},
                                                                       {1800.0f, 1000.0f},
                                                                       {0.0f, 0.0f},
                                                                       {-1920.0f, -1080.0f},
                                                                       {nan, 1080.0f}}}) {
        CAPTURE(w);
        CAPTURE(h);
        const fr::looks::MarkRows rows = fr::looks::TellLayout(w, h);
        CHECK(rows.place == MarkPlace::Nothing);
        CHECK(rows.centers.empty());
    }

    CHECK(fr::looks::TellLayout(2560.0f, 1600.0f).place == MarkPlace::Rows); // 1.60
    CHECK(fr::looks::TellLayout(1780.0f, 1000.0f).place == MarkPlace::Rows); // 1.78
}

TEST_CASE("the fallback row sits under STATUS, centered, clear of subtitles") {
    for (const std::pair<float, float>& size : std::array<std::pair<float, float>, 4> {
             {{1024.0f, 768.0f}, {2560.0f, 1080.0f}, {5760.0f, 1080.0f}, {800.0f, 1280.0f}}}) {
        const float w = size.first;
        const float h = size.second;
        CAPTURE(w);
        CAPTURE(h);
        const std::optional<fr::looks::FallbackRow> found = fr::looks::FallbackLayout(w, h, 4);
        REQUIRE(found);
        const fr::looks::FallbackRow& row = *found;
        REQUIRE(row.slotCenters.size() == 4);
        CHECK(row.top == doctest::Approx(0.805f * h));
        CHECK(row.bottom <= 0.88f * h + 0.01f);
        CHECK(row.top + row.markDiameter <= row.bottom + 0.01f);
        CHECK((row.slotCenters[0] + row.slotCenters[3]) / 2.0f == doctest::Approx(w / 2.0f));
        CHECK(row.slotCenters[0] - row.slotWidth / 2.0f >= 0.0f);
        CHECK(row.slotCenters[3] + row.slotWidth / 2.0f <= w);

        for (size_t i = 1; i < 4; ++i)
            CHECK(row.slotCenters[i] - row.slotCenters[i - 1] == doctest::Approx(row.slotWidth));
    }

    const std::optional<fr::looks::FallbackRow> none = fr::looks::FallbackLayout(1024.0f, 768.0f, 0);
    REQUIRE(none);
    CHECK(none->slotCenters.empty());
}

TEST_CASE("a check is one path of two strokes, an X two crossing lines, all inside the circle") {
    const fr::looks::ScreenPoint center {1643.0f, 388.0f};
    const fr::looks::MarkShape check = fr::looks::ShapeOfMark(true, center, 40.0f, 1080.0f);
    const fr::looks::MarkShape cross = fr::looks::ShapeOfMark(false, center, 40.0f, 1080.0f);

    REQUIRE(check.strokes.size() == 1);
    CHECK(check.strokes[0].size() == 3);
    REQUIRE(cross.strokes.size() == 2);
    CHECK(cross.strokes[0].size() == 2);
    CHECK(cross.strokes[1].size() == 2);

    // The check's low point is below both ends (screen y grows down); its right arm ends above its left.
    CHECK(check.strokes[0][1].y > check.strokes[0][0].y);
    CHECK(check.strokes[0][1].y > check.strokes[0][2].y);
    CHECK(check.strokes[0][2].y < check.strokes[0][0].y);

    // The X's lines cross at the center.
    const auto& a = cross.strokes[0];
    const auto& b = cross.strokes[1];
    CHECK((a[0].x + a[1].x) / 2.0f == doctest::Approx(center.x));
    CHECK((a[0].y + a[1].y) / 2.0f == doctest::Approx(center.y));
    CHECK((b[0].x + b[1].x) / 2.0f == doctest::Approx(center.x));
    CHECK((b[0].y + b[1].y) / 2.0f == doctest::Approx(center.y));

    for (const fr::looks::MarkShape& shape : {check, cross}) {
        CHECK(shape.radius == doctest::Approx(20.0f));
        CHECK(shape.stroke > 0.0f);

        for (const auto& stroke : shape.strokes) {
            for (const fr::looks::ScreenPoint& p : stroke)
                CHECK(std::hypot(p.x - center.x, p.y - center.y) + shape.stroke / 2.0f < shape.radius);
        }
    }
}

TEST_CASE("marks' lines scale with the screen") {
    const fr::looks::MarkShape at1080 = fr::looks::ShapeOfMark(true, {0.0f, 0.0f}, 40.0f, 1080.0f);
    const fr::looks::MarkShape at2160 = fr::looks::ShapeOfMark(true, {0.0f, 0.0f}, 80.0f, 2160.0f);
    const fr::looks::MarkShape deck = fr::looks::ShapeOfMark(false, {0.0f, 0.0f}, 27.0f, 800.0f);
    CHECK(at1080.outline == doctest::Approx(1.5f));
    CHECK(at2160.outline == doctest::Approx(2.0f * at1080.outline));
    CHECK(at2160.stroke == doctest::Approx(2.0f * at1080.stroke));
    CHECK(deck.stroke < at1080.stroke);
}

TEST_CASE("the mark outline is never thinner than 1.5 px") {
    for (const float h : {800.0f, 720.0f, 480.0f, 0.0f, -10.0f, std::numeric_limits<float>::quiet_NaN()}) {
        CAPTURE(h);
        CHECK(fr::looks::ShapeOfMark(true, {0.0f, 0.0f}, 20.0f, h).outline == doctest::Approx(1.5f));
    }
}

TEST_CASE("a fixed list keeps items in order and drops what does not fit") {
    fr::looks::FixedList<int, 2> list;
    CHECK(list.empty());
    CHECK(list.push_back(5));
    CHECK(list.push_back(7));
    CHECK_FALSE(list.push_back(9));
    REQUIRE(list.size() == 2);
    CHECK(list[0] == 5);
    CHECK(list[1] == 7);
    CHECK(std::vector<int>(list.begin(), list.end()) == std::vector<int> {5, 7});
}

TEST_CASE("StillListed marks the cached entries the live list still has") {
    const std::array<int, 3> cached {4, 8, 15};
    const std::array<int, 4> live {15, 16, 23, 4};
    CHECK(fr::looks::StillListed<int>(cached, live) == std::vector<bool> {true, false, true});
    CHECK(fr::looks::StillListed<int>(cached, {}) == std::vector<bool> {false, false, false});
    CHECK(fr::looks::StillListed<int>({}, live).empty());
}

TEST_CASE("PollTimer is due once per period, and once after a long frame") {
    fr::looks::PollTimer timer(0.25);
    CHECK(timer.Due(0.0));
    CHECK_FALSE(timer.Due(0.1));
    CHECK(timer.Due(0.25));
    CHECK(timer.Due(5.0));
    CHECK_FALSE(timer.Due(5.1));
    CHECK(timer.Due(5.25));
}

TEST_CASE("marks lines are written on change, at most once a second") {
    using Write = fr::looks::MarksLog::Write;
    fr::looks::MarksLog log;
    CHECK(log.Offer(0.0, "none: the camera is down") == Write::Line);
    CHECK(log.Offer(0.25, "none: the camera is down") == Write::Nothing);
    CHECK(log.Offer(2.0, "none: the camera is down") == Write::Nothing);

    // A change within the second waits; one that reverts in time is never written.
    CHECK(log.Offer(2.25, "shown for suspect 1 of 6: 2 checks, 2 X") == Write::Line);
    CHECK(log.Offer(2.5, "shown for suspect 2 of 6: 1 checks, 3 X") == Write::Nothing);
    CHECK(log.Offer(2.75, "shown for suspect 1 of 6: 2 checks, 2 X") == Write::Nothing);
    CHECK(log.Offer(3.0, "shown for suspect 1 of 6: 2 checks, 2 X") == Write::Nothing);

    // One that lasts is written once the second is up.
    CHECK(log.Offer(3.1, "none: no suspect in the box") == Write::Nothing);
    CHECK(log.Offer(3.25, "none: no suspect in the box") == Write::Line);
}

TEST_CASE("marks lines stop at the cap for a scene, with one note") {
    using Write = fr::looks::MarksLog::Write;
    fr::looks::MarksLog log;
    double now = 0.0;

    for (size_t i = 0; i < fr::looks::MarksLog::kMaxLines; ++i, now += 1.0)
        REQUIRE(log.Offer(now, i % 2 ? "none: a" : "none: b") == Write::Line);

    CHECK(log.Offer(now, "none: c") == Write::CapNote);
    CHECK(log.Offer(now + 1.0, "none: d") == Write::Nothing);
    CHECK(log.Offer(now + 2.0, "none: e") == Write::Nothing);

    // A new scene's log starts over.
    CHECK(fr::looks::MarksLog {}.Offer(now, "none: c") == Write::Line);
}

TEST_CASE("suspects are scanned for again at once when one leaves, and every few seconds while the set is incomplete") {
    using S = fr::looks::SuspectSetState;
    const S complete {false, false, false, true};
    const S gone {true, false, false, true};
    const S empty {false, true, false, false};
    const S unread {false, false, true, true};
    const S noLeader {false, false, false, false};

    CHECK(fr::looks::ScanDue(10.0, 9.9, gone));
    CHECK_FALSE(fr::looks::ScanDue(100.0, 10.0, complete));

    CHECK_FALSE(fr::looks::ScanDue(10.5, 10.0, empty));
    CHECK(fr::looks::ScanDue(11.0, 10.0, empty));

    for (const S& incomplete : {unread, noLeader}) {
        CHECK_FALSE(fr::looks::ScanDue(11.0, 10.0, incomplete));
        CHECK_FALSE(fr::looks::ScanDue(12.9, 10.0, incomplete));
        CHECK(fr::looks::ScanDue(13.0, 10.0, incomplete));
    }

    // A clock that went back (a new session) scans.
    CHECK(fr::looks::ScanDue(1.0, 10.0, noLeader));
}

TEST_CASE("the holders read retries every poll at first, then every 3 s while a suspect keeps reading empty") {
    using Outcome = fr::looks::HolderRetry::Outcome;
    fr::looks::HolderRetry retry;
    double now = 0.0;

    for (size_t i = 1; i < fr::looks::HolderRetry::kQuickMisses; ++i) {
        REQUIRE(retry.Due(now));
        CHECK_FALSE(retry.Record(now, Outcome::Missing));
        now += 0.25;
    }

    REQUIRE(retry.Due(now));
    CHECK(retry.Record(now, Outcome::Missing)); // slows down now
    CHECK_FALSE(retry.Due(now + 0.25));
    CHECK_FALSE(retry.Due(now + 2.9));
    CHECK(retry.Due(now + 3.0));

    // Still missing: stays slow without saying so again.
    CHECK_FALSE(retry.Record(now + 3.0, Outcome::Missing));
    CHECK_FALSE(retry.Due(now + 4.0));

    // A complete read puts it back to every poll.
    CHECK_FALSE(retry.Record(now + 6.0, Outcome::Complete));
    CHECK(retry.Due(now + 6.25));
    CHECK(retry.Due(now + 6.5));
}

TEST_CASE("a holders read cut short by the cap slows the retries at once") {
    using Outcome = fr::looks::HolderRetry::Outcome;
    fr::looks::HolderRetry retry;
    CHECK(retry.Due(0.0));
    CHECK(retry.Record(0.0, Outcome::CutShort));
    CHECK_FALSE(retry.Due(0.25));
    CHECK(retry.Due(3.0));
}
