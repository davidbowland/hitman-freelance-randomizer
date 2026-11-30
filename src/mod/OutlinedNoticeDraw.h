#pragma once

// Draws a warning notice the way No Penalty draws its showdown reminder (layout in fr::OutlinedNotice.h): a
// warning-triangle icon and p_Text, yellow with a black outline, straight onto the foreground (no window), centred
// near the top of the screen. Render thread, inside a frame; draw it every frame it should show.

#include <string_view>

void DrawOutlinedNotice(std::string_view p_Text);
