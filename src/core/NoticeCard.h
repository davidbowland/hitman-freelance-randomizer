#pragma once

// Where the notice card goes on screen and how it is measured (src/mod/NoticeCardDraw.cpp draws it, for the
// updater's safehouse notice and the backup notice). Another mod with the same updater (hitman-no-penalty) draws the
// same card on the right edge with its top at 31% of the screen height; this one goes below it, at 58%, so both can be
// read when the two mods announce at once. Its longest card, the 6-second showdown reminder, reaches about 57% of the
// height at a 26 px UI font on the Deck (1280 x 800): this card is clear of it up to about that font size, and a
// larger font can make the two overlap.

namespace fr {

constexpr float kCardWidthFraction = 0.22f;   // of the viewport width
constexpr float kCardMinWidthFonts = 20.0f;   // in UI font sizes
constexpr float kCardRightFraction = 0.0235f; // the right margin, of the viewport width
constexpr float kCardTopFraction = 0.58f;     // the other mod's card: 0.31; keep below it
constexpr float kCardTitleScale = 1.4f, kCardBodyScale = 1.2f;

struct CardBox {
    float x, y, width;
};

// Top-left and width of the card in a viewport at (posX, posY) of size (w, h) with UI font size font, in whole
// pixels. Its height comes from its wrapped text at draw time.
CardBox NoticeCardBox(float p_PosX, float p_PosY, float p_W, float p_H, float p_Font);

// The card's measurements for UI font size font, in whole pixels: the title and body font sizes, the padding inside
// the card (sides, and above and below), the colored bar's width, the gap between the icon and the title, the space
// between the title and the body, and the corner rounding.
struct CardMetrics {
    float titleSize, bodySize, padX, padY, bar, gap, between, rounding;
};

CardMetrics NoticeCardMetrics(float p_Font);

// The card's height for a wrapped title and body of those heights, in whole pixels. With no body (a title-only
// card) it is the padding and the title alone, without the space before the body.
float NoticeCardHeight(const CardMetrics& p_Metrics, float p_TitleHeight, float p_BodyHeight, bool p_HasBody);

} // namespace fr
