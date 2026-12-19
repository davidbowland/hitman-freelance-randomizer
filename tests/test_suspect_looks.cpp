#include "doctest.h"

#include "SuspectLooks.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <set>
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

// Within 1% of a value measured on a screenshot.
void CheckNear(const fr::looks::Vec3& p_Got, const fr::looks::Vec3& p_Want) {
    CHECK(p_Got.x == doctest::Approx(p_Want.x).epsilon(0.001));
    CHECK(p_Got.y == doctest::Approx(p_Want.y).epsilon(0.001));
    CHECK(p_Got.z == doctest::Approx(p_Want.z).epsilon(0.001));
}

void CheckRows(float p_Width, float p_Height, const std::array<float, 4>& p_Measured) {
    const fr::looks::MarkRows rows = fr::looks::MarkLayout(p_Width, p_Height, 4);
    REQUIRE(rows.place == fr::looks::MarkPlace::Rows);
    REQUIRE(rows.centers.size() == 4);

    for (size_t i = 0; i < 4; ++i) {
        CAPTURE(i);
        CHECK(std::abs(rows.centers[i].y - p_Measured[i]) <= 0.01f * p_Measured[i]);
        CHECK(rows.centers[i].x > 0.841f * p_Width); // past the bars' end
        CHECK(rows.centers[i].x + rows.diameter / 2 < p_Width);
    }
}

// A camera at p_At looking along world +X in Glacier's Z-up world, screen-up along +Z.
fr::looks::CameraMatrix LookingAlongX(fr::looks::Vec3 p_At) {
    // Local -Z is forward, so local Z is world -X; local Y (up) is world +Z; local X (right) = Y x Z = world -Y.
    return {{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {-1.0f, 0.0f, 0.0f}, p_At};
}

// A suspect standing or sitting at p_Origin, seen in plain view through p_Camera on a 1920 x 1080 screen, its head and
// body span from p_Frame (default: the fixed guess, as with no bounds read).
fr::looks::ScreenSuspect SeenThrough(const fr::looks::CameraMatrix& p_Camera, float p_FovYDeg, size_t p_Index,
                                     const fr::looks::Vec3& p_Origin, bool p_Pickable = true,
                                     const fr::looks::BodyFrame& p_Frame = {}) {
    const auto s_Head =
        fr::looks::ProjectHead(p_Camera, p_FovYDeg, 1920.0f, 1080.0f, fr::looks::HeadOf(p_Origin, p_Frame));
    REQUIRE(s_Head);
    return {p_Index,
            s_Head->point.x,
            s_Head->point.y,
            true,
            s_Head->reach,
            true,
            fr::looks::BodyInReticle(p_Camera, p_FovYDeg, 1920.0f, 1080.0f, p_Origin, p_Frame),
            p_Pickable};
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

TEST_CASE("suspects are told by their outfit") {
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

TEST_CASE("marks line up with the rows measured on the three screenshots") {
    SUBCASE("1920 x 1080") {
        CheckRows(1920.0f, 1080.0f, {388.0f, 487.0f, 587.0f, 684.0f});
    }
    SUBCASE("Steam Deck 1280 x 800") {
        CheckRows(1280.0f, 800.0f, {298.0f, 364.0f, 430.0f, 496.0f});
    }
    SUBCASE("1264 x 774") {
        CheckRows(1264.0f, 774.0f, {286.0f, 352.0f, 418.0f, 482.0f});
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

TEST_CASE("the projection check warns past 20 px") {
    const fr::looks::AxisCheck same = fr::looks::CompareProjections({960.0f, 540.0f}, {960.0f, 540.0f});
    CHECK(same.pixels == doctest::Approx(0.0f));
    CHECK_FALSE(same.warn);

    const fr::looks::AxisCheck near = fr::looks::CompareProjections({960.0f, 540.0f}, {972.0f, 556.0f}); // 20 px
    CHECK(near.pixels == doctest::Approx(20.0f));
    CHECK_FALSE(near.warn);

    // A forward axis read backwards mirrors the point through the center.
    const fr::looks::AxisCheck mirrored = fr::looks::CompareProjections({1100.0f, 500.0f}, {820.0f, 580.0f});
    CHECK(mirrored.warn);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(fr::looks::CompareProjections({nan, 0.0f}, {0.0f, 0.0f}).warn);
}

TEST_CASE("a projection sample agrees within 20 px and disagrees past it") {
    using fr::looks::AxisSample;
    // 0.15 h is 162 px at 1080 lines.
    CHECK(fr::looks::JudgeProjection({1160.0f, 540.0f}, fr::looks::ScreenPoint {1170.0f, 545.0f}, 1920.0f, 1080.0f) ==
          AxisSample::Agree);
    CHECK(fr::looks::JudgeProjection({1100.0f, 500.0f}, fr::looks::ScreenPoint {820.0f, 580.0f}, 1920.0f, 1080.0f) ==
          AxisSample::Disagree);
}

TEST_CASE("an agreeing sample near the center or off screen proves nothing; a disagreeing one still counts") {
    using fr::looks::AxisSample;
    CHECK(fr::looks::JudgeProjection({960.0f, 540.0f}, fr::looks::ScreenPoint {970.0f, 545.0f}, 1920.0f, 1080.0f) ==
          AxisSample::Inconclusive);
    CHECK(fr::looks::JudgeProjection({1100.0f, 540.0f}, fr::looks::ScreenPoint {1105.0f, 540.0f}, 1920.0f, 1080.0f) ==
          AxisSample::Inconclusive); // 140 px out
    CHECK(fr::looks::JudgeProjection({1990.0f, 540.0f}, fr::looks::ScreenPoint {1995.0f, 540.0f}, 1920.0f, 1080.0f) ==
          AxisSample::Inconclusive); // past the right edge
    CHECK(fr::looks::JudgeProjection({960.0f, 540.0f}, fr::looks::ScreenPoint {990.0f, 540.0f}, 1920.0f, 1080.0f) ==
          AxisSample::Disagree);
}

namespace {

// The projection check's verdict over heads at p_Heads (world points) for a camera whose field of view is p_TrueFov
// (what WorldToScreen uses) but was read as p_ReadFov (what Project is given).
fr::looks::AxisGate::Verdict CheckFov(float p_ReadFov, float p_TrueFov,
                                      std::initializer_list<fr::looks::Vec3> p_Heads) {
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    fr::looks::AxisGate gate;

    for (const fr::looks::Vec3& head : p_Heads) {
        const auto ours = fr::looks::Project(camera, p_ReadFov, 1920.0f, 1080.0f, head);
        const auto sdk = fr::looks::Project(camera, p_TrueFov, 1920.0f, 1080.0f, head);
        REQUIRE(ours);
        gate.Add(fr::looks::JudgeProjection(*ours, sdk, 1920.0f, 1080.0f));
    }

    return gate.Current();
}

} // namespace

TEST_CASE("a field of view read wrong never passes the projection check on heads near the center") {
    using Verdict = fr::looks::AxisGate::Verdict;
    // 10 m ahead, a little off center: with 60 degrees read for a true 40, each lands within 20 px of where it should.
    const std::initializer_list<fr::looks::Vec3> nearCenter {
        {10.0f, 0.0f, 0.1f}, {10.0f, -0.3f, 0.0f}, {10.0f, 0.2f, -0.15f}, {10.0f, -0.2f, 0.2f}};
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});

    for (const fr::looks::Vec3& head : nearCenter) {
        const auto ours = fr::looks::Project(camera, 60.0f, 1920.0f, 1080.0f, head);
        const auto sdk = fr::looks::Project(camera, 40.0f, 1920.0f, 1080.0f, head);
        REQUIRE(ours);
        REQUIRE(sdk);
        CHECK_FALSE(fr::looks::CompareProjections(*ours, *sdk).warn);
    }

    CHECK(CheckFov(60.0f, 40.0f, nearCenter) == Verdict::Undecided);
}

TEST_CASE("a field of view read wrong fails the projection check on heads off center") {
    using Verdict = fr::looks::AxisGate::Verdict;
    // About a quarter of the height above and to either side of the center at the true 40 degrees.
    const std::initializer_list<fr::looks::Vec3> offCenter {
        {10.0f, 0.0f, 1.8f}, {10.0f, -2.5f, 0.0f}, {10.0f, 2.5f, 0.0f}};
    CHECK(CheckFov(60.0f, 40.0f, offCenter) == Verdict::Failed);

    // Read right, the same heads pass.
    CHECK(CheckFov(40.0f, 40.0f, offCenter) == Verdict::Passed);
}

TEST_CASE("the projection check samples an on-screen head far enough off center when there is one") {
    // 0.15 h is 162 px at 1080 lines; the center is (960, 540).
    const std::array<fr::looks::ScreenPoint, 4> heads {{
        {965.0f, 540.0f},  // near the center
        {2500.0f, 540.0f}, // off screen
        {960.0f, 900.0f},  // 360 px out
        {960.0f, 740.0f},  // 200 px out
    }};
    CHECK(fr::looks::PickAxisSample(heads, 1920.0f, 1080.0f) == std::optional<size_t> {3});

    // None far enough: the farthest on screen.
    const std::array<fr::looks::ScreenPoint, 3> close {{{965.0f, 540.0f}, {1060.0f, 540.0f}, {-50.0f, 540.0f}}};
    CHECK(fr::looks::PickAxisSample(close, 1920.0f, 1080.0f) == std::optional<size_t> {1});

    const std::array<fr::looks::ScreenPoint, 1> gone {{{-50.0f, 540.0f}}};
    CHECK_FALSE(fr::looks::PickAxisSample(gone, 1920.0f, 1080.0f));
}

TEST_CASE("WorldToScreen refusing a head well on screen disagrees; one at the edge proves nothing") {
    using fr::looks::AxisSample;
    // A forward axis read backwards puts a head behind the camera on screen; WorldToScreen says no.
    CHECK(fr::looks::JudgeProjection({960.0f, 540.0f}, std::nullopt, 1920.0f, 1080.0f) == AxisSample::Disagree);
    CHECK(fr::looks::JudgeProjection({30.0f, 1050.0f}, std::nullopt, 1920.0f, 1080.0f) == AxisSample::Disagree);
    CHECK(fr::looks::JudgeProjection({5.0f, 540.0f}, std::nullopt, 1920.0f, 1080.0f) == AxisSample::Inconclusive);
    CHECK(fr::looks::JudgeProjection({960.0f, 1075.0f}, std::nullopt, 1920.0f, 1080.0f) == AxisSample::Inconclusive);
}

TEST_CASE("the projection check passes at the first agreement and fails after three disagreements") {
    using fr::looks::AxisSample;
    using Verdict = fr::looks::AxisGate::Verdict;

    fr::looks::AxisGate good;
    CHECK(good.Add(AxisSample::Inconclusive) == Verdict::Undecided);
    CHECK(good.Add(AxisSample::Agree) == Verdict::Passed);
    CHECK(good.Add(AxisSample::Disagree) == Verdict::Passed);
    CHECK(good.Add(AxisSample::Disagree) == Verdict::Passed);

    fr::looks::AxisGate bad;
    CHECK(bad.Add(AxisSample::Disagree) == Verdict::Undecided);
    CHECK(bad.Add(AxisSample::Inconclusive) == Verdict::Undecided);
    CHECK(bad.Add(AxisSample::Disagree) == Verdict::Undecided);
    CHECK(bad.Add(AxisSample::Disagree) == Verdict::Failed);
    CHECK(bad.Add(AxisSample::Agree) == Verdict::Failed);
    CHECK(bad.Current() == Verdict::Failed);

    // Two disagreements (a camera moving between the poll and the frame) followed by an agreement pass.
    fr::looks::AxisGate moved;
    CHECK(moved.Add(AxisSample::Disagree) == Verdict::Undecided);
    CHECK(moved.Add(AxisSample::Disagree) == Verdict::Undecided);
    CHECK(moved.Add(AxisSample::Agree) == Verdict::Passed);
}

TEST_CASE("a point straight ahead projects to the screen center") {
    const fr::looks::CameraMatrix camera = LookingAlongX({10.0f, 20.0f, 1.5f});
    const std::optional<fr::looks::ScreenPoint> p =
        fr::looks::Project(camera, 40.0f, 1920.0f, 1080.0f, {40.0f, 20.0f, 1.5f});
    REQUIRE(p);
    CHECK(p->x == doctest::Approx(960.0f));
    CHECK(p->y == doctest::Approx(540.0f));
}

TEST_CASE("projection puts up at the top and right at the right, scaled by the field of view") {
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    const float half = std::tan(30.0f * 3.14159265f / 180.0f); // half of a 60 degree view

    // On the top edge: up by forward x tan(half the view).
    const auto top = fr::looks::Project(camera, 60.0f, 1600.0f, 900.0f, {10.0f, 0.0f, 10.0f * half});
    REQUIRE(top);
    CHECK(top->x == doctest::Approx(800.0f));
    CHECK(top->y == doctest::Approx(0.0f).epsilon(0.01));

    // On the right edge: world -Y is screen right for this camera, widened by the aspect.
    const auto right = fr::looks::Project(camera, 60.0f, 1600.0f, 900.0f, {10.0f, -10.0f * half * 16.0f / 9.0f, 0.0f});
    REQUIRE(right);
    CHECK(right->x == doctest::Approx(1600.0f));
    CHECK(right->y == doctest::Approx(450.0f));

    // Narrower view (zoomed in): the same point lands farther from the center.
    const auto wide = fr::looks::Project(camera, 60.0f, 1600.0f, 900.0f, {10.0f, -1.0f, 0.5f});
    const auto zoomed = fr::looks::Project(camera, 20.0f, 1600.0f, 900.0f, {10.0f, -1.0f, 0.5f});
    REQUIRE(wide);
    REQUIRE(zoomed);
    CHECK(zoomed->x > wide->x);
    CHECK(zoomed->y < wide->y);
}

TEST_CASE("a uniformly scaled camera matrix projects like an unscaled one") {
    fr::looks::CameraMatrix scaled = LookingAlongX({1.0f, 2.0f, 3.0f});
    scaled.xAxis = {0.0f, -2.0f, 0.0f};
    scaled.yAxis = {0.0f, 0.0f, 2.0f};
    scaled.zAxis = {-2.0f, 0.0f, 0.0f};
    const fr::looks::Vec3 point {12.0f, -1.0f, 4.0f};
    const auto a = fr::looks::Project(LookingAlongX({1.0f, 2.0f, 3.0f}), 50.0f, 1280.0f, 800.0f, point);
    const auto b = fr::looks::Project(scaled, 50.0f, 1280.0f, 800.0f, point);
    REQUIRE(a);
    REQUIRE(b);
    CHECK(a->x == doctest::Approx(b->x));
    CHECK(a->y == doctest::Approx(b->y));
}

TEST_CASE("points behind the camera, and bad inputs, project to none") {
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    CHECK_FALSE(fr::looks::Project(camera, 40.0f, 1920.0f, 1080.0f, {-5.0f, 0.0f, 0.0f}));
    CHECK_FALSE(fr::looks::Project(camera, 40.0f, 1920.0f, 1080.0f, {0.0f, 3.0f, 0.0f})); // beside, not ahead
    CHECK_FALSE(fr::looks::Project(camera, 0.0f, 1920.0f, 1080.0f, {5.0f, 0.0f, 0.0f}));
    CHECK_FALSE(fr::looks::Project(camera, 40.0f, 0.0f, 1080.0f, {5.0f, 0.0f, 0.0f}));

    fr::looks::CameraMatrix flat = camera;
    flat.zAxis = {0.0f, 0.0f, 0.0f};
    CHECK_FALSE(fr::looks::Project(flat, 40.0f, 1920.0f, 1080.0f, {5.0f, 0.0f, 0.0f}));
}

TEST_CASE("the reticle is 0.073 of the width around the center") {
    // A head with no reach: only its point counts.
    const auto point = [](float x, float y, float w, float h) {
        return fr::looks::HeadInReticle({{x, y}, 0.0f}, w, h);
    };
    CHECK(point(960.0f, 540.0f, 1920.0f, 1080.0f));
    CHECK(point(960.0f + 130.0f, 540.0f, 1920.0f, 1080.0f)); // 140 px is the edge
    CHECK_FALSE(point(960.0f + 150.0f, 540.0f, 1920.0f, 1080.0f));
    CHECK(point(640.0f, 400.0f - 90.0f, 1280.0f, 800.0f));               // 93 px is the edge
    CHECK_FALSE(point(640.0f + 70.0f, 400.0f + 70.0f, 1280.0f, 800.0f)); // 99 px away
}

TEST_CASE("zoomed in on a suspect's face, the head counts though its guessed point is outside the circle") {
    // The suspect stands at (10, 0, 0); the camera at chin height (1.5 m) looks straight at it, zoomed to 5 degrees.
    const fr::looks::Vec3 head = fr::looks::HeadOf({10.0f, 0.0f, 0.0f});
    const auto face = fr::looks::ProjectHead(LookingAlongX({0.0f, 0.0f, 1.5f}), 5.0f, 1920.0f, 1080.0f, head);
    REQUIRE(face);
    CHECK_FALSE(fr::looks::HeadInReticle({face->point, 0.0f}, 1920.0f, 1080.0f)); // the point alone: about 247 px up
    CHECK(fr::looks::HeadInReticle(*face, 1920.0f, 1080.0f));

    // Aimed at the stomach (1 m) at the same zoom, the head is well clear of the circle.
    const auto stomach = fr::looks::ProjectHead(LookingAlongX({0.0f, 0.0f, 1.0f}), 5.0f, 1920.0f, 1080.0f, head);
    REQUIRE(stomach);
    CHECK_FALSE(fr::looks::HeadInReticle(*stomach, 1920.0f, 1080.0f));
}

TEST_CASE("a head's reach grows as it nears or the view narrows, around Project's point") {
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    const fr::looks::Vec3 far {10.0f, -1.0f, 0.5f};
    const fr::looks::Vec3 near {5.0f, -0.5f, 0.25f}; // the same direction, half as far

    const auto farHead = fr::looks::ProjectHead(camera, 60.0f, 1600.0f, 900.0f, far);
    const auto farPoint = fr::looks::Project(camera, 60.0f, 1600.0f, 900.0f, far);
    REQUIRE(farHead);
    REQUIRE(farPoint);
    CHECK(farHead->point.x == doctest::Approx(farPoint->x));
    CHECK(farHead->point.y == doctest::Approx(farPoint->y));
    // 0.15 m at 10 m with a 60 degree view on 900 lines: 0.15 x 450 / (10 tan 30).
    CHECK(farHead->reach == doctest::Approx(11.69f).epsilon(0.01));

    const auto nearHead = fr::looks::ProjectHead(camera, 60.0f, 1600.0f, 900.0f, near);
    REQUIRE(nearHead);
    CHECK(nearHead->reach == doctest::Approx(2.0f * farHead->reach));

    const auto zoomedHead = fr::looks::ProjectHead(camera, 20.0f, 1600.0f, 900.0f, far);
    REQUIRE(zoomedHead);
    CHECK(zoomedHead->reach > 3.0f * farHead->reach);

    CHECK_FALSE(fr::looks::ProjectHead(camera, 60.0f, 1600.0f, 900.0f, {-5.0f, 0.0f, 0.0f}));
}

TEST_CASE("StillListed marks the cached entries the live list still has") {
    const std::array<int, 3> cached {4, 8, 15};
    const std::array<int, 4> live {15, 16, 23, 4};
    CHECK(fr::looks::StillListed<int>(cached, live) == std::vector<bool> {true, false, true});
    CHECK(fr::looks::StillListed<int>(cached, {}) == std::vector<bool> {false, false, false});
    CHECK(fr::looks::StillListed<int>({}, live).empty());
}

// On a 1920 x 1080 screen the reticle's circle reaches 140 px from (960, 540).
TEST_CASE("SoleInReticle picks the one visible suspect inside the reticle") {
    const std::array<fr::looks::ScreenSuspect, 2> insideAndOutside {{
        {4, 1300.0f, 540.0f, true, 0.0f}, // visible, but 340 px out
        {9, 1000.0f, 560.0f, true, 0.0f},
    }};
    CHECK(fr::looks::SoleInReticle(insideAndOutside, 1920.0f, 1080.0f) == 9u);

    const std::array<fr::looks::ScreenSuspect, 2> oneHidden {{
        {2, 960.0f, 540.0f, false, 0.0f}, // dead center, but not in plain view
        {5, 1050.0f, 540.0f, true, 0.0f},
    }};
    CHECK(fr::looks::SoleInReticle(oneHidden, 1920.0f, 1080.0f) == 5u);
}

TEST_CASE("SoleInReticle picks no one when two visible suspects are inside the reticle") {
    const std::array<fr::looks::ScreenSuspect, 2> both {{
        {1, 965.0f, 540.0f, true, 0.0f}, // all but on the center
        {6, 1050.0f, 600.0f, true, 0.0f},
    }};
    CHECK_FALSE(fr::looks::SoleInReticle(both, 1920.0f, 1080.0f));
}

TEST_CASE("SoleInReticle picks no one while another suspect in the reticle may be coming into view") {
    // B just panned to: its ray is clear, its gate not settled, so A's marks must not stay.
    const std::array<fr::looks::ScreenSuspect, 2> panned {{
        {1, 1050.0f, 540.0f, true, 0.0f, false},
        {6, 965.0f, 540.0f, false, 0.0f, true},
    }};
    CHECK_FALSE(fr::looks::SoleInReticle(panned, 1920.0f, 1080.0f));

    // B's ray is blocked and its gate hidden: A is the one in view.
    const std::array<fr::looks::ScreenSuspect, 2> blocked {{
        {1, 1050.0f, 540.0f, true, 0.0f, false},
        {6, 965.0f, 540.0f, false, 0.0f, false},
    }};
    CHECK(fr::looks::SoleInReticle(blocked, 1920.0f, 1080.0f) == 1u);

    // B clear but outside the circle: A is the one in view.
    const std::array<fr::looks::ScreenSuspect, 2> outside {{
        {1, 1050.0f, 540.0f, true, 0.0f, false},
        {6, 1400.0f, 540.0f, false, 0.0f, true},
    }};
    CHECK(fr::looks::SoleInReticle(outside, 1920.0f, 1080.0f) == 1u);

    // Only an unsettled suspect in the circle: not seen for sure yet, so no one.
    const std::array<fr::looks::ScreenSuspect, 1> alone {{{6, 965.0f, 540.0f, false, 0.0f, true}}};
    CHECK_FALSE(fr::looks::SoleInReticle(alone, 1920.0f, 1080.0f));
}

TEST_CASE("SoleInReticle picks no one when no visible suspect is inside the reticle") {
    const std::array<fr::looks::ScreenSuspect, 2> hidden {{
        {0, 960.0f, 540.0f, false, 0.0f},
        {1, 970.0f, 540.0f, false, 0.0f},
    }};
    CHECK_FALSE(fr::looks::SoleInReticle(hidden, 1920.0f, 1080.0f));
    CHECK_FALSE(fr::looks::SoleInReticle({}, 1920.0f, 1080.0f));

    const std::array<fr::looks::ScreenSuspect, 1> outside {{{3, 1200.0f, 540.0f, true, 0.0f}}};
    CHECK_FALSE(fr::looks::SoleInReticle(outside, 1920.0f, 1080.0f));
}

TEST_CASE("SoleInReticle counts a head whose reach touches the reticle") {
    // 200 px out: outside the 140 px circle as a point, touching it with 80 px of reach.
    const std::array<fr::looks::ScreenSuspect, 1> reaching {{{3, 1160.0f, 540.0f, true, 80.0f}}};
    CHECK(fr::looks::SoleInReticle(reaching, 1920.0f, 1080.0f) == 3u);

    const std::array<fr::looks::ScreenSuspect, 1> tooShort {{{3, 1160.0f, 540.0f, true, 40.0f}}};
    CHECK_FALSE(fr::looks::SoleInReticle(tooShort, 1920.0f, 1080.0f));

    // A centered suspect and a reaching one: two heads in the circle, so no one.
    const std::array<fr::looks::ScreenSuspect, 2> two {{
        {1, 960.0f, 540.0f, true, 10.0f},
        {3, 1160.0f, 540.0f, true, 80.0f},
    }};
    CHECK_FALSE(fr::looks::SoleInReticle(two, 1920.0f, 1080.0f));
}

TEST_CASE("a seated suspect in the reticle blocks the pick of a standing one at its edge") {
    // Zoomed to 10 degrees from 1.2 m up, aimed at the seated suspect's head (about 1.2 m) 14 m away, with no bounds
    // read. Its fallback head (1.7 m) is over 200 px up, its ball clear of the circle; the standing suspect 30 m off,
    // half a meter to the right, has its head's ball touching the circle's edge.
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 1.2f});
    const fr::looks::ScreenSuspect seated = SeenThrough(camera, 10.0f, 1, {14.0f, 0.0f, 0.0f});
    const fr::looks::ScreenSuspect standing = SeenThrough(camera, 10.0f, 2, {30.0f, -0.5f, 0.0f});
    REQUIRE_FALSE(fr::looks::HeadInReticle({{seated.x, seated.y}, seated.reach}, 1920.0f, 1080.0f));
    CHECK(seated.bodyInReticle);

    const std::array<fr::looks::ScreenSuspect, 2> both {seated, standing};
    CHECK_FALSE(fr::looks::SoleInReticle(both, 1920.0f, 1080.0f));

    // The seated one alone is never picked: only its head point's ball makes a pick.
    const std::array<fr::looks::ScreenSuspect, 1> seatedAlone {seated};
    CHECK_FALSE(fr::looks::SoleInReticle(seatedAlone, 1920.0f, 1080.0f));

    // Seated 3 m to the side, entirely outside the circle: the standing one is picked.
    const fr::looks::ScreenSuspect aside = SeenThrough(camera, 10.0f, 1, {14.0f, 3.0f, 0.0f});
    CHECK_FALSE(aside.bodyInReticle);
    const std::array<fr::looks::ScreenSuspect, 2> asideAndStanding {aside, standing};
    CHECK(fr::looks::SoleInReticle(asideAndStanding, 1920.0f, 1080.0f) == 2u);
}

TEST_CASE("the body span reaches from knee to above head height, and nothing behind the camera touches") {
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    // 20 m ahead at 10 degrees: about 308 px a meter, so the circle (140 px plus 46 px of reach) spans 0.6 m up.
    CHECK(fr::looks::BodyInReticle(camera, 10.0f, 1920.0f, 1080.0f, {20.0f, 0.0f, -1.0f}));  // the span's low end
    CHECK(fr::looks::BodyInReticle(camera, 10.0f, 1920.0f, 1080.0f, {20.0f, 0.0f, -2.2f}));  // its high end
    CHECK_FALSE(fr::looks::BodyInReticle(camera, 10.0f, 1920.0f, 1080.0f, {20.0f, 0.0f, 0.2f}));  // all above
    CHECK_FALSE(fr::looks::BodyInReticle(camera, 10.0f, 1920.0f, 1080.0f, {20.0f, 0.0f, -3.0f})); // all below
    CHECK_FALSE(fr::looks::BodyInReticle(camera, 10.0f, 1920.0f, 1080.0f, {-20.0f, 0.0f, -1.4f}));
}

TEST_CASE("an upright box puts the head below its top, over the origin, and spans the body from near its bottom") {
    // Standing at (5, 2, 0), the box a little off-center (an arm out) and 1.9 m tall.
    const fr::looks::Vec3 origin {5.0f, 2.0f, 0.0f};
    const fr::looks::Box box {{4.7f, 1.8f, 0.0f}, {5.4f, 2.3f, 1.9f}};
    const fr::looks::BodyFrame frame = fr::looks::FrameOf(origin, box);

    CHECK(frame.posture == fr::looks::Posture::Upright);
    CheckNear(fr::looks::HeadOf(origin, frame), {5.0f, 2.0f, 1.78f});

    const auto points = fr::looks::BodyPointsOf(origin, frame);
    CheckNear(points.front(), {5.0f, 2.0f, 0.3f});
    CheckNear(points.back(), {5.0f, 2.0f, 1.9f});

    // Between polls the frame moves with the origin: the same head offset from a new spot.
    CheckNear(fr::looks::HeadOf({6.0f, 2.5f, 0.5f}, frame), {6.0f, 2.5f, 2.28f});
}

TEST_CASE("a seated suspect's head comes from its shorter box, so aiming at it picks the suspect") {
    // Seated at (14, 0, 0): a box 1.3 m tall puts the head at 1.18 m, where the fixed guess said 1.7 m.
    const fr::looks::Vec3 origin {14.0f, 0.0f, 0.0f};
    const fr::looks::BodyFrame frame = fr::looks::FrameOf(origin, fr::looks::Box {{13.6f, -0.3f, 0.0f},
                                                                                  {14.4f, 0.3f, 1.3f}});
    CHECK(frame.posture == fr::looks::Posture::Upright);
    CheckNear(fr::looks::HeadOf(origin, frame), {14.0f, 0.0f, 1.18f});

    // Zoomed to 10 degrees and aimed at that head: picked with the box's frame, not with the guess.
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 1.18f});
    const std::array<fr::looks::ScreenSuspect, 1> fromBox {SeenThrough(camera, 10.0f, 4, origin, true, frame)};
    CHECK(fr::looks::SoleInReticle(fromBox, 1920.0f, 1080.0f) == 4u);

    const std::array<fr::looks::ScreenSuspect, 1> guessed {SeenThrough(camera, 10.0f, 4, origin)};
    CHECK_FALSE(fr::looks::SoleInReticle(guessed, 1920.0f, 1080.0f));
}

TEST_CASE("a low, long box is a body lying down: the head is its center, the span runs along it") {
    // Knocked out at (10, 0, 0), lying along X.
    const fr::looks::Vec3 origin {10.0f, 0.0f, 0.0f};
    const fr::looks::BodyFrame alongX = fr::looks::FrameOf(origin, fr::looks::Box {{9.2f, -0.3f, 0.0f},
                                                                                   {11.0f, 0.3f, 0.35f}});
    CHECK(alongX.posture == fr::looks::Posture::Low);
    CheckNear(fr::looks::HeadOf(origin, alongX), {10.1f, 0.0f, 0.23f});
    const auto xPoints = fr::looks::BodyPointsOf(origin, alongX);
    CheckNear(xPoints.front(), {9.2f, 0.0f, 0.23f});
    CheckNear(xPoints.back(), {11.0f, 0.0f, 0.23f});

    // Lying along Y: the span turns with it.
    const fr::looks::BodyFrame alongY = fr::looks::FrameOf(origin, fr::looks::Box {{9.7f, -1.0f, 0.0f},
                                                                                   {10.3f, 0.8f, 0.4f}});
    CHECK(alongY.posture == fr::looks::Posture::Low);
    const auto yPoints = fr::looks::BodyPointsOf(origin, alongY);
    CheckNear(yPoints.front(), {10.0f, -1.0f, 0.28f});
    CheckNear(yPoints.back(), {10.0f, 0.8f, 0.28f});

    // Aimed at the middle of the body, zoomed in: the lying suspect is picked.
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.23f});
    const std::array<fr::looks::ScreenSuspect, 1> lying {SeenThrough(camera, 10.0f, 2, origin, true, alongX)};
    CHECK(fr::looks::SoleInReticle(lying, 1920.0f, 1080.0f) == 2u);
}

TEST_CASE("bounds that cannot be a body fall back to the fixed guess") {
    const fr::looks::Vec3 origin {1.0f, 1.0f, 0.0f};
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const fr::looks::Box tooTall {{0.7f, 0.7f, 0.0f}, {1.3f, 1.3f, 3.0f}};
    const fr::looks::Box tooFlat {{0.7f, 0.7f, 0.0f}, {1.3f, 1.3f, 0.1f}};
    const fr::looks::Box tooWide {{-1.5f, 0.7f, 0.0f}, {2.0f, 1.3f, 1.8f}};
    const fr::looks::Box elsewhere {{20.0f, 20.0f, 0.0f}, {20.5f, 20.5f, 1.8f}};
    const fr::looks::Box inverted {{1.3f, 1.3f, 1.8f}, {0.7f, 0.7f, 0.0f}};
    const fr::looks::Box notANumber {{0.7f, 0.7f, 0.0f}, {1.3f, nan, 1.8f}};

    for (const fr::looks::Box& box : {tooTall, tooFlat, tooWide, elsewhere, inverted, notANumber}) {
        const fr::looks::BodyFrame frame = fr::looks::FrameOf(origin, box);
        CHECK(frame.posture == fr::looks::Posture::Guessed);
        CheckNear(fr::looks::HeadOf(origin, frame), {1.0f, 1.0f, 1.7f});
        const auto points = fr::looks::BodyPointsOf(origin, frame);
        CheckNear(points.front(), {1.0f, 1.0f, 0.9f});
        CheckNear(points.back(), {1.0f, 1.0f, 1.9f});
    }

    CHECK(fr::looks::FrameOf(origin, std::nullopt).posture == fr::looks::Posture::Guessed);

    // Just off the origin (within half a meter) still counts: an origin at the box's edge.
    const fr::looks::BodyFrame near = fr::looks::FrameOf(origin, fr::looks::Box {{1.3f, 0.7f, 0.0f},
                                                                                {1.8f, 1.3f, 1.8f}});
    CHECK(near.posture == fr::looks::Posture::Upright);
    CheckNear(fr::looks::HeadOf(origin, near), {1.0f, 1.0f, 1.68f});
}

TEST_CASE("a suspect that is not pickable is never picked but still blocks") {
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 1.7f});
    const fr::looks::ScreenSuspect unknown = SeenThrough(camera, 20.0f, 1, {15.0f, 0.0f, 0.0f}, false);
    const fr::looks::ScreenSuspect known = SeenThrough(camera, 20.0f, 2, {15.0f, -0.3f, 0.0f});

    const std::array<fr::looks::ScreenSuspect, 1> unknownAlone {unknown};
    CHECK_FALSE(fr::looks::SoleInReticle(unknownAlone, 1920.0f, 1080.0f));

    const std::array<fr::looks::ScreenSuspect, 1> knownAlone {known};
    REQUIRE(fr::looks::SoleInReticle(knownAlone, 1920.0f, 1080.0f) == 2u);

    const std::array<fr::looks::ScreenSuspect, 2> both {unknown, known};
    CHECK_FALSE(fr::looks::SoleInReticle(both, 1920.0f, 1080.0f));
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

TEST_CASE("a dead suspect, or one a Kill event named, gets no marks; a knocked-out one does") {
    const fr::Guid a = *fr::ParseGuid("11111111-2222-3333-4444-555555555555");
    const fr::Guid b = *fr::ParseGuid("66666666-7777-8888-9999-aaaaaaaaaaaa");

    // The events as OnEventSent takes them in: a Pacify of a, then a Kill of b.
    std::set<fr::Guid> killed;
    for (const auto& [kind, victim] : {std::pair {fr::DownKind::Pacified, a}, std::pair {fr::DownKind::Dead, b}}) {
        if (const std::optional<fr::Guid> id = fr::looks::KilledBy(kind, victim))
            killed.insert(*id);
    }

    CHECK(fr::looks::NotKilled(true, a, killed));        // knocked out: alive, still marked
    CHECK_FALSE(fr::looks::NotKilled(true, b, killed));  // killed: the event beats a lagging alive bit
    CHECK_FALSE(fr::looks::NotKilled(false, a, killed)); // dead by its alive bit alone
    CHECK_FALSE(fr::looks::NotKilled(false, std::nullopt, {}));
    CHECK_FALSE(fr::looks::KilledBy(fr::DownKind::Dead, std::nullopt));

    // An unread repository id cannot be matched to an event, so it counts (a rival) whoever is killed.
    CHECK(fr::looks::NotKilled(true, std::nullopt, killed));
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
    CHECK(log.Offer(3.1, "none: no suspect in the reticle in plain view") == Write::Nothing);
    CHECK(log.Offer(3.25, "none: no suspect in the reticle in plain view") == Write::Line);
}

TEST_CASE("marks lines stop at 40 a scene, with one note") {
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
    CHECK(retry.Record(0.0, Outcome::Capped));
    CHECK_FALSE(retry.Due(0.25));
    CHECK(retry.Due(3.0));
}

TEST_CASE("SightGate shows after half a second of clear rays and hides after half a second of blocked ones") {
    fr::looks::SightGate gate;
    CHECK_FALSE(gate.Update(0.0, true, 20.0f));
    CHECK_FALSE(gate.Update(0.25, true, 20.0f));
    CHECK(gate.Update(0.5, true, 20.0f));

    CHECK(gate.Update(0.75, false, 20.0f));
    CHECK(gate.Update(1.0, false, 20.0f));
    CHECK_FALSE(gate.Update(1.25, false, 20.0f));
    CHECK_FALSE(gate.Shown());
}

TEST_CASE("SightGate needs the readings in a row: one flicker starts the wait over") {
    fr::looks::SightGate gate;
    gate.Update(0.0, true, 20.0f);
    gate.Update(0.25, true, 20.0f);
    CHECK_FALSE(gate.Update(0.5, false, 20.0f)); // blocked: the clear run is broken
    CHECK_FALSE(gate.Update(0.75, true, 20.0f));
    CHECK_FALSE(gate.Update(1.0, true, 20.0f));
    CHECK(gate.Update(1.25, true, 20.0f));

    CHECK(gate.Update(1.5, false, 20.0f));
    CHECK(gate.Update(1.75, true, 20.0f)); // one clear reading cancels the hide
    CHECK(gate.Update(2.0, false, 20.0f));
    CHECK(gate.Update(2.25, false, 20.0f));
    CHECK_FALSE(gate.Update(2.5, false, 20.0f));
}

TEST_CASE("SightGate treats a suspect past 80 m as blocked") {
    fr::looks::SightGate gate;
    gate.Update(0.0, true, 80.0f);
    gate.Update(0.25, true, 80.0f);
    CHECK(gate.Update(0.5, true, 80.0f));

    gate.Update(0.75, true, 80.5f);
    gate.Update(1.0, true, 90.0f);
    CHECK_FALSE(gate.Update(1.25, true, 81.0f));

    fr::looks::SightGate far;
    for (double t = 0.0; t < 3.0; t += 0.25)
        CHECK_FALSE(far.Update(t, true, 120.0f));
}

TEST_CASE("SightGate starts over hidden after a gap in its readings") {
    fr::looks::SightGate gate;
    gate.Update(0.0, true, 10.0f);
    gate.Update(0.25, true, 10.0f);
    CHECK(gate.Update(0.5, true, 10.0f));

    // The camera was lowered for a while: a clear reading now must wait out its own half second.
    CHECK_FALSE(gate.Update(5.0, true, 10.0f));
    CHECK_FALSE(gate.Update(5.25, true, 10.0f));
    CHECK(gate.Update(5.5, true, 10.0f));

    gate.Reset();
    CHECK_FALSE(gate.Shown());
}
