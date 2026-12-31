#include "TimersPause.h"

namespace fr {

PausedCalloutCopy TimersPausedCalloutText(bool p_OlderRandomizer) {
    PausedCalloutCopy s_Text;
    s_Text.title = "Personalized Timers is paused";
    s_Text.body =
        p_OlderRandomizer
            ? "This Freelancer Randomizer is an older version, and Personalized Timers can't run beside it. "
              "Update it, or turn Freelancer Randomizer off in the SDK's mod list and restart the game."
            : "The newest Freelancer Randomizer has the same time limits and win times, so Personalized Timers "
              "pauses while Freelancer Randomizer is on. If Freelancer Randomizer's Settings tab has no Timed "
              "objectives, update Freelancer Randomizer. To use Personalized Timers instead, turn off Mod "
              "enabled in Freelancer Randomizer's Settings tab and restart the game.";

    // An older Randomizer has no time limits to use instead.
    if (!p_OlderRandomizer)
        s_Text.uninstall =
            "Once Freelancer Randomizer's Settings tab has Timed objectives, you don't need Personalized "
            "Timers. To uninstall it, close the game and delete PersonalizedTimers.dll and "
            "personalizedtimers.ini from the game's Retail\\mods folder. Keep FreelancerTimes.txt: it "
            "holds your win times, and Freelancer Randomizer uses it too.";

    return s_Text;
}

} // namespace fr
