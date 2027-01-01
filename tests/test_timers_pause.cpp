#include "doctest.h"

#include "TimersPause.h"

TEST_CASE("timers pause: only a Randomizer that can say whether it is on gets the uninstall paragraph") {
    const fr::PausedCalloutCopy s_Current = fr::TimersPausedCalloutText(false);
    const fr::PausedCalloutCopy s_Older = fr::TimersPausedCalloutText(true);

    CHECK(s_Current.title == s_Older.title);
    CHECK(s_Current.body != s_Older.body);
    CHECK_FALSE(s_Current.uninstall.empty());
    CHECK(s_Older.uninstall.empty());
}
