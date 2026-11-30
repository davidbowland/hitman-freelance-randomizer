#include "doctest.h"

#include "OutlinedNotice.h"

TEST_CASE("outlined_notice_radius_is_a_twelfth_of_the_font_at_least_one") {
    CHECK(fr::OutlineRadius(0.0f) == 1);
    CHECK(fr::OutlineRadius(13.0f) == 1);
    CHECK(fr::OutlineRadius(18.2f) == 2); // 13 px UI font times 1.4
    CHECK(fr::OutlineRadius(24.0f) == 2);
    CHECK(fr::OutlineRadius(30.0f) == 3); // 2.5 rounds away from zero
}

TEST_CASE("outlined_notice_offsets_fill_a_disc_but_the_centre") {
    CHECK_FALSE(fr::OutlineOffset(0, 0, 1));
    CHECK(fr::OutlineOffset(1, 0, 1));
    CHECK(fr::OutlineOffset(1, 1, 1)); // 2 <= 1 + 1: the corners at radius 1
    CHECK_FALSE(fr::OutlineOffset(2, 0, 1));

    int s_Count = 0;

    for (int s_Dy = -2; s_Dy <= 2; ++s_Dy)
        for (int s_Dx = -2; s_Dx <= 2; ++s_Dx)
            if (fr::OutlineOffset(s_Dx, s_Dy, 2))
                ++s_Count;

    // Radius 2: 21 points with dx^2 + dy^2 <= 5, less the centre; the four (+-2, +-2) corners are out.
    CHECK(s_Count == 20);
    CHECK_FALSE(fr::OutlineOffset(2, 2, 2));
    CHECK(fr::OutlineOffset(2, 1, 2));
}

TEST_CASE("outlined_notice_is_centred_near_the_top_on_whole_pixels") {
    const fr::NoticePoint s_Pos = fr::OutlinedNoticePos({0.0f, 0.0f}, {1280.0f, 800.0f}, {301.0f, 20.0f});
    CHECK(s_Pos.x == 490.0f); // (1280 - 301) / 2 = 489.5
    CHECK(s_Pos.y == 86.0f);  // 800 * 0.12 - 10 = 86

    const fr::NoticePoint s_Offset = fr::OutlinedNoticePos({100.0f, 50.0f}, {1000.0f, 500.0f}, {200.0f, 20.0f});
    CHECK(s_Offset.x == 500.0f);
    CHECK(s_Offset.y == 100.0f);
}
