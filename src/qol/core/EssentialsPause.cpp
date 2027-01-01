#include "EssentialsPause.h"

namespace fr {

PausedCalloutCopy EssentialsPausedCalloutText(bool p_OlderRandomizer) {
    PausedCalloutCopy s_Text;
    s_Text.title = "Freelancer Essentials is paused";
    s_Text.body = p_OlderRandomizer
                      ? "Freelancer Essentials and Freelancer Randomizer can't run at the same time. Freelancer "
                        "Randomizer has every Freelancer Essentials feature. This Freelancer Randomizer is an older "
                        "version. After you update it, it copies the settings you changed in Freelancer Essentials. "
                        "To use Freelancer Essentials instead, turn Freelancer Randomizer off in the SDK's mod list "
                        "and restart the game."
                      : "Freelancer Essentials and Freelancer Randomizer can't run at the same time. Freelancer "
                        "Randomizer has every Freelancer Essentials feature. To use Freelancer Essentials instead, "
                        "turn off Mod enabled in Freelancer Randomizer's Settings tab and restart the game.";
    s_Text.uninstall = "You don't need Freelancer Essentials while you use Freelancer Randomizer. To uninstall it, "
                       "close the game and delete FreelancerEssentials.dll and freelanceressentials.ini from the "
                       "game's Retail\\mods folder.";
    return s_Text;
}

} // namespace fr
