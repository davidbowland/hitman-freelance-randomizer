#include "doctest.h"

#include "TimersPause.h"

#include <string_view>

TEST_CASE("timers pause: the callout's way back fits the Randomizer found") {
    const fr::PausedCalloutCopy s_Current = fr::TimersPausedCalloutText(false);
    const fr::PausedCalloutCopy s_Older = fr::TimersPausedCalloutText(true);
    const auto s_Has = [](std::string_view p_Text, std::string_view p_Part) {
        return p_Text.find(p_Part) != std::string_view::npos;
    };

    CHECK(s_Current.title == s_Older.title);
    CHECK(s_Current.uninstall == s_Older.uninstall);

    // One without the export counts as on whatever its Mod enabled says, so turning that off is no way back.
    CHECK(s_Has(s_Current.body, "turn off Mod enabled"));
    CHECK_FALSE(s_Has(s_Older.body, "Mod enabled"));
    CHECK(s_Has(s_Older.body, "SDK's mod list"));

    // The Randomizer uses the win times too: uninstalling this mod must not lose them.
    CHECK(s_Has(s_Current.uninstall, "Keep FreelancerTimes.txt"));
}
