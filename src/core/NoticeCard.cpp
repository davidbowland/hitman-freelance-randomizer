#include "NoticeCard.h"

#include <algorithm>
#include <cmath>

namespace fr {

CardBox NoticeCardBox(float p_PosX, float p_PosY, float p_W, float p_H, float p_Font) {
    const float s_Margin = std::round(p_W * kCardRightFraction);
    const float s_Width =
        std::round(std::min(std::max(p_W * kCardWidthFraction, p_Font * kCardMinWidthFonts), p_W - 2.0f * s_Margin));

    CardBox s_Box;
    s_Box.x = std::round(p_PosX + p_W - s_Margin - s_Width);
    s_Box.y = std::round(p_PosY + p_H * kCardTopFraction);
    s_Box.width = s_Width;
    return s_Box;
}

CardMetrics NoticeCardMetrics(float p_Font) {
    CardMetrics s_Metrics;
    s_Metrics.titleSize = std::round(p_Font * kCardTitleScale);
    s_Metrics.bodySize = std::round(p_Font * kCardBodyScale);
    s_Metrics.padX = std::round(s_Metrics.titleSize * 0.65f);
    s_Metrics.padY = std::round(s_Metrics.titleSize * 0.5f);
    s_Metrics.bar = std::max(3.0f, std::round(s_Metrics.titleSize * 0.2f));
    s_Metrics.gap = std::round(s_Metrics.titleSize * 0.3f);
    s_Metrics.between = std::round(s_Metrics.bodySize * 0.3f);
    s_Metrics.rounding = std::round(p_Font * 0.2f);
    return s_Metrics;
}

float NoticeCardHeight(const CardMetrics& p_Metrics, float p_TitleHeight, float p_BodyHeight, bool p_HasBody) {
    const float s_Content = p_HasBody ? p_TitleHeight + p_Metrics.between + p_BodyHeight : p_TitleHeight;
    return std::round(2.0f * p_Metrics.padY + s_Content);
}

} // namespace fr
