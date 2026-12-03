#pragma once

// Wrapped text straight onto a draw list (no window), broken at spaces only
// (fr::WrapWords). Use these in place of ImFont::CalcTextSizeA and
// ImDrawList::AddText with a wrap width, which can break inside a word.
// WrappedText.h is the same for text in an ImGui window.

#include "WordWrap.h"

#include <imgui.h>

#include <cfloat>
#include <string_view>
#include <vector>

// p_Text's lines no wider than p_Width in p_Font at p_Size, each measured whole as AddText draws it.
inline std::vector<std::string_view> WrapForFont(ImFont* p_Font, float p_Size, std::string_view p_Text, float p_Width) {
    return fr::WrapWords(p_Text, p_Width, [p_Font, p_Size](std::string_view p_Line) {
        return p_Font->CalcTextSizeA(p_Size, FLT_MAX, 0.0f, p_Line.data(), p_Line.data() + p_Line.size()).x;
    });
}

// The height of p_Lines at p_Size: a line is p_Size tall in ImGui's text layout (as CalcTextSizeA counts it).
inline float WrappedLinesHeight(const std::vector<std::string_view>& p_Lines, float p_Size) {
    return static_cast<float>(p_Lines.size()) * p_Size;
}

// p_Lines one under another from p_Pos (the first line's top-left), each drawn whole, without a wrap width.
inline void AddWrappedLines(ImDrawList* p_DrawList, ImFont* p_Font, float p_Size, ImVec2 p_Pos, ImU32 p_Color,
                            const std::vector<std::string_view>& p_Lines) {
    for (const std::string_view s_Line : p_Lines) {
        if (!s_Line.empty())
            p_DrawList->AddText(p_Font, p_Size, p_Pos, p_Color, s_Line.data(), s_Line.data() + s_Line.size());

        p_Pos.y += p_Size;
    }
}
