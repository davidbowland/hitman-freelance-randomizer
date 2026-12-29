#pragma once

// Where the backup notice (backup_guard_notice; drawn by backup/mod/BackupNoticeShow.cpp) goes on screen, for how long,
// and how its icon pulses. Its words, which the engine logs too, are in Investigations.h.

#include "HudNotice.h"

namespace fr {

inline constexpr double kBackupNoticeSeconds = 4.0;     // each backup notice stays this long (a newer one replaces it)
inline constexpr float kBackupNoticeRiseUnits = 377.0f; // its bottom edge above the viewport's (251 px on the Deck)

// The notice's box (HudNoticeBox) in the bottom left corner, above the minimap and its alert tags. On
// the Deck (1280 x 800), the second tag's top is at y 574, or 562 when its text takes three lines.
HudBox BackupNoticeBox(float p_PosX, float p_PosY, float p_W, float p_H, float p_BoxWidth, float p_BoxHeight);

// The opacity of a signal wave of the notice's icon, 0 the inner and 1 the outer: a pulse between 1 and 0.25,
// the outer a little behind. Slower than one a second, so nothing flashes.
float RadioWaveAlpha(double p_Elapsed, int p_Wave);

} // namespace fr
