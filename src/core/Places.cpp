#include "Places.h"

namespace fr {

PlaceVerdict DecidePlace(MissionKind p_Kind, const PlaceChoices& p_Choices, bool p_RandomizerActive) {
    bool s_Checked = false;

    switch (p_Kind) {
        case MissionKind::None: return PlaceVerdict::NotAPlace;
        case MissionKind::Campaign: s_Checked = p_Choices.campaign; break;
        case MissionKind::Escalation: s_Checked = p_Choices.escalations; break;
        case MissionKind::Freelancer:
            if (p_RandomizerActive)
                return PlaceVerdict::RandomizerHandles;

            s_Checked = p_Choices.freelancer;
            break;
    }

    return s_Checked ? PlaceVerdict::Run : PlaceVerdict::SwitchedOff;
}

PlaceNotice PlaceNoticeFor(bool p_Enabled, const PlaceChoices& p_Choices, bool p_RandomizerActive) {
    if (!p_Enabled || p_Choices.campaign || p_Choices.escalations)
        return PlaceNotice::None;

    if (!p_Choices.freelancer)
        return PlaceNotice::NothingChecked;

    return p_RandomizerActive ? PlaceNotice::PausedFreelancerOnly : PlaceNotice::None;
}

std::string_view PlaceNoticeText(PlaceNotice p_Notice) {
    switch (p_Notice) {
        case PlaceNotice::None: break;
        case PlaceNotice::NothingChecked: return "Nothing is checked under Where it works, so this mod does nothing.";
        case PlaceNotice::PausedFreelancerOnly:
            return "Paused: Freelancer Randomizer handles Freelancer, and you chose Freelancer only.";
    }

    return {};
}

} // namespace fr
