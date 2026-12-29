#include "CampaignReset.h"

#include "RandomizerPinIds.h"

namespace fr {

bool IsCampaignResetPin(uint32_t p_PinId) {
    return p_PinId == kPinAbortCampaign || p_PinId == kPinEnableHardcore || p_PinId == kPinDisableHardcore;
}

CampaignReset CampaignResetOf(uint64_t p_EntityId, uint32_t p_PinId) {
    if (p_EntityId == kCampaignAborterId && p_PinId == kPinAbortCampaign)
        return CampaignReset::Abort;

    if (p_EntityId == kHardcoreToggleId) {
        if (p_PinId == kPinEnableHardcore)
            return CampaignReset::HardcoreOn;

        if (p_PinId == kPinDisableHardcore)
            return CampaignReset::HardcoreOff;
    }

    return CampaignReset::None;
}

std::string_view CampaignResetLine(CampaignReset p_Reset) {
    switch (p_Reset) {
        case CampaignReset::Abort:
            return "campaign: Abort Campaign in the safehouse (the next campaign generation re-rolls payouts)";
        case CampaignReset::HardcoreOn:
            return "campaign: hardcore turned on in the safehouse (enableHardcore; the campaign restarts and the next "
                   "campaign generation re-rolls payouts)";
        case CampaignReset::HardcoreOff:
            return "campaign: hardcore turned off in the safehouse (disableHardcore; the campaign restarts and the "
                   "next campaign generation re-rolls payouts)";
        case CampaignReset::None: break;
    }

    return {};
}

} // namespace fr
