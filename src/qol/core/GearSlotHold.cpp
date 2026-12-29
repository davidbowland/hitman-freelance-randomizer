#include "GearSlotHold.h"

namespace fr {

GearSlotStep GearSlotHold::OnRead(int32_t total, int32_t wanted) {
    if (m_Stopped)
        return GearSlotStep::None;

    if (total != m_Written)
        m_Game = total;

    if (total == wanted)
        return GearSlotStep::None;

    if (m_Writes >= kGearSlotMaxWrites) {
        m_Stopped = true;
        return GearSlotStep::GiveUp;
    }

    return GearSlotStep::Write;
}

void GearSlotHold::OnWritten(int32_t wanted, bool took) {
    ++m_Writes;

    if (took)
        m_Written = wanted;
    else
        m_Stopped = true;
}

} // namespace fr
