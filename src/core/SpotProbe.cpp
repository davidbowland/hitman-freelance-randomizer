#include "SpotProbe.h"

namespace fr {

bool StandStill::Update(double t, SpotPoint p) {
    if (!m_Armed) {
        if (m_Reported && SpotDistance(*m_Reported, p) < kSpotRearmDistance)
            return false;

        m_Armed = true;
        m_Anchor.reset();
    }

    if (!m_Anchor || SpotDistance(*m_Anchor, p) > kSpotStillRadius) {
        m_Anchor = p;
        m_AnchorAt = t;
        return false;
    }

    if (t - m_AnchorAt < kSpotStillSeconds)
        return false;

    m_Reported = m_Anchor;
    m_StillFor = t - m_AnchorAt;
    m_Armed = false;
    return true;
}

void StandStill::Reset() {
    *this = StandStill();
}

} // namespace fr
