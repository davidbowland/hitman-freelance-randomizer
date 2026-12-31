#pragma once

// Personalized Timers' words while an active Freelancer Randomizer pauses it (PeerPause.h).

#include "PeerPause.h"

namespace fr {

// p_OlderRandomizer: the Randomizer found has no FrRandomizerActive export, so it counts as on even with its own Mod
// enabled off, and the way back is to update it or turn it off in the SDK's mod list. It has no time limits, so there is
// no uninstall paragraph.
PausedCalloutCopy TimersPausedCalloutText(bool p_OlderRandomizer);

} // namespace fr
