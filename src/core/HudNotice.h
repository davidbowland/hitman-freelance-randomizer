#pragma once

// Where a feature's notices go on screen, and how they fade: the backup notice (guards/mod/BackupNoticeShow.cpp) and
// the pickup notice (qol/core/PickupNotice.h). Each has a fixed corner beside the game's own HUD; the backup notice's
// is bottom left above the minimap and its alert tags.
//
// Lengths tied to the HUD are in HUD units, pixels of the game's 1920 x 1080 layout (HudScale turns them into
// pixels); lengths tied to text are in the notice's font size. The HUD's places were measured on the Deck (1280 x 800),
// where the outline's top is at y 638 and the second alert tag's at y 574, or 562 when its text takes three lines.
//
// A notice card (NoticeCard.h) reaches down over the pickup notice's place and is drawn on top of it. They meet only
// when a small mod's update card shows in a mission beside Freelancer Essentials.

namespace fr {

inline constexpr float kHudNoticeSideUnits = 45.0f;     // from the viewport's side, both notices (30 px on the Deck)
inline constexpr float kBackupNoticeRiseUnits = 377.0f; // its bottom edge above the viewport's (251 px on the Deck)
inline constexpr float kHudNoticeMaxWidthFonts = 24.0f; // in the notice's font sizes

inline constexpr double kHudNoticeFadeInSeconds = 0.15;
inline constexpr double kHudNoticeFadeOutSeconds = 0.35;

// Pixels per HUD unit: the smaller of width / 1920 and height / 1080. 0 for a viewport with no area.
float HudScale(float p_ViewWidth, float p_ViewHeight);

// The font scale of both notices, the NPC labels and the suspect marks: HudScale, never below 1 (so ImGui's normal
// font size at most grows with the screen). 1 with no viewport.
float HudNoticeFontScale(float p_ViewWidth, float p_ViewHeight);

// In whole pixels.
struct HudBox {
    float x, y, width, height;
};

enum class HudSide { Left, Right };

// A notice of that size in a viewport at (posX, posY) of size (w, h). It grows upward and sideways from its fixed
// corner: kHudNoticeSideUnits from the side p_Side, its bottom edge p_RiseUnits above the viewport's. It is moved
// inside the viewport when it would leave it; one larger than the viewport starts at its top left.
HudBox HudNoticeBox(float p_PosX, float p_PosY, float p_W, float p_H, float p_BoxWidth, float p_BoxHeight,
                    HudSide p_Side, float p_RiseUnits);
HudBox BackupNoticeBox(float p_PosX, float p_PosY, float p_W, float p_H, float p_BoxWidth, float p_BoxHeight);

// The widest either notice may be with a font of size p_Font: 24 font sizes, or the viewport between its side margins
// when that is less. At least 1.
float HudNoticeMaxWidth(float p_W, float p_H, float p_Font);

// A notice's opacity p_Elapsed seconds into its p_Duration: it fades in and out inside the duration. Without
// p_FadeIn (it replaces one still on screen) it starts opaque.
float HudNoticeAlpha(double p_Elapsed, double p_Duration, bool p_FadeIn);

// The opacity of a signal wave of the backup notice's icon, 0 the inner and 1 the outer: a pulse between 1 and 0.25,
// the outer a little behind. Slower than one a second, so nothing flashes.
float RadioWaveAlpha(double p_Elapsed, int p_Wave);

} // namespace fr
