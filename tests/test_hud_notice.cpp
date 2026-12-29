#include "doctest.h"

#include "BackupNotice.h"
#include "HudNotice.h"
#include "PickupNotice.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct Size {
    float width, height;
};

constexpr Size kSizes[] = {{60.0f, 20.0f}, {239.6f, 47.2f}, {400.0f, 130.0f}};

float Right(const fr::HudBox& p_Box) {
    return p_Box.x + p_Box.width;
}

float Bottom(const fr::HudBox& p_Box) {
    return p_Box.y + p_Box.height;
}

// 10 wide for each character, however many bytes it has.
float Tens(std::string_view p_Text) {
    float s_Width = 0.0f;

    for (const char c : p_Text) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80)
            s_Width += 10.0f;
    }

    return s_Width;
}

using Lines = std::vector<std::string>;

} // namespace

TEST_CASE("hud notice: on the Deck, clear of the game's HUD at a fixed corner, whatever the size") {
    for (const Size& s_Size : kSizes) {
        CAPTURE(s_Size.width);
        const fr::HudBox s_Backup = fr::BackupNoticeBox(0.0f, 0.0f, 1280.0f, 800.0f, s_Size.width, s_Size.height);
        CHECK(s_Backup.x == 30.0f);
        CHECK(Bottom(s_Backup) == 549.0f);
        CHECK(Bottom(s_Backup) < 562.0f); // the top of a three-line alert tag

        const fr::HudBox s_Pickup = fr::PickupNoticeBox(0.0f, 0.0f, 1280.0f, 800.0f, s_Size.width, s_Size.height);
        CHECK(Right(s_Pickup) == 1250.0f);
        CHECK(Bottom(s_Pickup) == 626.0f);
        CHECK(Bottom(s_Pickup) < 638.0f); // the top of the held item's outline

        // Whole pixels, and never too small for what was asked.
        for (const fr::HudBox& s_Box : {s_Backup, s_Pickup}) {
            CHECK(s_Box.width == std::ceil(s_Size.width));
            CHECK(s_Box.height == std::ceil(s_Size.height));
            CHECK(s_Box.x == std::round(s_Box.x));
            CHECK(s_Box.y == std::round(s_Box.y));
        }
    }
}

TEST_CASE("hud notice: the corners keep their distances in the game's 1080p layout on larger screens") {
    const fr::HudBox s_Backup = fr::BackupNoticeBox(0.0f, 0.0f, 1920.0f, 1080.0f, 300.0f, 50.0f);
    CHECK(s_Backup.x == 45.0f);
    CHECK(Bottom(s_Backup) == 1080.0f - 377.0f);

    const fr::HudBox s_Pickup = fr::PickupNoticeBox(0.0f, 0.0f, 1920.0f, 1080.0f, 300.0f, 50.0f);
    CHECK(Right(s_Pickup) == 1920.0f - 45.0f);
    CHECK(Bottom(s_Pickup) == 1080.0f - 261.0f);

    const fr::HudBox s_Backup4K = fr::BackupNoticeBox(0.0f, 0.0f, 3840.0f, 2160.0f, 300.0f, 50.0f);
    CHECK(s_Backup4K.x == 90.0f);
    CHECK(Bottom(s_Backup4K) == 2160.0f - 754.0f);

    const fr::HudBox s_Pickup4K = fr::PickupNoticeBox(0.0f, 0.0f, 3840.0f, 2160.0f, 300.0f, 50.0f);
    CHECK(Right(s_Pickup4K) == 3840.0f - 90.0f);
    CHECK(Bottom(s_Pickup4K) == 2160.0f - 522.0f);
}

TEST_CASE("hud notice: follows the viewport's origin") {
    for (const auto s_BoxOf : {fr::BackupNoticeBox, fr::PickupNoticeBox}) {
        const fr::HudBox s_Origin = s_BoxOf(0.0f, 0.0f, 1280.0f, 800.0f, 200.0f, 40.0f);
        const fr::HudBox s_Moved = s_BoxOf(-1280.0f, 50.0f, 1280.0f, 800.0f, 200.0f, 40.0f);
        CHECK(s_Moved.x == s_Origin.x - 1280.0f);
        CHECK(s_Moved.y == s_Origin.y + 50.0f);
        CHECK(s_Moved.width == s_Origin.width);
        CHECK(s_Moved.height == s_Origin.height);
    }
}

TEST_CASE("hud notice: a box that would leave the viewport is moved inside") {
    // 1270 of 1280 wide: from either corner it would cross the far side.
    const fr::HudBox s_WideBackup = fr::BackupNoticeBox(100.0f, 50.0f, 1280.0f, 800.0f, 1270.0f, 40.0f);
    CHECK(Right(s_WideBackup) == 1380.0f);
    CHECK(Bottom(s_WideBackup) == 599.0f);

    const fr::HudBox s_WidePickup = fr::PickupNoticeBox(100.0f, 50.0f, 1280.0f, 800.0f, 1270.0f, 40.0f);
    CHECK(s_WidePickup.x == 100.0f);

    for (const auto s_BoxOf : {fr::BackupNoticeBox, fr::PickupNoticeBox}) {
        // Taller than the room above its bottom edge.
        const fr::HudBox s_Tall = s_BoxOf(100.0f, 50.0f, 1280.0f, 800.0f, 200.0f, 700.0f);
        CHECK(s_Tall.y == 50.0f);
        CHECK(s_Tall.height == 700.0f);

        // Larger than the viewport.
        const fr::HudBox s_Huge = s_BoxOf(100.0f, 50.0f, 1280.0f, 800.0f, 2000.0f, 900.0f);
        CHECK(s_Huge.x == 100.0f);
        CHECK(s_Huge.y == 50.0f);
    }
}

TEST_CASE("hud notice: 24 font sizes wide at most, less in a narrow window, never below 1") {
    CHECK(fr::HudNoticeMaxWidth(1280.0f, 800.0f, 12.0f) == doctest::Approx(288.0));
    CHECK(fr::HudNoticeMaxWidth(1920.0f, 1080.0f, 18.0f) == doctest::Approx(432.0));
    // 192 / 1920 is a tenth: margins of 4.5 each side.
    CHECK(fr::HudNoticeMaxWidth(192.0f, 800.0f, 12.0f) == doctest::Approx(183.0));
    CHECK(fr::HudNoticeMaxWidth(1.0f, 1.0f, 12.0f) == 1.0f);
    CHECK(fr::HudNoticeMaxWidth(0.0f, 0.0f, 12.0f) == 1.0f);
    CHECK(fr::HudNoticeMaxWidth(1280.0f, 800.0f, 0.0f) == 1.0f);
}

TEST_CASE("hud notice: the font scales with the game's 1080p UI, never below ImGui's normal size") {
    CHECK(fr::HudNoticeFontScale(1920.0f, 1080.0f) == doctest::Approx(1.0));
    // The Deck (1280 x 800): smaller than 1080p, so the normal size.
    CHECK(fr::HudNoticeFontScale(1280.0f, 800.0f) == doctest::Approx(1.0));
    // 4K: twice.
    CHECK(fr::HudNoticeFontScale(3840.0f, 2160.0f) == doctest::Approx(2.0));
    // A wide screen: its height sets the scale.
    CHECK(fr::HudNoticeFontScale(3440.0f, 1440.0f) == doctest::Approx(1440.0 / 1080.0));
    // A tall screen: its width.
    CHECK(fr::HudNoticeFontScale(2560.0f, 2048.0f) == doctest::Approx(2560.0 / 1920.0));
    // No viewport yet.
    CHECK(fr::HudNoticeFontScale(0.0f, 0.0f) == doctest::Approx(1.0));
}

TEST_CASE("hud notice: fades in, holds and fades out inside its duration") {
    CHECK(fr::HudNoticeAlpha(-0.1, 4.0, true) == 0.0f);
    CHECK(fr::HudNoticeAlpha(0.0, 4.0, true) == 0.0f);
    CHECK(fr::HudNoticeAlpha(0.075, 4.0, true) == doctest::Approx(0.5));
    CHECK(fr::HudNoticeAlpha(0.15, 4.0, true) == doctest::Approx(1.0));
    CHECK(fr::HudNoticeAlpha(2.0, 4.0, true) == 1.0f);
    CHECK(fr::HudNoticeAlpha(3.65, 4.0, true) == doctest::Approx(1.0));
    CHECK(fr::HudNoticeAlpha(3.825, 4.0, true) == doctest::Approx(0.5));
    CHECK(fr::HudNoticeAlpha(4.0, 4.0, true) == 0.0f);
    CHECK(fr::HudNoticeAlpha(9.0, 4.0, true) == 0.0f);
}

TEST_CASE("hud notice: one that replaces another starts opaque and still fades out") {
    CHECK(fr::HudNoticeAlpha(0.0, 4.0, false) == 1.0f);
    CHECK(fr::HudNoticeAlpha(0.075, 4.0, false) == 1.0f);
    CHECK(fr::HudNoticeAlpha(3.825, 4.0, false) == doctest::Approx(0.5));
    CHECK(fr::HudNoticeAlpha(4.0, 4.0, false) == 0.0f);
    CHECK(fr::HudNoticeAlpha(-0.1, 4.0, false) == 0.0f);
}

TEST_CASE("hud notice: the signal waves pulse between 0.25 and 1 every 1.6 s, the outer behind the inner") {
    for (const int s_Wave : {0, 1}) {
        CAPTURE(s_Wave);
        float s_Lowest = 1.0f, s_Highest = 0.0f;

        for (int i = 0; i <= 160; ++i) {
            const double s_At = i * 0.01;
            const float s_Alpha = fr::RadioWaveAlpha(s_At, s_Wave);
            CHECK(s_Alpha >= 0.25f);
            CHECK(s_Alpha <= 1.0f);
            CHECK(fr::RadioWaveAlpha(s_At + 1.6, s_Wave) == doctest::Approx(s_Alpha));
            s_Lowest = std::min(s_Lowest, s_Alpha);
            s_Highest = std::max(s_Highest, s_Alpha);
        }

        CHECK(s_Lowest == doctest::Approx(0.25).epsilon(0.01));
        CHECK(s_Highest == doctest::Approx(1.0).epsilon(0.01));
    }

    // The outer is where the inner was a quarter of a second before.
    CHECK(fr::RadioWaveAlpha(1.0, 1) == doctest::Approx(fr::RadioWaveAlpha(0.75, 0)));
    CHECK(fr::RadioWaveAlpha(1.0, 1) != doctest::Approx(fr::RadioWaveAlpha(1.0, 0)));
}

TEST_CASE("hud notice: text that fits its lines is kept whole, without dots") {
    CHECK(fr::WrapCapped("Sieger 300", 100.0f, 2, Tens) == Lines {"Sieger 300"});
    CHECK(fr::WrapCapped("Sieger 300 Viper", 100.0f, 2, Tens) == Lines {"Sieger 300", "Viper"});
    // Only blank lines are left out.
    CHECK(fr::WrapCapped("Sieger\n300\n\n", 100.0f, 2, Tens) == Lines {"Sieger", "300"});
}

TEST_CASE("hud notice: the last line ends in dots when text is left out") {
    CHECK(fr::WrapCapped("one two three four", 90.0f, 2, Tens) == Lines {"one two", "three..."});
    // The dots take the place of what they need, and of the space before them.
    CHECK(fr::WrapCapped("one two three", 70.0f, 1, Tens) == Lines {"one..."});
    CHECK(fr::WrapCapped("one two", 70.0f, 0, Tens).empty());
}

TEST_CASE("hud notice: a word wider than the line is cut with dots, on any line") {
    CHECK(fr::WrapCapped("Tranquilizer gun", 80.0f, 2, Tens) == Lines {"Tranq...", "gun"});
    CHECK(fr::WrapCapped("A Tranquilizer", 80.0f, 2, Tens) == Lines {"A", "Tranq..."});
    // No room for a letter beside the dots, or for the dots themselves.
    CHECK(fr::WrapCapped("Tranquilizer", 30.0f, 2, Tens) == Lines {"..."});
    CHECK(fr::WrapCapped("Tranquilizer", 5.0f, 2, Tens) == Lines {"..."});
}

TEST_CASE("hud notice: a cut never splits a UTF-8 character") {
    // Two, three and four bytes a character.
    CHECK(fr::WrapCapped("éééééé", 50.0f, 1, Tens) == Lines {"éé..."});
    CHECK(fr::WrapCapped("狙撃銃狙撃銃", 50.0f, 1, Tens) == Lines {"狙撃..."});
    CHECK(fr::WrapCapped("😀😀😀😀😀😀", 50.0f, 1, Tens) == Lines {"😀😀..."});
}

TEST_CASE("hud notice: no line is wider than the width, at any width the dots fit in") {
    const std::string s_Name = "The Señor's Tranquilizer Pistole für 狙撃銃狙撃銃狙撃銃 Mk II";

    for (float s_Width = 30.0f; s_Width <= 700.0f; s_Width += 10.0f) {
        CAPTURE(s_Width);
        const Lines s_Lines = fr::WrapCapped(s_Name, s_Width, 2, Tens);
        CHECK(!s_Lines.empty());
        CHECK(s_Lines.size() <= 2);

        for (const std::string& s_Line : s_Lines)
            CHECK(Tens(s_Line) <= s_Width);
    }
}
