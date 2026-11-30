// Outlined warning notices (see OutlinedNoticeDraw.h).

#include "OutlinedNoticeDraw.h"

#include "OutlinedNotice.h"

#include <IconsMaterialDesign.h>
#include <imgui.h>

#include <cfloat>
#include <string>

namespace {

constexpr ImU32 kNoticeColor = IM_COL32(255, 214, 0, 255); // yellow
constexpr ImU32 kNoticeOutline = IM_COL32(0, 0, 0, 255);   // black

} // namespace

void DrawOutlinedNotice(std::string_view p_Text) {
    // The icon is in the same font, so it is outlined and aligned with the text.
    std::string s_Line = ICON_MD_WARNING " ";
    s_Line.append(p_Text);
    const char* s_Begin = s_Line.c_str();
    const char* s_End = s_Begin + s_Line.size();

    ImFont* s_Font = ImGui::GetFont();
    const float s_Size = ImGui::GetFontSize() * fr::kOutlinedNoticeScale;
    const ImVec2 s_TextSize = s_Font->CalcTextSizeA(s_Size, FLT_MAX, 0.0f, s_Begin, s_End);
    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
    const fr::NoticePoint s_Pos = fr::OutlinedNoticePos(
        {s_Viewport->Pos.x, s_Viewport->Pos.y}, {s_Viewport->Size.x, s_Viewport->Size.y}, {s_TextSize.x, s_TextSize.y});
    ImDrawList* s_DrawList = ImGui::GetForegroundDrawList();
    const int s_Radius = fr::OutlineRadius(s_Size);

    // The outline: the text in black at every offset within its radius, under the yellow.
    for (int s_Dy = -s_Radius; s_Dy <= s_Radius; ++s_Dy)
        for (int s_Dx = -s_Radius; s_Dx <= s_Radius; ++s_Dx)
            if (fr::OutlineOffset(s_Dx, s_Dy, s_Radius))
                s_DrawList->AddText(s_Font, s_Size,
                                    ImVec2(s_Pos.x + static_cast<float>(s_Dx), s_Pos.y + static_cast<float>(s_Dy)),
                                    kNoticeOutline, s_Begin, s_End);

    s_DrawList->AddText(s_Font, s_Size, ImVec2(s_Pos.x, s_Pos.y), kNoticeColor, s_Begin, s_End);
}
