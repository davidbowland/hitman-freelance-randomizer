// Notice cards (see NoticeCardDraw.h).

#include "NoticeCardDraw.h"

#include "NoticeCard.h"
#include "WrappedDrawText.h"

#include <algorithm>
#include <cfloat>
#include <string_view>
#include <vector>

namespace {

constexpr ImU32 kCardBackground = IM_COL32(20, 22, 27, 230);
constexpr ImU32 kCardText = IM_COL32(236, 236, 236, 255);

} // namespace

// The icon sits beside the title's first line; the title and body wrap to the card at spaces only (WrapForFont).
void DrawNoticeCard(ImU32 p_Tone, const char* p_Icon, std::string_view p_Title, std::string_view p_Body) {
    ImFont* s_Font = ImGui::GetFont();
    const float s_Base = ImGui::GetFontSize();
    const fr::CardMetrics s_Metrics = fr::NoticeCardMetrics(s_Base);
    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
    const fr::CardBox s_Box =
        fr::NoticeCardBox(s_Viewport->Pos.x, s_Viewport->Pos.y, s_Viewport->Size.x, s_Viewport->Size.y, s_Base);
    const float s_IconWidth = s_Font->CalcTextSizeA(s_Metrics.titleSize, FLT_MAX, 0.0f, p_Icon).x;
    const float s_TextWidth = std::max(s_Box.width - s_Metrics.bar - 2.0f * s_Metrics.padX, 1.0f);
    const float s_TitleWidth = std::max(s_TextWidth - s_IconWidth - s_Metrics.gap, 1.0f);
    const bool s_HasBody = !p_Body.empty();
    const std::vector<std::string_view> s_TitleLines = WrapForFont(s_Font, s_Metrics.titleSize, p_Title, s_TitleWidth);
    const std::vector<std::string_view> s_BodyLines =
        s_HasBody ? WrapForFont(s_Font, s_Metrics.bodySize, p_Body, s_TextWidth) : std::vector<std::string_view> {};
    const float s_TitleHeight = WrappedLinesHeight(s_TitleLines, s_Metrics.titleSize);
    const float s_BodyHeight = WrappedLinesHeight(s_BodyLines, s_Metrics.bodySize);

    const ImVec2 s_Min(s_Box.x, s_Box.y);
    const ImVec2 s_Max(s_Min.x + s_Box.width,
                       s_Min.y + fr::NoticeCardHeight(s_Metrics, s_TitleHeight, s_BodyHeight, s_HasBody));
    ImDrawList* s_DrawList = ImGui::GetForegroundDrawList();

    s_DrawList->AddRectFilled(s_Min, s_Max, kCardBackground, s_Metrics.rounding);
    s_DrawList->AddRectFilled(s_Min, ImVec2(s_Min.x + s_Metrics.bar, s_Max.y), p_Tone, s_Metrics.rounding,
                              ImDrawFlags_RoundCornersLeft);

    const float s_TextX = s_Min.x + s_Metrics.bar + s_Metrics.padX;
    const float s_TitleY = s_Min.y + s_Metrics.padY;
    s_DrawList->AddText(s_Font, s_Metrics.titleSize, ImVec2(s_TextX, s_TitleY), p_Tone, p_Icon);
    AddWrappedLines(s_DrawList, s_Font, s_Metrics.titleSize, ImVec2(s_TextX + s_IconWidth + s_Metrics.gap, s_TitleY),
                    p_Tone, s_TitleLines);

    if (s_HasBody)
        AddWrappedLines(s_DrawList, s_Font, s_Metrics.bodySize,
                        ImVec2(s_TextX, s_TitleY + s_TitleHeight + s_Metrics.between), kCardText, s_BodyLines);
}
