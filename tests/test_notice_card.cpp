#include "doctest.h"

#include "NoticeCard.h"

#include <cmath>
#include <initializer_list>
#include <string>

namespace {

struct Screen {
    float w, h, font;
};

constexpr Screen kScreens[] = {{1920.0f, 1080.0f, 18.0f}, {1280.0f, 800.0f, 16.0f}};

// The number of lines a greedy wrap at spaces gives text with at most p_PerLine characters on a line.
int WrappedLines(const std::string& p_Text, int p_PerLine) {
    int s_Lines = 1, s_Used = 0;
    std::size_t s_Start = 0;
    while (s_Start <= p_Text.size()) {
        std::size_t s_End = p_Text.find(' ', s_Start);
        if (s_End == std::string::npos)
            s_End = p_Text.size();
        const int s_Word = static_cast<int>(s_End - s_Start);
        if (s_Used == 0)
            s_Used = s_Word;
        else if (s_Used + 1 + s_Word <= p_PerLine)
            s_Used += 1 + s_Word;
        else {
            ++s_Lines;
            s_Used = s_Word;
        }
        s_Start = s_End + 1;
    }
    return s_Lines;
}

} // namespace

TEST_CASE("notice card: sits on the right at 58% of the height") {
    for (const Screen& s_Screen : kScreens) {
        CAPTURE(s_Screen.w);
        const fr::CardBox s_Box = fr::NoticeCardBox(0.0f, 0.0f, s_Screen.w, s_Screen.h, s_Screen.font);

        CHECK(s_Box.y == std::round(s_Screen.h * 0.58f));
        CHECK(s_Box.x + s_Box.width == s_Screen.w - std::round(s_Screen.w * 0.0235f));
        CHECK(s_Box.width >= s_Screen.font * 20.0f);
    }
}

TEST_CASE("notice card: clear of the no-penalty mod's showdown card at a 26 px font on the Deck") {
    // hitman-no-penalty draws the same card, with its top at 31%: the title "Showdown" and a 91-character body. Its
    // wrapped height is estimated at half the body size per character on average (the real width comes from the
    // font at draw time): 467 / 15.5, so 30 characters a line, and 4 lines. Each line is one font size tall.
    constexpr float kW = 1280.0f, kH = 800.0f, kFont = 26.0f;
    const std::string s_Body =
        "Dying or exiting early results in a campaign loss. Restart from the pause menu still works.";
    REQUIRE(s_Body.size() == 91);

    const fr::CardBox s_Ours = fr::NoticeCardBox(0.0f, 0.0f, kW, kH, kFont);
    const fr::CardMetrics s_Metrics = fr::NoticeCardMetrics(kFont);
    const float s_TextWidth = s_Ours.width - s_Metrics.bar - 2.0f * s_Metrics.padX;
    const int s_PerLine = static_cast<int>(s_TextWidth / (s_Metrics.bodySize * 0.5f));
    const int s_Lines = WrappedLines(s_Body, s_PerLine);
    CHECK(s_PerLine == 30);
    CHECK(s_Lines == 4);

    const float s_TheirTop = std::round(kH * 0.31f);
    const float s_TheirBottom =
        s_TheirTop + fr::NoticeCardHeight(s_Metrics, s_Metrics.titleSize, s_Lines * s_Metrics.bodySize, true);
    CHECK(s_TheirBottom == 453.0f); // about 57% of the height
    CHECK(s_TheirBottom <= s_Ours.y);
}

TEST_CASE("notice card: follows the viewport origin in whole pixels") {
    const fr::CardBox s_Origin = fr::NoticeCardBox(0.0f, 0.0f, 1920.0f, 1080.0f, 18.0f);
    const fr::CardBox s_Moved = fr::NoticeCardBox(100.0f, 50.0f, 1920.0f, 1080.0f, 18.0f);

    CHECK(s_Moved.x == s_Origin.x + 100.0f);
    CHECK(s_Moved.y == s_Origin.y + 50.0f);
    CHECK(s_Moved.width == s_Origin.width);

    for (const float s_Value : {s_Origin.x, s_Origin.y, s_Origin.width})
        CHECK(s_Value == std::round(s_Value));
}

TEST_CASE("notice card: never wider than the viewport between its margins") {
    // A tiny window with a large font: the minimum width in fonts gives way.
    const fr::CardBox s_Box = fr::NoticeCardBox(0.0f, 0.0f, 300.0f, 200.0f, 30.0f);
    const float s_Margin = std::round(300.0f * 0.0235f);

    CHECK(s_Box.width == 300.0f - 2.0f * s_Margin);
    CHECK(s_Box.x == s_Margin);
}

TEST_CASE("notice card: measurements at an 18 px UI font, in whole pixels") {
    const fr::CardMetrics s_Metrics = fr::NoticeCardMetrics(18.0f);

    CHECK(s_Metrics.titleSize == 25.0f); // 1.4 times the font
    CHECK(s_Metrics.bodySize == 22.0f);  // 1.2 times
    CHECK(s_Metrics.padX == 16.0f);
    CHECK(s_Metrics.padY == 13.0f);
    CHECK(s_Metrics.bar == 5.0f);
    CHECK(s_Metrics.gap == 8.0f);
    CHECK(s_Metrics.between == 7.0f);
    CHECK(s_Metrics.rounding == 4.0f);
    // The bar is 3 px wide at least, however small the font.
    CHECK(fr::NoticeCardMetrics(6.0f).bar == 3.0f);
}

TEST_CASE("notice card: measurements at a 32 px UI font, in whole pixels") {
    const fr::CardMetrics s_Metrics = fr::NoticeCardMetrics(32.0f);

    CHECK(s_Metrics.titleSize == 45.0f);
    CHECK(s_Metrics.bodySize == 38.0f);
    CHECK(s_Metrics.padX == 29.0f);
    CHECK(s_Metrics.padY == 23.0f);
    CHECK(s_Metrics.bar == 9.0f);
    CHECK(s_Metrics.gap == 14.0f);
    CHECK(s_Metrics.between == 11.0f);
    CHECK(s_Metrics.rounding == 6.0f);
}

TEST_CASE("notice card: with a body, as tall as the update card was before the card was shared") {
    // The update card's formula from before NoticeCardHeight: padding, title, the space before the body, and body.
    struct Case {
        float font, titleHeight, bodyHeight;
    };
    for (const Case& s_Case : {Case {18.0f, 25.0f, 66.0f}, Case {26.0f, 72.0f, 124.0f}, Case {32.0f, 45.4f, 114.6f}}) {
        CAPTURE(s_Case.font);
        const fr::CardMetrics s_Metrics = fr::NoticeCardMetrics(s_Case.font);
        const float s_Old = std::round(2.0f * s_Metrics.padY + s_Case.titleHeight +
                                       std::round(s_Metrics.bodySize * 0.3f) + s_Case.bodyHeight);
        CHECK(fr::NoticeCardHeight(s_Metrics, s_Case.titleHeight, s_Case.bodyHeight, true) == s_Old);
    }
}

TEST_CASE("notice card: a title-only card is the padding and the title, a card with a body adds the body") {
    const fr::CardMetrics s_Metrics = fr::NoticeCardMetrics(18.0f);

    // Padding above and below (13 each) and one title line (25).
    CHECK(fr::NoticeCardHeight(s_Metrics, 25.0f, 0.0f, false) == 51.0f);
    // The same plus the space before the body (7) and one body line (22).
    CHECK(fr::NoticeCardHeight(s_Metrics, 25.0f, 22.0f, true) == 80.0f);
    // No body: a body height passed anyway is ignored, and no space is left for it.
    CHECK(fr::NoticeCardHeight(s_Metrics, 25.0f, 22.0f, false) == 51.0f);
    // A wrapped title grows the card; fractional heights round to whole pixels.
    CHECK(fr::NoticeCardHeight(s_Metrics, 50.4f, 0.0f, false) == 76.0f);
}
