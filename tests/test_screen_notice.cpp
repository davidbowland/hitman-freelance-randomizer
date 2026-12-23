#include "doctest.h"

#include "ScreenNotice.h"

#include <atomic>
#include <thread>

TEST_CASE("screen notice: not visible before any post") {
    fr::ScreenNotice s_Notice(6.0);
    CHECK_FALSE(s_Notice.Visible(0.0));
    CHECK_FALSE(s_Notice.Visible(100.0));
}

TEST_CASE("screen notice: a post shows it until now + seconds") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    CHECK(s_Notice.Visible(10.0));
    CHECK(s_Notice.Visible(15.9));
    CHECK_FALSE(s_Notice.Visible(16.0));
    CHECK_FALSE(s_Notice.Visible(20.0));
}

TEST_CASE("screen notice: a second post restarts the clock from the frame that sees it") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    CHECK(s_Notice.Visible(10.0));
    CHECK_FALSE(s_Notice.Visible(17.0));
    s_Notice.Post();
    CHECK(s_Notice.Visible(17.0));
    CHECK(s_Notice.Visible(22.9));
    CHECK_FALSE(s_Notice.Visible(23.0));
}

TEST_CASE("screen notice: a post while visible extends it") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    CHECK(s_Notice.Visible(10.0));
    s_Notice.Post();
    CHECK(s_Notice.Visible(14.0));
    CHECK(s_Notice.Visible(19.9));
    CHECK_FALSE(s_Notice.Visible(20.0));
}

TEST_CASE("screen notice: two posts before a frame show one notice") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    s_Notice.Post();
    CHECK(s_Notice.Visible(10.0));
    CHECK_FALSE(s_Notice.Visible(16.0));
}

TEST_CASE("screen notice: Hide ends it") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    CHECK(s_Notice.Visible(10.0));
    s_Notice.Hide();
    CHECK_FALSE(s_Notice.Visible(11.0));
    // The next post shows it again.
    s_Notice.Post();
    CHECK(s_Notice.Visible(12.0));
}

// A post Hide catches before any frame saw it is dropped, not shown later.
TEST_CASE("screen notice: Hide drops a post not yet seen") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    s_Notice.Hide();
    CHECK_FALSE(s_Notice.Visible(10.0));
}

TEST_CASE("screen notice: a clock that went back ends it") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    CHECK(s_Notice.Visible(1000.0));
    // A new ImGui context restarts its clock at 0.
    CHECK_FALSE(s_Notice.Visible(0.0));
    CHECK_FALSE(s_Notice.Visible(3.0));
    s_Notice.Post();
    CHECK(s_Notice.Visible(4.0));
}

// (0.001 + 6) - 6 rounds above 0.001: the clock-back check must not end a notice just posted.
TEST_CASE("screen notice: a post is shown at a time that rounds against its duration") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    CHECK(s_Notice.Visible(0.001));
    CHECK(s_Notice.Visible(0.001));
}

TEST_CASE("screen notice: Elapsed counts from the frame that saw the post, and again from a newer one") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    REQUIRE(s_Notice.Visible(10.0));
    CHECK(s_Notice.Elapsed(10.0) == 0.0);
    REQUIRE(s_Notice.Visible(12.5));
    CHECK(s_Notice.Elapsed(12.5) == 2.5);

    s_Notice.Post();
    REQUIRE(s_Notice.Visible(13.0));
    CHECK(s_Notice.Elapsed(13.0) == 0.0);
    REQUIRE(s_Notice.Visible(14.0));
    CHECK(s_Notice.Elapsed(14.0) == 1.0);
}

TEST_CASE("screen notice: Replaced only when the one before was still showing") {
    fr::ScreenNotice s_Notice(6.0);
    s_Notice.Post();
    REQUIRE(s_Notice.Visible(10.0));
    CHECK_FALSE(s_Notice.Replaced());

    // While the first shows; it stays so for as long as the second does.
    s_Notice.Post();
    REQUIRE(s_Notice.Visible(14.0));
    CHECK(s_Notice.Replaced());
    REQUIRE(s_Notice.Visible(19.0));
    CHECK(s_Notice.Replaced());

    // The second ended at 20, though no frame saw it end.
    s_Notice.Post();
    REQUIRE(s_Notice.Visible(20.0));
    CHECK_FALSE(s_Notice.Replaced());

    s_Notice.Hide();
    s_Notice.Post();
    REQUIRE(s_Notice.Visible(21.0));
    CHECK_FALSE(s_Notice.Replaced());

    // The clock went back with the post: a new screen, with nothing on it.
    s_Notice.Post();
    REQUIRE(s_Notice.Visible(1.0));
    CHECK_FALSE(s_Notice.Replaced());
}

// The render thread polls at a fixed frame time while the post lands, so the post is never seen at one time and
// checked at a later one; once the poster's flag is visible, the post is too. The checks run once each, however
// the threads interleave.
TEST_CASE("screen notice: posts from another thread are seen") {
    fr::ScreenNotice s_Notice(6.0);
    std::atomic<bool> s_Posted = false;

    std::thread s_Poster([&] {
        s_Notice.Post();
        s_Posted.store(true);
    });

    constexpr double kNow = 1.0;

    while (!s_Posted.load())
        s_Notice.Visible(kNow);

    CHECK(s_Notice.Visible(kNow));

    s_Poster.join();
    CHECK(s_Notice.Visible(kNow));
}
