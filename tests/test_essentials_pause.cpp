#include "doctest.h"

#include "EssentialsPause.h"

#include <string_view>

TEST_CASE("essentials pause: PausedCalloutText differs only in the older Randomizer's way back") {
    const fr::PausedCalloutCopy s_Current = fr::PausedCalloutText(false);
    const fr::PausedCalloutCopy s_Older = fr::PausedCalloutText(true);

    for (const fr::PausedCalloutCopy& s_Text : {s_Current, s_Older}) {
        CHECK_FALSE(s_Text.title.empty());
        CHECK_FALSE(s_Text.body.empty());
        CHECK_FALSE(s_Text.uninstall.empty());
    }

    // The heading and the uninstall paragraph are the same either way.
    CHECK(s_Current.title == s_Older.title);
    CHECK(s_Current.uninstall == s_Older.uninstall);

    // The body's opening sentences are shared; only the sentences after them differ, and both end a sentence.
    CHECK(s_Current.body != s_Older.body);
    size_t s_Shared = 0;

    while (s_Shared < s_Current.body.size() && s_Shared < s_Older.body.size() &&
           s_Current.body[s_Shared] == s_Older.body[s_Shared])
        ++s_Shared;

    const std::string_view s_Prefix = s_Current.body.substr(0, s_Current.body.rfind(". ", s_Shared) + 2);
    CHECK(s_Prefix.size() > 2);
    CHECK(s_Older.body.starts_with(s_Prefix));
    CHECK(s_Current.body.size() > s_Prefix.size());
    CHECK(s_Older.body.size() > s_Prefix.size());
    CHECK(s_Current.body.ends_with('.'));
    CHECK(s_Older.body.ends_with('.'));
}
