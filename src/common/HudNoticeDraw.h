#pragma once

// What the backup notice (guards/mod/BackupNoticeShow.cpp) and the pickup notice (qol/mod/PickupNoticeShow.cpp) share when
// they draw straight onto a draw list (their layout is in core/HudNotice.h).

#include <imgui.h>

#include <cfloat>
#include <string_view>

// p_Color with its opacity times p_Alpha, for a draw list. Not ImGui::GetColorU32, which applies the global alpha: the
// SDK dims that to 0.3 while its menu isn't focused, which is all of play.
inline ImU32 FadedColor(ImVec4 p_Color, float p_Alpha) {
    p_Color.w *= p_Alpha;
    return ImGui::ColorConvertFloat4ToU32(p_Color);
}

// p_Text's width on one line in p_Font at p_Size, as AddText draws it.
inline float TextWidth(ImFont* p_Font, float p_Size, std::string_view p_Text) {
    return p_Font->CalcTextSizeA(p_Size, FLT_MAX, 0.0f, p_Text.data(), p_Text.data() + p_Text.size()).x;
}
