#include "doctest.h"

#include "EssentialsPause.h"

TEST_CASE("essentials pause: PausedCalloutText differs only in the older Randomizer's way back") {
    const fr::PausedCalloutCopy s_Current = fr::PausedCalloutText(false);
    const fr::PausedCalloutCopy s_Older = fr::PausedCalloutText(true);

    CHECK(s_Current.title == s_Older.title);
    CHECK(s_Current.body != s_Older.body);
    CHECK(s_Current.uninstall == s_Older.uninstall);
}
