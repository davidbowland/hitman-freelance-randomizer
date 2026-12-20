#pragma once

// Pure part of the variant spot report (probe_roles, "Record NPC movement (for mapping new variants)", after a
// checked map variant loads): when 47 stands still for kSpotStillSeconds, the mod logs the
// NPCs nearest that spot, so an NPC seen in game (one a variant left
// stranded, say) can be named in the log by walking up to it and waiting.

#include "SpotPoint.h" // SpotPoint, SpotDistance, NearestPoints

#include <cstddef>
#include <optional>

namespace fr {

constexpr double kSpotSampleEvery = 0.5;   // s of play between reads of 47's position
constexpr double kSpotStillSeconds = 8.0;  // s within kSpotStillRadius before a report
constexpr double kSpotStillRadius = 1.0;   // m, 3D, from where 47 stopped
constexpr double kSpotRearmDistance = 4.0; // m, 3D: 47 must leave the last reported spot this far first
constexpr size_t kSpotNearest = 8;         // NPCs listed per report
constexpr double kSpotMaxDistance = 80.0;  // m, 3D: farther NPCs are not listed
constexpr size_t kSpotMaxReports = 30;     // per scene load

// Tells when 47 has stood still: fed 47's position at increasing times.
class StandStill {
public:
    // A sample at t seconds of play. True exactly once per stop: when every
    // sample since the stop began stayed within kSpotStillRadius of its first
    // one for at least kSpotStillSeconds. After a report, no other one until a
    // sample is at least kSpotRearmDistance from the reported spot.
    bool Update(double t, SpotPoint p);

    // The reported spot (the stop's first sample), once Update returned true.
    std::optional<SpotPoint> Reported() const { return m_Reported; }

    // Seconds the reported stop had lasted when reported.
    double StillFor() const { return m_StillFor; }

    void Reset();

private:
    std::optional<SpotPoint> m_Anchor; // the current stop's first sample
    double m_AnchorAt = 0.0;
    std::optional<SpotPoint> m_Reported;
    bool m_Armed = true;
    double m_StillFor = 0.0;
};

} // namespace fr
