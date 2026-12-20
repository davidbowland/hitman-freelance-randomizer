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

// A camera at p_Eye looking at p_Target (not straight up or down) in Glacier's Z-up world, screen-up toward +Z.
fr::looks::CameraMatrix LookingAt(fr::looks::Vec3 p_Eye, fr::looks::Vec3 p_Target) {
    const auto normal = [](fr::looks::Vec3 v) {
        const float n = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        return fr::looks::Vec3 {v.x / n, v.y / n, v.z / n};
    };
    const auto cross = [](fr::looks::Vec3 a, fr::looks::Vec3 b) {
        return fr::looks::Vec3 {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    };
    const fr::looks::Vec3 forward = normal({p_Target.x - p_Eye.x, p_Target.y - p_Eye.y, p_Target.z - p_Eye.z});
    const fr::looks::Vec3 right = normal(cross(forward, {0.0f, 0.0f, 1.0f}));
    const fr::looks::Vec3 up = cross(right, forward);
    return {right, up, {-forward.x, -forward.y, -forward.z}, p_Eye};
}

// A pinhole camera at eye looking at target (not straight up or down), Z up, fovYDeg the full vertical view, on a
// 1920 x 1080 screen: stands in for the SDK's WorldToScreen in the reticle tests.
struct Lens {
    fr::looks::Vec3 eye;
    fr::looks::Vec3 target;
    float fovYDeg;
};

std::optional<fr::looks::ScreenPoint> ScreenOf(const Lens& p_Lens, const fr::looks::Vec3& p_World) {
    const auto sub = [](fr::looks::Vec3 a, fr::looks::Vec3 b) { return fr::looks::Vec3 {a.x - b.x, a.y - b.y, a.z - b.z}; };
    const auto dot = [](fr::looks::Vec3 a, fr::looks::Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    const auto normal = [&](fr::looks::Vec3 v) {
        const float n = std::sqrt(dot(v, v));
        return fr::looks::Vec3 {v.x / n, v.y / n, v.z / n};
    };
    const auto cross = [](fr::looks::Vec3 a, fr::looks::Vec3 b) {
        return fr::looks::Vec3 {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    };
    const fr::looks::Vec3 forward = normal(sub(p_Lens.target, p_Lens.eye));
    const fr::looks::Vec3 right = normal(cross(forward, {0.0f, 0.0f, 1.0f}));
    const fr::looks::Vec3 up = cross(right, forward);
    const fr::looks::Vec3 d = sub(p_World, p_Lens.eye);
    const float depth = dot(d, forward);

    if (depth <= 0.01f)
        return std::nullopt;

    const float perMeter = 540.0f / (depth * std::tan(p_Lens.fovYDeg * 3.14159265f / 360.0f));
    return fr::looks::ScreenPoint {960.0f + dot(d, right) * perMeter, 540.0f - dot(d, up) * perMeter};
}

// Whether a suspect at p_Origin is in the reticle through p_Lens, as Draw tests it.
bool InCircle(const Lens& p_Lens, const fr::looks::Vec3& p_Origin) {
    std::array<std::optional<fr::looks::ScreenPoint>, fr::looks::kShapePointCount> screen;
    const auto points = fr::looks::ShapePoints(p_Origin);

    for (size_t i = 0; i < points.size(); ++i)
        screen[i] = ScreenOf(p_Lens, points[i]);

    return fr::looks::ShapeInReticle(screen, 1920.0f, 1080.0f);
}

// A suspect at p_Origin through p_Lens, judged in plain view, with marks.
fr::looks::SuspectInView SeenThrough(const Lens& p_Lens, const fr::looks::Vec3& p_Origin) {
    return {InCircle(p_Lens, p_Origin), fr::looks::Sight::Judged, true, true, true};
}

// A lens at p_Eye looking along world +X.
Lens AlongX(fr::looks::Vec3 p_Eye, float p_FovYDeg) {
    return {p_Eye, {p_Eye.x + 1.0f, p_Eye.y, p_Eye.z}, p_FovYDeg};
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

using CheckState = fr::looks::ProjectionCheck::State;

// The projection check's state over heads at p_Heads (world points), each offered in two frames of a still camera,
// whose field of view is p_TrueFov (what WorldToScreen uses) but was read as p_ReadFov (what Project is given).
CheckState CheckFov(float p_ReadFov, float p_TrueFov, std::initializer_list<fr::looks::Vec3> p_Heads) {
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    fr::looks::ProjectionCheck check;

    for (const fr::looks::Vec3& head : p_Heads) {
        for (int frame = 0; frame < 2; ++frame) {
            check.Offer(camera, p_ReadFov, 1920.0f, 1080.0f, head,
                        [&] { return fr::looks::Project(camera, p_TrueFov, 1920.0f, 1080.0f, head); });
        }
    }

    return check.Current();
}

// WorldToScreen's answer for a check step: a fixed point, counting the calls.
struct FakeSdk {
    std::optional<fr::looks::ScreenPoint> answer;
    int calls = 0;

    std::optional<fr::looks::ScreenPoint> operator()() {
        ++calls;
        return answer;
    }
};

} // namespace

TEST_CASE("a field of view read wrong never passes the projection check on heads near the center") {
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

    CHECK(CheckFov(60.0f, 40.0f, nearCenter) == CheckState::Unchecked);
}

TEST_CASE("a field of view read wrong fails the projection check on heads off center") {
    // About a quarter of the height above and to either side of the center at the true 40 degrees.
    const std::initializer_list<fr::looks::Vec3> offCenter {
        {10.0f, 0.0f, 1.8f}, {10.0f, -2.5f, 0.0f}, {10.0f, 2.5f, 0.0f}};
    CHECK(CheckFov(60.0f, 40.0f, offCenter) == CheckState::Failed);

    // Read right, the same heads pass.
    CHECK(CheckFov(40.0f, 40.0f, offCenter) == CheckState::Passed);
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

TEST_CASE("with a still camera, a disagreement hides the marks until an agreeing sample restores them") {
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    const fr::looks::Vec3 head {10.0f, 0.0f, 1.8f}; // well above the center
    const auto ours = fr::looks::Project(camera, 40.0f, 1920.0f, 1080.0f, head);
    REQUIRE(ours);
    FakeSdk agree {fr::looks::ScreenPoint {ours->x + 3.0f, ours->y}};
    FakeSdk disagree {fr::looks::ScreenPoint {ours->x + 28.0f, ours->y + 20.0f}}; // 34 px off, as on device
    fr::looks::ProjectionCheck check;

    // The first frame has no earlier camera to compare with: no sample, so no marks yet.
    CHECK_FALSE(check.Offer(camera, 40.0f, 1920.0f, 1080.0f, head, agree).sampled);
    CHECK(agree.calls == 0);
    CHECK(check.Current() == CheckState::Unchecked);

    const fr::looks::ProjectionCheck::Step passed = check.Offer(camera, 40.0f, 1920.0f, 1080.0f, head, agree);
    CHECK(passed.sampled);
    CHECK(passed.changed);
    CHECK(check.Current() == CheckState::Passed);

    const fr::looks::ProjectionCheck::Step failed = check.Offer(camera, 40.0f, 1920.0f, 1080.0f, head, disagree);
    CHECK(failed.changed);
    CHECK(failed.ours.x == doctest::Approx(ours->x));
    REQUIRE(failed.sdk);
    CHECK(fr::looks::CompareProjections(failed.ours, *failed.sdk).pixels == doctest::Approx(34.4f).epsilon(0.01));
    CHECK(check.Current() == CheckState::Failed);

    // The same verdict again changes nothing, so it is not logged again.
    CHECK_FALSE(check.Offer(camera, 40.0f, 1920.0f, 1080.0f, head, disagree).changed);
    CHECK(check.Current() == CheckState::Failed);

    // Not for the session: the next agreeing sample passes it again.
    CHECK(check.Offer(camera, 40.0f, 1920.0f, 1080.0f, head, agree).changed);
    CHECK(check.Current() == CheckState::Passed);

    // A sample that proves nothing (near the center) changes nothing either way.
    const fr::looks::Vec3 centered {10.0f, 0.0f, 0.0f};
    FakeSdk centeredOff {fr::looks::ScreenPoint {970.0f, 540.0f}};
    check.Offer(camera, 40.0f, 1920.0f, 1080.0f, centered, centeredOff);
    CHECK(check.Offer(camera, 40.0f, 1920.0f, 1080.0f, centered, centeredOff).sampled);
    CHECK(check.Current() == CheckState::Passed);
}

TEST_CASE("samples while the camera moves or zooms are ignored, and WorldToScreen is not asked") {
    const fr::looks::Vec3 head {10.0f, 0.0f, 1.8f};
    FakeSdk disagree {fr::looks::ScreenPoint {0.0f, 0.0f}};
    fr::looks::ProjectionCheck check;

    // Agreeing samples with the camera still: passed.
    const fr::looks::CameraMatrix still = LookingAlongX({0.0f, 0.0f, 0.0f});
    const auto ours = fr::looks::Project(still, 40.0f, 1920.0f, 1080.0f, head);
    REQUIRE(ours);
    FakeSdk agree {*ours};
    check.Offer(still, 40.0f, 1920.0f, 1080.0f, head, agree);
    check.Offer(still, 40.0f, 1920.0f, 1080.0f, head, agree);
    REQUIRE(check.Current() == CheckState::Passed);

    // Panning 5 cm a frame (about 7 px at the head): disagreements then are the two reads a frame apart.
    for (int frame = 1; frame <= 5; ++frame) {
        const fr::looks::ProjectionCheck::Step step =
            check.Offer(LookingAlongX({0.0f, 0.05f * static_cast<float>(frame), 0.0f}), 40.0f, 1920.0f, 1080.0f,
                        head, disagree);
        CHECK_FALSE(step.sampled);
        CHECK_FALSE(step.changed);
    }

    // Zooming in place moves the head on screen too.
    const fr::looks::CameraMatrix stopped = LookingAlongX({0.0f, 0.25f, 0.0f});
    CHECK_FALSE(check.Offer(stopped, 35.0f, 1920.0f, 1080.0f, head, disagree).sampled);
    CHECK(disagree.calls == 0);
    CHECK(check.Current() == CheckState::Passed);

    // Stopped (field of view and all): the next frame is a sample, and its disagreement counts.
    CHECK(check.Offer(stopped, 35.0f, 1920.0f, 1080.0f, head, disagree).changed);
    CHECK(disagree.calls == 1);
    CHECK(check.Current() == CheckState::Failed);
}

TEST_CASE("a sway too small to see still counts as a still camera") {
    const fr::looks::Vec3 head {10.0f, 0.0f, 1.8f};
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    const auto ours = fr::looks::Project(camera, 40.0f, 1920.0f, 1080.0f, head);
    REQUIRE(ours);
    FakeSdk agree {*ours};
    fr::looks::ProjectionCheck check;

    // Half a millimeter at 10 m: well under a pixel.
    check.Offer(camera, 40.0f, 1920.0f, 1080.0f, head, agree);
    CHECK(check.Offer(LookingAlongX({0.0f, 0.0005f, 0.0f}), 40.0f, 1920.0f, 1080.0f, head, agree).sampled);
    CHECK(check.Current() == CheckState::Passed);
}

TEST_CASE("after a frame with nothing to check, the next frame is not compared with an old camera") {
    const fr::looks::Vec3 head {10.0f, 0.0f, 1.8f};
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    FakeSdk disagree {fr::looks::ScreenPoint {0.0f, 0.0f}};
    fr::looks::ProjectionCheck check;

    check.Offer(camera, 40.0f, 1920.0f, 1080.0f, head, disagree);
    check.Unsteady(); // the camera came down, say, and went up again where it was
    CHECK_FALSE(check.Offer(camera, 40.0f, 1920.0f, 1080.0f, head, disagree).sampled);
    CHECK(check.Offer(camera, 40.0f, 1920.0f, 1080.0f, head, disagree).sampled);
    CHECK(check.Current() == CheckState::Failed);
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
    // A ball with no reach: only its point counts.
    const auto point = [](float x, float y, float w, float h) {
        return fr::looks::BallInReticle({{x, y}, 0.0f}, w, h);
    };
    CHECK(point(960.0f, 540.0f, 1920.0f, 1080.0f));
    CHECK(point(960.0f + 130.0f, 540.0f, 1920.0f, 1080.0f)); // 140 px is the edge
    CHECK_FALSE(point(960.0f + 150.0f, 540.0f, 1920.0f, 1080.0f));
    CHECK(point(640.0f, 400.0f - 90.0f, 1280.0f, 800.0f));               // 93 px is the edge
    CHECK_FALSE(point(640.0f + 70.0f, 400.0f + 70.0f, 1280.0f, 800.0f)); // 99 px away
}

TEST_CASE("zoomed in on a face, the head's ball counts though its point is outside the circle") {
    // A head point at 1.7 m, 10 m ahead; the camera at chin height (1.5 m) looks straight at it, zoomed to 5 degrees.
    const fr::looks::Vec3 head {10.0f, 0.0f, 1.7f};
    const auto face = fr::looks::ProjectBall(LookingAlongX({0.0f, 0.0f, 1.5f}), 5.0f, 1920.0f, 1080.0f, head);
    REQUIRE(face);
    CHECK_FALSE(fr::looks::BallInReticle({face->point, 0.0f}, 1920.0f, 1080.0f)); // the point alone: about 247 px up
    CHECK(fr::looks::BallInReticle(*face, 1920.0f, 1080.0f));

    // Aimed at 1 m at the same zoom, that ball is well clear of the circle.
    const auto low = fr::looks::ProjectBall(LookingAlongX({0.0f, 0.0f, 1.0f}), 5.0f, 1920.0f, 1080.0f, head);
    REQUIRE(low);
    CHECK_FALSE(fr::looks::BallInReticle(*low, 1920.0f, 1080.0f));
}

TEST_CASE("a ball's reach grows as it nears or the view narrows, around Project's point") {
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 0.0f});
    const fr::looks::Vec3 far {10.0f, -1.0f, 0.5f};
    const fr::looks::Vec3 near {5.0f, -0.5f, 0.25f}; // the same direction, half as far

    const auto farBall = fr::looks::ProjectBall(camera, 60.0f, 1600.0f, 900.0f, far);
    const auto farPoint = fr::looks::Project(camera, 60.0f, 1600.0f, 900.0f, far);
    REQUIRE(farBall);
    REQUIRE(farPoint);
    CHECK(farBall->point.x == doctest::Approx(farPoint->x));
    CHECK(farBall->point.y == doctest::Approx(farPoint->y));
    // 0.15 m at 10 m with a 60 degree view on 900 lines: 0.15 x 450 / (10 tan 30).
    CHECK(farBall->reach == doctest::Approx(11.69f).epsilon(0.01));

    const auto nearBall = fr::looks::ProjectBall(camera, 60.0f, 1600.0f, 900.0f, near);
    REQUIRE(nearBall);
    CHECK(nearBall->reach == doctest::Approx(2.0f * farBall->reach));

    const auto zoomedBall = fr::looks::ProjectBall(camera, 20.0f, 1600.0f, 900.0f, far);
    REQUIRE(zoomedBall);
    CHECK(zoomedBall->reach > 3.0f * farBall->reach);

    CHECK_FALSE(fr::looks::ProjectBall(camera, 60.0f, 1600.0f, 900.0f, {-5.0f, 0.0f, 0.0f}));
}

TEST_CASE("StillListed marks the cached entries the live list still has") {
    const std::array<int, 3> cached {4, 8, 15};
    const std::array<int, 4> live {15, 16, 23, 4};
    CHECK(fr::looks::StillListed<int>(cached, live) == std::vector<bool> {true, false, true});
    CHECK(fr::looks::StillListed<int>(cached, {}) == std::vector<bool> {false, false, false});
    CHECK(fr::looks::StillListed<int>({}, live).empty());
}

TEST_CASE("SoleInReticle picks the one visible suspect in the reticle") {
    const std::array<fr::looks::ScreenSuspect, 2> insideAndOutside {{
        {4, false, true}, // visible, but outside the circle
        {9, true, true},
    }};
    CHECK(fr::looks::SoleInReticle(insideAndOutside) == 9u);

    const std::array<fr::looks::ScreenSuspect, 2> oneHidden {{
        {2, true, false}, // in the circle, but not in plain view
        {5, true, true},
    }};
    CHECK(fr::looks::SoleInReticle(oneHidden) == 5u);
}

TEST_CASE("SoleInReticle picks no one when two visible suspects are in the reticle") {
    const std::array<fr::looks::ScreenSuspect, 2> both {{{1, true, true}, {6, true, true}}};
    CHECK_FALSE(fr::looks::SoleInReticle(both));
}

TEST_CASE("SoleInReticle picks no one while another suspect in the reticle may be coming into view") {
    // B just panned to: its ray is clear, its gate not settled, so A's marks must not stay.
    const std::array<fr::looks::ScreenSuspect, 2> panned {{{1, true, true, false}, {6, true, false, true}}};
    CHECK_FALSE(fr::looks::SoleInReticle(panned));

    // B's ray is blocked and its gate hidden: A is the one in view.
    const std::array<fr::looks::ScreenSuspect, 2> blocked {{{1, true, true, false}, {6, true, false, false}}};
    CHECK(fr::looks::SoleInReticle(blocked) == 1u);

    // B clear but outside the circle: A is the one in view.
    const std::array<fr::looks::ScreenSuspect, 2> outside {{{1, true, true, false}, {6, false, false, true}}};
    CHECK(fr::looks::SoleInReticle(outside) == 1u);

    // Only an unsettled suspect in the circle: not seen for sure yet, so no one.
    const std::array<fr::looks::ScreenSuspect, 1> alone {{{6, true, false, true}}};
    CHECK_FALSE(fr::looks::SoleInReticle(alone));
}

TEST_CASE("SoleInReticle picks no one when no visible suspect is in the reticle") {
    const std::array<fr::looks::ScreenSuspect, 2> hidden {{{0, true, false}, {1, true, false}}};
    CHECK_FALSE(fr::looks::SoleInReticle(hidden));
    CHECK_FALSE(fr::looks::SoleInReticle({}));

    const std::array<fr::looks::ScreenSuspect, 1> outside {{{3, false, true}}};
    CHECK_FALSE(fr::looks::SoleInReticle(outside));
}

TEST_CASE("a segment touches the reticle when its closest point is within 0.073 w of the center") {
    const auto in = [](fr::looks::ScreenPoint a, fr::looks::ScreenPoint b) {
        return fr::looks::SegmentInReticle(a, b, 1920.0f, 1080.0f);
    };

    // Through the center, top to bottom.
    CHECK(in({960.0f, 0.0f}, {960.0f, 1080.0f}));

    // Vertical, passing 0.072 w (138 px) and 0.074 w (142 px) from the center, either side.
    CHECK(in({960.0f + 0.072f * 1920.0f, 0.0f}, {960.0f + 0.072f * 1920.0f, 1080.0f}));
    CHECK(in({960.0f - 0.072f * 1920.0f, 0.0f}, {960.0f - 0.072f * 1920.0f, 1080.0f}));
    CHECK_FALSE(in({960.0f + 0.074f * 1920.0f, 0.0f}, {960.0f + 0.074f * 1920.0f, 1080.0f}));
    CHECK_FALSE(in({960.0f - 0.074f * 1920.0f, 0.0f}, {960.0f - 0.074f * 1920.0f, 1080.0f}));

    // Both ends outside the circle, the segment crossing it.
    CHECK(in({700.0f, 520.0f}, {1250.0f, 570.0f}));

    // Pointing at the center but stopping short of the circle.
    CHECK_FALSE(in({700.0f, 540.0f}, {800.0f, 540.0f}));

    // A single point: in when it is.
    CHECK(in({1000.0f, 560.0f}, {1000.0f, 560.0f}));
    CHECK_FALSE(in({1200.0f, 540.0f}, {1200.0f, 540.0f}));
}

TEST_CASE("a segment with an end far off screen is still tested exactly") {
    // One end 10^6 px off to the left, crossing the circle.
    CHECK(fr::looks::SegmentInReticle({960.0f - 1e6f, 540.0f}, {1000.0f, 545.0f}, 1920.0f, 1080.0f));
    // Both ends 10^6 px out, the line through the center.
    CHECK(fr::looks::SegmentInReticle({960.0f - 1e6f, 540.0f - 1e6f}, {960.0f + 1e6f, 540.0f + 1e6f}, 1920.0f,
                                      1080.0f));
    // The same, 200 px above the center.
    CHECK_FALSE(fr::looks::SegmentInReticle({960.0f - 1e6f, 340.0f}, {960.0f + 1e6f, 340.0f}, 1920.0f, 1080.0f));
}

TEST_CASE("a segment with a non-finite coordinate is not in the reticle") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    CHECK_FALSE(fr::looks::SegmentInReticle({nan, 540.0f}, {960.0f, 540.0f}, 1920.0f, 1080.0f));
    CHECK_FALSE(fr::looks::SegmentInReticle({960.0f, 540.0f}, {960.0f, nan}, 1920.0f, 1080.0f));
    CHECK_FALSE(fr::looks::SegmentInReticle({-inf, 540.0f}, {960.0f, 540.0f}, 1920.0f, 1080.0f));
    CHECK_FALSE(fr::looks::SegmentInReticle({960.0f, 540.0f}, {960.0f, 540.0f}, nan, 1080.0f));
}

TEST_CASE("a suspect's shape is an upright line and a floor star from just above its feet") {
    const fr::looks::Vec3 origin {3.0f, -2.0f, 5.0f};
    const auto points = fr::looks::ShapePoints(origin);
    const fr::looks::Vec3 foot = points[0];
    const fr::looks::Vec3 head = points[1];

    CHECK(foot.x == doctest::Approx(3.0f));
    CHECK(foot.y == doctest::Approx(-2.0f));
    CHECK(foot.z == doctest::Approx(5.1f));
    CHECK(head.x == doctest::Approx(3.0f));
    CHECK(head.y == doctest::Approx(-2.0f));
    CHECK(head.z == doctest::Approx(6.8f));

    // The segments: the line, then one arm to every other point, each point used.
    std::set<size_t> used;
    bool hasLine = false;

    for (const fr::looks::ShapeSegment& segment : fr::looks::ShapeSegments) {
        used.insert(segment.from);
        used.insert(segment.to);
        hasLine = hasLine || (std::min(segment.from, segment.to) == 0 && std::max(segment.from, segment.to) == 1);
    }

    CHECK(hasLine);
    CHECK(used.size() == points.size());

    // Every arm runs 1 m out on the floor from the foot, in a different direction, spread all around.
    std::set<int> headings;

    for (const fr::looks::ShapeSegment& segment : fr::looks::ShapeSegments) {
        const fr::looks::Vec3 a = points[segment.from];
        const fr::looks::Vec3 b = points[segment.to];

        if (std::abs(b.z - a.z) > 1e-4f)
            continue; // the upright line

        CHECK(a.z == doctest::Approx(5.1f));
        CHECK(std::hypot(b.x - a.x, b.y - a.y) == doctest::Approx(1.0f));
        headings.insert(static_cast<int>(std::lround(std::atan2(b.y - a.y, b.x - a.x) * 180.0 / 3.14159265 + 360.0)) %
                        360);
    }

    CHECK(headings == std::set<int> {0, 45, 90, 135, 180, 225, 270, 315});
}

TEST_CASE("a shape's segments with an end that would not project are skipped") {
    std::array<std::optional<fr::looks::ScreenPoint>, fr::looks::kShapePointCount> screen {};
    screen[0] = fr::looks::ScreenPoint {960.0f, 540.0f}; // the foot, at the center

    // Every other end behind the camera: no segment can be tested.
    CHECK_FALSE(fr::looks::ShapeInReticle(screen, 1920.0f, 1080.0f));

    // The head projects too: the line through the center counts.
    screen[1] = fr::looks::ScreenPoint {960.0f, 100.0f};
    CHECK(fr::looks::ShapeInReticle(screen, 1920.0f, 1080.0f));

    // Only an arm projects, and it crosses the circle.
    screen = {};
    screen[0] = fr::looks::ScreenPoint {500.0f, 540.0f};
    screen[5] = fr::looks::ScreenPoint {1500.0f, 540.0f};
    CHECK(fr::looks::ShapeInReticle(screen, 1920.0f, 1080.0f));
}

TEST_CASE("PickOf: one judged, visible suspect in the circle is picked; without marks its looks are unread") {
    using fr::looks::Pick;
    using fr::looks::Sight;
    const std::array<fr::looks::SuspectInView, 3> one {{
        {false, Sight::Unjudged, false, false, true}, // outside the circle
        {true, Sight::Judged, true, true, true},
        {false, Sight::Judged, true, true, true}, // judged at the poll, but out of the circle this frame
    }};
    const fr::looks::PickResult sole = fr::looks::PickOf(one);
    CHECK(sole.pick == Pick::Sole);
    CHECK(sole.index == 1u);

    const std::array<fr::looks::SuspectInView, 1> unread {{{true, Sight::Judged, true, true, false}}};
    const fr::looks::PickResult noMarks = fr::looks::PickOf(unread);
    CHECK(noMarks.pick == Pick::LooksUnread);
    CHECK(noMarks.index == 0u);
}

TEST_CASE("PickOf: an unjudged suspect in the circle blocks a visible one and is never picked") {
    using fr::looks::Pick;
    using fr::looks::Sight;
    const std::array<fr::looks::SuspectInView, 2> pair {{
        {true, Sight::Judged, true, true, true},
        {true, Sight::Unjudged, false, false, true}, // just panned to: no ray yet
    }};
    const fr::looks::PickResult blocked = fr::looks::PickOf(pair);
    CHECK(blocked.pick == Pick::TwoOrMore);
    CHECK_FALSE(blocked.index);

    // Alone, it waits for its ray.
    const std::array<fr::looks::SuspectInView, 1> alone {{{true, Sight::Unjudged, false, false, true}}};
    const fr::looks::PickResult waiting = fr::looks::PickOf(alone);
    CHECK(waiting.pick == Pick::NotSeenYet);
    CHECK_FALSE(waiting.index);

    const auto candidates = fr::looks::Candidates(alone);
    REQUIRE(candidates.size() == 1);
    CHECK_FALSE(candidates[0].visible);
    CHECK(candidates[0].clearNow);
}

TEST_CASE("PickOf: a judged, blocked suspect in the circle is no rival") {
    using fr::looks::Pick;
    using fr::looks::Sight;
    const std::array<fr::looks::SuspectInView, 2> behindWall {{
        {true, Sight::Judged, false, false, true}, // rayed: blocked
        {true, Sight::Judged, true, true, true},
    }};
    const fr::looks::PickResult pick = fr::looks::PickOf(behindWall);
    CHECK(pick.pick == Pick::Sole);
    CHECK(pick.index == 1u);

    // Alone and blocked: in the circle, not seen.
    const std::array<fr::looks::SuspectInView, 1> alone {{{true, Sight::Judged, false, false, true}}};
    CHECK(fr::looks::PickOf(alone).pick == Pick::NotSeenYet);
}

TEST_CASE("PickOf: a suspect out of range is left out") {
    using fr::looks::Pick;
    using fr::looks::Sight;
    const std::array<fr::looks::SuspectInView, 1> far {{{true, Sight::OutOfRange, true, true, true}}};
    CHECK(fr::looks::Candidates(far).empty());
    const fr::looks::PickResult alone = fr::looks::PickOf(far);
    CHECK(alone.pick == Pick::OutOfRange);
    CHECK_FALSE(alone.index);

    // It blocks no one nearer.
    const std::array<fr::looks::SuspectInView, 2> withNear {{
        {true, Sight::OutOfRange, true, true, true},
        {true, Sight::Judged, true, true, true},
    }};
    const fr::looks::PickResult near = fr::looks::PickOf(withNear);
    CHECK(near.pick == Pick::Sole);
    CHECK(near.index == 1u);
}

TEST_CASE("PickOf: nothing in the circle, or no suspects, is NoneInCircle") {
    using fr::looks::Pick;
    using fr::looks::Sight;
    const std::array<fr::looks::SuspectInView, 2> outside {{
        {false, Sight::Judged, true, true, true},
        {false, Sight::OutOfRange, false, false, true},
    }};
    CHECK(fr::looks::PickOf(outside).pick == Pick::NoneInCircle);
    CHECK(fr::looks::PickOf({}).pick == Pick::NoneInCircle);
}

TEST_CASE("PickOf: two visible suspects in the circle pick no one") {
    using fr::looks::Sight;
    const std::array<fr::looks::SuspectInView, 2> both {{
        {true, Sight::Judged, true, true, true},
        {true, Sight::Judged, true, false, true},
    }};
    const fr::looks::PickResult pick = fr::looks::PickOf(both);
    CHECK(pick.pick == fr::looks::Pick::TwoOrMore);
    CHECK_FALSE(pick.index);
}

TEST_CASE("a seated suspect's head in the circle picks the suspect") {
    // Seated at (14, 0, 0), its head at about 1.25 m; the camera at that height looks straight at it, zoomed to 10
    // degrees, so only the upright line's middle is in the circle.
    const std::array<fr::looks::SuspectInView, 1> seated {SeenThrough(AlongX({0.0f, 0.0f, 1.25f}, 10.0f),
                                                                      {14.0f, 0.0f, 0.0f})};
    REQUIRE(seated[0].inCircle);
    const fr::looks::PickResult pick = fr::looks::PickOf(seated);
    CHECK(pick.pick == fr::looks::Pick::Sole);
    CHECK(pick.index == 0u);
}

TEST_CASE("a body lying on the floor counts by its floor star") {
    // Knocked out at (6, 0, 0); 47's eye at 1.6 m at the origin, zoomed to 20 degrees, looks at the floor 0.7 m to
    // the body's side, where its torso would lie: the upright line is well clear of the circle, a star arm crosses it.
    const fr::looks::Vec3 origin {6.0f, 0.0f, 0.0f};
    const Lens lens {{0.0f, 0.0f, 1.6f}, {6.0f, 0.7f, 0.1f}, 20.0f};
    const auto points = fr::looks::ShapePoints(origin);
    const auto foot = ScreenOf(lens, points[0]);
    const auto head = ScreenOf(lens, points[1]);
    REQUIRE(foot);
    REQUIRE(head);
    CHECK_FALSE(fr::looks::SegmentInReticle(*foot, *head, 1920.0f, 1080.0f));
    CHECK(InCircle(lens, origin));

    // Looking at the floor 2.5 m to the side: past every arm.
    CHECK_FALSE(InCircle({{0.0f, 0.0f, 1.6f}, {6.0f, 2.5f, 0.1f}, 20.0f}, origin));
}

TEST_CASE("a shape just outside the circle is not in the reticle; just inside, it is") {
    // 20 m ahead at 10 degrees: about 309 px a meter, so the circle (140 px) ends about 0.45 m to the side. Seen level
    // from 1 m up, the floor star is 0.9 m below the center, out of the circle: only the upright line counts.
    const Lens lens = AlongX({0.0f, 0.0f, 1.0f}, 10.0f);
    CHECK_FALSE(InCircle(lens, {20.0f, -0.5f, 0.0f}));
    CHECK_FALSE(InCircle(lens, {20.0f, 0.5f, 0.0f}));
    CHECK(InCircle(lens, {20.0f, -0.4f, 0.0f}));
    CHECK(InCircle(lens, {20.0f, 0.4f, 0.0f}));

    // Above the line's top and below the star.
    CHECK_FALSE(InCircle(AlongX({0.0f, 0.0f, 2.6f}, 10.0f), {20.0f, 0.0f, 0.0f}));
    CHECK_FALSE(InCircle(AlongX({0.0f, 0.0f, -0.7f}, 10.0f), {20.0f, 0.0f, 0.0f}));

    // Behind the camera, nothing projects.
    CHECK_FALSE(InCircle(lens, {-20.0f, 0.0f, 0.0f}));
}

TEST_CASE("two suspects' shapes in the circle pick no one") {
    // Side by side 0.4 m apart, 20 m off, at 10 degrees: both in the circle.
    const Lens lens = AlongX({0.0f, 0.0f, 1.6f}, 10.0f);
    const std::array<fr::looks::SuspectInView, 2> pair {SeenThrough(lens, {20.0f, -0.2f, 0.0f}),
                                                        SeenThrough(lens, {20.0f, 0.2f, 0.0f})};
    REQUIRE(pair[0].inCircle);
    REQUIRE(pair[1].inCircle);
    CHECK(fr::looks::PickOf(pair).pick == fr::looks::Pick::TwoOrMore);

    // A seated suspect whose head is in the circle blocks a standing one farther off at the circle's edge.
    const Lens atSeated = AlongX({0.0f, 0.0f, 1.2f}, 10.0f);
    const fr::looks::SuspectInView standing = SeenThrough(atSeated, {30.0f, -0.5f, 0.0f});
    const std::array<fr::looks::SuspectInView, 2> both {SeenThrough(atSeated, {14.0f, 0.0f, 0.0f}), standing};
    REQUIRE(both[0].inCircle);
    REQUIRE(both[1].inCircle);
    CHECK(fr::looks::PickOf(both).pick == fr::looks::Pick::TwoOrMore);

    // Moved 3 m to the side, the seated one is out of the circle: the standing one is picked.
    const std::array<fr::looks::SuspectInView, 2> asideAndStanding {SeenThrough(atSeated, {14.0f, 3.0f, 0.0f}),
                                                                    standing};
    CHECK_FALSE(asideAndStanding[0].inCircle);
    const fr::looks::PickResult pick = fr::looks::PickOf(asideAndStanding);
    CHECK(pick.pick == fr::looks::Pick::Sole);
    CHECK(pick.index == 1u);
}

TEST_CASE("the capsule runs from just off the floor to head height above the origin, its samples overlapping") {
    const auto points = fr::looks::CapsulePointsOf({3.0f, -2.0f, 5.0f});
    CHECK(points.front().z == doctest::Approx(5.1f));
    CHECK(points.back().z == doctest::Approx(6.8f));

    for (size_t i = 0; i < points.size(); ++i) {
        CAPTURE(i);
        CHECK(points[i].x == doctest::Approx(3.0f));
        CHECK(points[i].y == doctest::Approx(-2.0f));

        // Neighbors closer than the radius: their balls leave no gap along the capsule.
        if (i > 0)
            CHECK(points[i].z - points[i - 1].z < fr::looks::kCapsuleRadiusMeters);
    }
}

TEST_CASE("a standing suspect's head in the circle: rays go to the sample nearest the center, then the highest") {
    // Eye height 1.7 m, 10 m from a suspect standing at the origin, zoomed to 10 degrees: about 617 px a meter, so the
    // 140 px circle plus a ball's reach spans about 0.38 m up and down.
    const fr::looks::Vec3 origin {10.0f, 0.0f, 0.0f};
    const auto aims = fr::looks::CapsuleInReticle(LookingAlongX({0.0f, 0.0f, 1.7f}), 10.0f, 1920.0f, 1080.0f, origin);
    REQUIRE(aims.size() == 2);
    CHECK(aims[0].x == doctest::Approx(10.0f));
    CHECK(aims[0].z == doctest::Approx(1.7f));
    CHECK(aims[1].z == doctest::Approx(1.8f)); // the capsule's top
}

TEST_CASE("a body lying on the floor in the circle counts, seen from eye height") {
    // Knocked out at (6, 2, 0); 47 stands at the origin with his eye at 1.6 m and looks down at the body.
    const fr::looks::Vec3 origin {6.0f, 2.0f, 0.0f};
    const fr::looks::CameraMatrix camera = LookingAt({0.0f, 0.0f, 1.6f}, {6.0f, 2.0f, 0.15f});
    const auto aims = fr::looks::CapsuleInReticle(camera, 40.0f, 1920.0f, 1080.0f, origin);
    REQUIRE_FALSE(aims.empty());
    CHECK(aims[0].z <= 0.3f); // the body's own height, not a point in the air above it

    // Looking at the floor 2 m beside the body: not in the circle.
    const fr::looks::CameraMatrix beside = LookingAt({0.0f, 0.0f, 1.6f}, {6.0f, 4.0f, 0.15f});
    CHECK(fr::looks::CapsuleInReticle(beside, 40.0f, 1920.0f, 1080.0f, origin).empty());
}

TEST_CASE("a capsule just outside the circle is not in the reticle; just inside, it is") {
    // 20 m ahead at 10 degrees: about 309 px a meter, so the circle (140 px) plus the ball's reach (46 px) ends about
    // 0.60 m to the side.
    const fr::looks::CameraMatrix camera = LookingAlongX({0.0f, 0.0f, 1.0f});
    CHECK(fr::looks::CapsuleInReticle(camera, 10.0f, 1920.0f, 1080.0f, {20.0f, -0.65f, 0.0f}).empty());
    CHECK(fr::looks::CapsuleInReticle(camera, 10.0f, 1920.0f, 1080.0f, {20.0f, 0.65f, 0.0f}).empty());
    CHECK_FALSE(fr::looks::CapsuleInReticle(camera, 10.0f, 1920.0f, 1080.0f, {20.0f, -0.55f, 0.0f}).empty());

    // Above the capsule's top and below its bottom.
    CHECK(fr::looks::CapsuleInReticle(LookingAlongX({0.0f, 0.0f, 2.6f}), 10.0f, 1920.0f, 1080.0f,
                                      {20.0f, 0.0f, 0.0f})
              .empty());
    CHECK(fr::looks::CapsuleInReticle(LookingAlongX({0.0f, 0.0f, -0.7f}), 10.0f, 1920.0f, 1080.0f,
                                      {20.0f, 0.0f, 0.0f})
              .empty());

    // Behind the camera, nothing touches.
    CHECK(fr::looks::CapsuleInReticle(camera, 10.0f, 1920.0f, 1080.0f, {-20.0f, 0.0f, 0.0f}).empty());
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
