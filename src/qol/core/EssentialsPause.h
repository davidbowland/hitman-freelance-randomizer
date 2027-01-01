#pragma once

// Freelancer Essentials' words while an active Freelancer Randomizer pauses it (PeerPause.h).

#include "PeerPause.h"

namespace fr {

// p_OlderRandomizer: the Randomizer found is a release from before Essentials (loaded, no FrRandomizerActive
// export). It pauses Essentials even with its own Mod enabled off and copies nothing, so the body's way back says to
// update it or turn it off in the SDK's mod list instead of turning off its Mod enabled.
PausedCalloutCopy EssentialsPausedCalloutText(bool p_OlderRandomizer);

} // namespace fr
