#include "BackupNotice.h"

#include <cmath>
#include <numbers>

namespace fr {

namespace {

constexpr double kWavePeriodSeconds = 1.6;
constexpr double kWaveLagSeconds = 0.25; // the outer wave behind the inner
constexpr double kWaveMinAlpha = 0.25;

} // namespace

HudBox BackupNoticeBox(float p_PosX, float p_PosY, float p_W, float p_H, float p_BoxWidth, float p_BoxHeight) {
    return HudNoticeBox(p_PosX, p_PosY, p_W, p_H, p_BoxWidth, p_BoxHeight, HudSide::Left, kBackupNoticeRiseUnits);
}

float RadioWaveAlpha(double p_Elapsed, int p_Wave) {
    const double s_Turns = (p_Elapsed - kWaveLagSeconds * p_Wave) / kWavePeriodSeconds;
    const double s_Pulse = 0.5 + 0.5 * std::cos(2.0 * std::numbers::pi * s_Turns);
    return static_cast<float>(kWaveMinAlpha + (1.0 - kWaveMinAlpha) * s_Pulse);
}

} // namespace fr
