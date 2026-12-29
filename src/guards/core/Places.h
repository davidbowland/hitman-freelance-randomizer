#pragma once

// Where Backup Investigations and Loud Footsteps run: the mission types checked under "Where it works" (the where_*
// settings), except Freelancer while Freelancer Randomizer is active, which has both features itself.

#include "Scene.h"

#include <cstdint>
#include <string_view>

namespace fr {

// where_campaign, where_escalations, where_freelancer.
struct PlaceChoices {
    bool campaign = true;
    bool escalations = false;
    bool freelancer = true;
};

enum class PlaceVerdict : uint8_t {
    Run,
    NotAPlace,         // MissionKind::None: no setting turns it on
    SwitchedOff,       // its box is unchecked
    RandomizerHandles, // Freelancer with an active Randomizer, whatever the box says
};

// p_RandomizerActive: PeerRandomizerActive (Edition.h).
PlaceVerdict DecidePlace(MissionKind p_Kind, const PlaceChoices& p_Choices, bool p_RandomizerActive);

// Why the mod runs nowhere, for the callout at the top of the Settings tab.
enum class PlaceNotice : uint8_t {
    None,
    NothingChecked,       // no box checked, with or without the Randomizer
    PausedFreelancerOnly, // Freelancer is the only box checked, and the Randomizer handles it
};

// p_Enabled: Mod enabled. While it is off there is no notice: that is why the mod runs nowhere, and the tab says so.
PlaceNotice PlaceNoticeFor(bool p_Enabled, const PlaceChoices& p_Choices, bool p_RandomizerActive);
// The callout's text; empty for None.
std::string_view PlaceNoticeText(PlaceNotice p_Notice);

} // namespace fr
