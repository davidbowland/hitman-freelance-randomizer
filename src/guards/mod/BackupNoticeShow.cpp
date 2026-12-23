// The backup notice's display (see BackupNoticeShow.h).

#include "BackupNoticeShow.h"

#include "HudNotice.h"
#include "HudNoticeDraw.h"
#include "InvestigationFeatures.h"
#include "OverlayStyle.h"
#include "PickupNotice.h" // fr::PickupNoticeFontScale
#include "WrappedDrawText.h"

#include <IconsMaterialDesign.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>
#include <vector>

namespace {

// In the notice's font size (HudNotice.h).
constexpr float kPadY = 0.67f, kPadLeft = 0.75f, kPadRight = 1.1f;
constexpr float kIconScale = 2.0f, kIconGap = 0.75f;
constexpr float kTextScale = 1.25f;

constexpr ImVec4 kPanelColor(12.0f / 255.0f, 13.0f / 255.0f, 16.0f / 255.0f, 0.92f);
constexpr ImVec4 kTextColor(1.0f, 1.0f, 1.0f, 1.0f);

// The signal waves, in the icon's size.
constexpr float kDotRadius = 0.1f;
constexpr float kWaveRadii[] = {0.25f, 0.42f}; // inner, outer (fr::RadioWaveAlpha's 0 and 1)
constexpr float kWaveStroke = 1.0f / 12.0f;
constexpr float kWaveMinStroke = 1.5f; // pixels

// A dot with two arcs on each side, each 45 degrees either side of horizontal. The arcs pulse; the dot doesn't.
void DrawSignalWaves(ImDrawList* p_List, ImVec2 p_Center, float p_Size, double p_Elapsed, float p_Alpha) {
    constexpr float s_Pi = std::numbers::pi_v<float>;
    const float s_Stroke = std::max(p_Size * kWaveStroke, kWaveMinStroke);
    p_List->AddCircleFilled(p_Center, p_Size * kDotRadius, FadedColor(kNotableColor, p_Alpha));

    for (int i = 0; i < 2; ++i) {
        const float s_Radius = p_Size * kWaveRadii[i];
        const ImU32 s_Color = FadedColor(kNotableColor, p_Alpha * fr::RadioWaveAlpha(p_Elapsed, i));
        p_List->PathArcTo(p_Center, s_Radius, -0.25f * s_Pi, 0.25f * s_Pi);
        p_List->PathStroke(s_Color, s_Stroke);
        p_List->PathArcTo(p_Center, s_Radius, 0.75f * s_Pi, 1.25f * s_Pi);
        p_List->PathStroke(s_Color, s_Stroke);
    }
}

} // namespace

void BackupNoticeShow::Draw(const InvestigationFeatures& p_Investigations) {
    const uint32_t s_Serial = p_Investigations.NoticeSerial();
    const double s_Now = ImGui::GetTime();

    if (s_Serial != m_Seen) {
        m_Seen = s_Serial;
        m_Kind = p_Investigations.NoticeKind();
        m_Notice.Post();
    }

    const std::string_view s_Text = fr::BackupNoticeText(m_Kind);

    if (!m_Notice.Visible(s_Now) || s_Text.empty())
        return;

    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
    const ImVec2 s_View = s_Viewport->Size;

    if (s_View.x <= 0.0f || s_View.y <= 0.0f)
        return;

    ImFont* s_Font = ImGui::GetFont();
    const float s_Size = ImGui::GetFontSize() * fr::PickupNoticeFontScale(s_View.x, s_View.y);
    const float s_TextSize = std::round(s_Size * kTextScale);
    const float s_IconSize = std::round(s_Size * kIconScale);
    const float s_PadY = std::round(s_Size * kPadY);
    const float s_PadLeft = std::round(s_Size * kPadLeft);
    // Everything beside the text: the padding, the icon and the gap after it.
    const float s_TextLeft = s_PadLeft + s_IconSize + std::round(s_Size * kIconGap);
    const float s_Beside = s_TextLeft + std::round(s_Size * kPadRight);

    const float s_MaxWidth = fr::HudNoticeMaxWidth(s_View.x, s_View.y, s_Size);
    const std::vector<std::string_view> s_Lines =
        WrapForFont(s_Font, s_TextSize, s_Text, std::max(s_MaxWidth - s_Beside, 1.0f));
    float s_TextWidth = 0.0f;

    for (const std::string_view s_Line : s_Lines)
        s_TextWidth = std::max(s_TextWidth, TextWidth(s_Font, s_TextSize, s_Line));

    const float s_TextHeight = WrappedLinesHeight(s_Lines, s_TextSize);
    const fr::HudBox s_Box = fr::BackupNoticeBox(s_Viewport->Pos.x, s_Viewport->Pos.y, s_View.x, s_View.y,
                                                 std::min(s_Beside + s_TextWidth, s_MaxWidth),
                                                 std::max(s_IconSize, s_TextHeight) + 2.0f * s_PadY);
    const float s_MiddleY = s_Box.y + 0.5f * s_Box.height;

    const double s_Elapsed = m_Notice.Elapsed(s_Now);
    const float s_Alpha = fr::HudNoticeAlpha(s_Elapsed, fr::kBackupNoticeSeconds, !m_Notice.Replaced());
    ImDrawList* s_List = ImGui::GetForegroundDrawList();

    s_List->AddRectFilled(ImVec2(s_Box.x, s_Box.y), ImVec2(s_Box.x + s_Box.width, s_Box.y + s_Box.height),
                          FadedColor(kPanelColor, s_Alpha));

    const float s_IconMiddleX = s_Box.x + s_PadLeft + 0.5f * s_IconSize;

    if (m_Kind == fr::BackupNotice::Called) {
        DrawSignalWaves(s_List, ImVec2(s_IconMiddleX, s_MiddleY), s_IconSize, s_Elapsed, s_Alpha);
    }
    else {
        const char* const s_Icon = m_Kind == fr::BackupNotice::Guard ? ICON_MD_SECURITY : ICON_MD_DIRECTIONS_RUN;
        const float s_IconWidth = TextWidth(s_Font, s_IconSize, s_Icon);
        s_List->AddText(
            s_Font, s_IconSize,
            ImVec2(std::round(s_IconMiddleX - 0.5f * s_IconWidth), std::round(s_MiddleY - 0.5f * s_IconSize)),
            FadedColor(kNotableColor, s_Alpha), s_Icon);
    }

    AddWrappedLines(s_List, s_Font, s_TextSize,
                    ImVec2(s_Box.x + s_TextLeft, std::round(s_MiddleY - 0.5f * s_TextHeight)),
                    FadedColor(kTextColor, s_Alpha), s_Lines);
}
