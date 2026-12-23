#include "doctest.h"

#include "Edition.h"
#include "GearSlots.h"
#include "SettingsTable.h"

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <map>
#include <string_view>

TEST_CASE("gear slots: a campaign's number is in range, every number about equally often") {
    const fr::GearSlotRange range = fr::ClampGearSlotRange(12, 20);
    constexpr int32_t seeds = 90'000;
    std::map<int32_t, int32_t> counts;

    for (int32_t seed = 0; seed < seeds; ++seed)
        ++counts[fr::GearSlotsForSeed(seed, range)];

    // The nine numbers from 12 to 20 and no other, each within 5% of its even share.
    REQUIRE(counts.size() == 9);
    CHECK(counts.begin()->first == 12);
    CHECK(counts.rbegin()->first == 20);

    for (const auto& [slots, count] : counts) {
        CAPTURE(slots);
        CHECK(count == doctest::Approx(seeds / 9.0).epsilon(0.05));
    }
}

TEST_CASE("gear slots: the same seed and range give the same number") {
    const fr::GearSlotRange range = fr::ClampGearSlotRange(fr::kGearSlotsMin, fr::kGearSlotsMax);

    for (const int32_t seed :
         {0, 1, -1, 123'456'789, std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max()}) {
        CAPTURE(seed);
        const int32_t slots = fr::GearSlotsForSeed(seed, range);
        CHECK(slots >= range.min);
        CHECK(slots <= range.max);
        CHECK(fr::GearSlotsForSeed(seed, range) == slots);
    }
}

TEST_CASE("gear slots: equal ends give that number to every campaign") {
    for (const int32_t slots : {fr::kGearSlotsMin, 17, fr::kGearSlotsMax}) {
        CAPTURE(slots);

        for (int32_t seed = -100; seed <= 100; ++seed)
            CHECK(fr::GearSlotsForSeed(seed, fr::ClampGearSlotRange(slots, slots)) == slots);
    }
}

TEST_CASE("gear slots: a range's ends are clamped, and a Most below Fewest counts as Fewest") {
    const auto check = [](int32_t min, int32_t max, int32_t wantMin, int32_t wantMax) {
        CAPTURE(min);
        CAPTURE(max);
        const fr::GearSlotRange range = fr::ClampGearSlotRange(min, max);
        CHECK(range.min == wantMin);
        CHECK(range.max == wantMax);
    };

    check(12, 20, 12, 20);
    check(-4, 1000, fr::kGearSlotsMin, fr::kGearSlotsMax);
    check(1000, 2000, fr::kGearSlotsMax, fr::kGearSlotsMax);
    // Reversed: a flat number.
    check(20, 12, 20, 20);
    check(20, 0, 20, 20);
}

TEST_CASE("gear slots: each edition has its own rows, off until turned on") {
    const auto check = [](fr::Edition has, fr::Edition lacks, std::string_view toggle,
                          std::initializer_list<std::string_view> sliders) {
        const fr::SettingInfo* on = fr::FindSettingIn(has, toggle);
        CAPTURE(toggle);
        REQUIRE(on != nullptr);
        CHECK(fr::FindSettingIn(lacks, toggle) == nullptr);
        // An ini without the key.
        CHECK_FALSE(fr::SettingChecked(*on, ""));

        for (const std::string_view key : sliders) {
            CAPTURE(key);
            const fr::SettingInfo* slider = fr::FindSettingIn(has, key);
            REQUIRE(slider != nullptr);
            CHECK(fr::FindSettingIn(lacks, key) == nullptr);
            CHECK(slider->parent == toggle);

            // The slider covers exactly what the clamp keeps.
            const auto min = static_cast<int32_t>(slider->min);
            const auto max = static_cast<int32_t>(slider->max);
            CHECK(fr::ClampGearSlots(min) == min);
            CHECK(fr::ClampGearSlots(min - 1) == min);
            CHECK(fr::ClampGearSlots(max) == max);
            CHECK(fr::ClampGearSlots(max + 1) == max);
            // One slot a notch.
            CHECK(fr::SettingStepCount(*slider) == max - min);
        }
    };

    check(fr::Edition::Randomizer, fr::Edition::Essentials, "random_gear_slots",
          {"random_gear_slots_min", "random_gear_slots_max"});
    check(fr::Edition::Essentials, fr::Edition::Randomizer, "gear_slots", {"gear_slots_count"});
}
