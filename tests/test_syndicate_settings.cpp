#include "doctest.h"

#include "SyndicateSettings.h"

namespace {

using Mode = fr::ClientReqMode;

const fr::ClientReqSettings kLists {true, Mode::Campaign, {3, 4, 18}};
const fr::ClientReqSettings kEvery {true, Mode::Mission, {}};
const fr::ClientReqSettings kOff {false, Mode::Campaign, {72}};

} // namespace

TEST_CASE("syndicate settings: each syndicate keeps the ones it was chosen with") {
    fr::SyndicateSettings kept;
    CHECK(kept.Find(11) == nullptr);

    kept.Keep(11, kLists);
    kept.Keep(-22, kEvery);
    REQUIRE(kept.Find(11));
    CHECK(*kept.Find(11) == kLists);
    REQUIRE(kept.Find(-22));
    CHECK(*kept.Find(-22) == kEvery);

    kept.Keep(11, kOff);
    CHECK(*kept.Find(11) == kOff);
}

TEST_CASE("syndicate settings: an unknown seed is not kept") {
    fr::SyndicateSettings kept;
    kept.Keep(0, kLists);
    CHECK(kept.Find(0) == nullptr);
    CHECK(kept.Text().empty());
}

TEST_CASE("syndicate settings: the oldest is dropped, and keeping one again makes it the newest") {
    fr::SyndicateSettings kept;
    const int32_t max = static_cast<int32_t>(fr::SyndicateSettings::kMaxKept);

    for (int32_t seed = 1; seed <= max; ++seed)
        kept.Keep(seed, kLists);

    kept.Keep(1, kLists);
    kept.Keep(max + 1, kLists);
    CHECK(kept.Find(1));
    CHECK_FALSE(kept.Find(2));
    CHECK(kept.Find(max + 1));
}

TEST_CASE("syndicate settings: the saved text reads back") {
    fr::SyndicateSettings kept;
    kept.Keep(11, kLists);
    kept.Keep(-22, kEvery);
    kept.Keep(33, kOff);

    const fr::SyndicateSettings read = fr::SyndicateSettings::Parse(kept.Text());
    REQUIRE(read.Find(11));
    CHECK(*read.Find(11) == kLists);
    REQUIRE(read.Find(-22));
    CHECK(*read.Find(-22) == kEvery);
    REQUIRE(read.Find(33));
    CHECK(*read.Find(33) == kOff);
}

TEST_CASE("syndicate settings: entries that can't be read are skipped, the others kept") {
    const fr::SyndicateSettings read =
        fr::SyndicateSettings::Parse("x on campaign 3 | 5 maybe campaign | 6 on neither || 7 on mission | 8");

    for (const int32_t seed : {5, 6, 8})
        CHECK_FALSE(read.Find(seed));

    REQUIRE(read.Find(7));
    CHECK(*read.Find(7) == kEvery);
    CHECK(fr::SyndicateSettings::Parse("").Text().empty());
}
