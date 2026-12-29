#include "HudNotice.h"

#include <algorithm>
#include <cmath>

namespace fr {

namespace {

// Where a side of p_Size starting at p_Start goes to lie in the whole pixels of p_Low to p_Low + p_Room, the low end
// first when it is too large.
float MovedInside(float p_Start, float p_Size, float p_Low, float p_Room) {
    return std::max(std::min(p_Start, std::floor(p_Low + p_Room) - p_Size), std::ceil(p_Low));
}

} // namespace

float HudScale(float p_ViewWidth, float p_ViewHeight) {
    if (p_ViewWidth <= 0.0f || p_ViewHeight <= 0.0f)
        return 0.0f;

    return std::min(p_ViewWidth / 1920.0f, p_ViewHeight / 1080.0f);
}

float HudNoticeFontScale(float p_ViewWidth, float p_ViewHeight) {
    return std::max(1.0f, HudScale(p_ViewWidth, p_ViewHeight));
}

HudBox HudNoticeBox(float p_PosX, float p_PosY, float p_W, float p_H, float p_BoxWidth, float p_BoxHeight,
                    HudSide p_Side, float p_RiseUnits) {
    const float s_Scale = HudScale(p_W, p_H);
    const float s_Bottom = std::round(p_PosY + p_H - p_RiseUnits * s_Scale);

    HudBox s_Box;
    s_Box.width = std::ceil(p_BoxWidth);
    s_Box.height = std::ceil(p_BoxHeight);
    const float s_Start = p_Side == HudSide::Left
                              ? std::round(p_PosX + kHudNoticeSideUnits * s_Scale)
                              : std::round(p_PosX + p_W - kHudNoticeSideUnits * s_Scale) - s_Box.width;
    s_Box.x = MovedInside(s_Start, s_Box.width, p_PosX, p_W);
    s_Box.y = MovedInside(s_Bottom - s_Box.height, s_Box.height, p_PosY, p_H);
    return s_Box;
}

float HudNoticeMaxWidth(float p_W, float p_H, float p_Font) {
    const float s_Between = p_W - 2.0f * kHudNoticeSideUnits * HudScale(p_W, p_H);
    return std::max(std::min(kHudNoticeMaxWidthFonts * p_Font, s_Between), 1.0f);
}

float HudNoticeAlpha(double p_Elapsed, double p_Duration, bool p_FadeIn) {
    if (p_Elapsed < 0.0 || p_Elapsed >= p_Duration)
        return 0.0f;

    const double s_In = p_FadeIn ? p_Elapsed / kHudNoticeFadeInSeconds : 1.0;
    const double s_Out = (p_Duration - p_Elapsed) / kHudNoticeFadeOutSeconds;
    return static_cast<float>(std::min({s_In, s_Out, 1.0}));
}

} // namespace fr
