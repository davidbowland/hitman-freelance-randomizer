#pragma once

// The layout of an on-screen notice drawn as outlined text (header-only, no ImGui): the look the sibling mod No
// Penalty uses for its showdown reminder (NoPenaltyUi.cpp, DrawShowdownNotice). A warning-triangle icon and the
// text in yellow with a black outline, no background, 1.4 times the UI font, centred near the top of the screen.
// The icon and the words carry the warning without relying on the colour.

#include <algorithm>
#include <cmath>

namespace fr {

constexpr float kOutlinedNoticeScale = 1.4f;        // times the UI font size
constexpr float kOutlinedNoticeTopFraction = 0.12f; // the text's middle sits this far down the screen

struct NoticePoint {
    float x = 0.0f;
    float y = 0.0f;
};

// The outline's radius in whole pixels for a font of p_FontSize pixels: one twelfth of it, at least 1.
inline int OutlineRadius(float p_FontSize) {
    return static_cast<int>(std::max(1.0f, std::round(p_FontSize / 12.0f)));
}

// Whether the outline draws the text (in black) at offset (p_Dx, p_Dy): every offset within the radius (a disc, the
// corners just past it included) but the centre, where the yellow goes.
inline bool OutlineOffset(int p_Dx, int p_Dy, int p_Radius) {
    return (p_Dx != 0 || p_Dy != 0) && p_Dx * p_Dx + p_Dy * p_Dy <= p_Radius * p_Radius + 1;
}

// The text's top-left corner: centred across the viewport, its middle kOutlinedNoticeTopFraction down it, rounded
// to whole pixels so the glyphs stay sharp.
inline NoticePoint OutlinedNoticePos(NoticePoint p_ViewportPos, NoticePoint p_ViewportSize, NoticePoint p_TextSize) {
    return {std::round(p_ViewportPos.x + (p_ViewportSize.x - p_TextSize.x) * 0.5f),
            std::round(p_ViewportPos.y + p_ViewportSize.y * kOutlinedNoticeTopFraction - p_TextSize.y * 0.5f)};
}

} // namespace fr
