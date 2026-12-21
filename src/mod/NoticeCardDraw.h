#pragma once

// Draws a notice card (layout in core/NoticeCard.h): a dark card on the right of the screen with a p_Tone bar down
// its left edge, p_Icon and p_Title in p_Tone, and p_Body in light text below them. An empty p_Body gives a
// title-only card, as short as its title. Straight onto the foreground (no window, so nothing to click), menu open
// or not. Render thread, inside a frame; draw it every frame it should show.

#include <imgui.h>

#include <string_view>

void DrawNoticeCard(ImU32 p_Tone, const char* p_Icon, std::string_view p_Title, std::string_view p_Body = {});
