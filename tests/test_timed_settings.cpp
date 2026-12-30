#include "doctest.h"

#include "PrestigeCards.h"
#include "QolSettings.h"
#include "RandomizerSettings.h"
#include "support/ModSettingsTestUtil.h"

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using fr::test::SettingsOf;

namespace {

using Texts = std::map<std::string, std::string>;

constexpr std::array kTimedEditions {fr::Edition::Randomizer, fr::Edition::Essentials};

// The line under the time per target, for the ini's texts.
std::string Example(fr::Edition edition, const Texts& texts) {
    const fr::ModSettings& mod = SettingsOf(edition);
    const fr::SettingInfo* row = fr::FindSetting(mod, "timed_trial_per_target");
    REQUIRE(row != nullptr);
    return fr::SettingNoteText(mod, *row, texts);
}

} // namespace

TEST_CASE("timed settings: each text goes to its own setting") {
    const fr::TimedSettings settings = fr::ReadTimedSettings(Texts {{"timed_trial_base", "0"},
                                                                    {"timed_trial_per_target", "45"},
                                                                    {"timed_trial_pace", "off"},
                                                                    {"timed_trial_pace_percent", "110"},
                                                                    {"timed_get_disguises", "60"},
                                                                    {"timed_hide_and_seek", "75"},
                                                                    {"timed_silent_takedown", " 90.4 "},
                                                                    {"timed_pacify_suspects", "105"}});
    CHECK(settings.trialBase == 0);
    CHECK(settings.trialPerTarget == 45);
    CHECK(settings.on);
    CHECK_FALSE(settings.pace);
    CHECK(settings.pacePercent == 110);
    CHECK(settings.getDisguises == 60);
    CHECK(settings.hideAndSeek == 75);
    CHECK(settings.silentTakedown == 90);
    CHECK(settings.pacifySuspects == 105);

    const fr::TimedSettings off = fr::ReadTimedSettings(Texts {{"timed_objectives", "off"}});
    CHECK_FALSE(off.on);
    CHECK(off.pace); // the others keep their own values
    CHECK(fr::ReadTimedSettings(Texts {{"timed_objectives", "maybe"}}).on);

    const fr::TimedRandom random = fr::ReadTimedRandom(Texts {{"timed_random", "no"}, {"timed_random_seconds", "55"}});
    CHECK_FALSE(random.on);
    CHECK(random.amount == 55);
}

TEST_CASE("timed settings: out of range is the nearest end, text that doesn't parse the default") {
    const fr::TimedSettings outside = fr::ReadTimedSettings(Texts {{"timed_trial_base", "-20"},
                                                                   {"timed_trial_per_target", "99999"},
                                                                   {"timed_trial_pace_percent", "10"},
                                                                   {"timed_get_disguises", "0"},
                                                                   {"timed_hide_and_seek", "1e9"},
                                                                   {"timed_silent_takedown", "14"},
                                                                   {"timed_pacify_suspects", "601"}});
    CHECK(outside.trialBase == 0);
    CHECK(outside.trialPerTarget == 600);
    CHECK(outside.pacePercent == 50);
    CHECK(outside.getDisguises == 15);
    CHECK(outside.hideAndSeek == 600);
    CHECK(outside.silentTakedown == 15);
    CHECK(outside.pacifySuspects == 600);
    CHECK(fr::ReadTimedRandom(Texts {{"timed_random_seconds", "500"}}).amount == 120);

    const fr::TimedSettings junk = fr::ReadTimedSettings(Texts {{"timed_trial_base", "2:00"},
                                                                {"timed_trial_per_target", ""},
                                                                {"timed_trial_pace", "maybe"},
                                                                {"timed_trial_pace_percent", "nan"},
                                                                {"timed_hide_and_seek", "long"}});
    CHECK(junk.trialBase == 120);
    CHECK(junk.trialPerTarget == 120);
    CHECK(junk.pace);
    CHECK(junk.pacePercent == 90);
    CHECK(junk.hideAndSeek == 180);
    const fr::TimedRandom random =
        fr::ReadTimedRandom(Texts {{"timed_random", "maybe"}, {"timed_random_seconds", "junk"}});
    CHECK(random.on);
    CHECK(random.amount == 30);
}

TEST_CASE("timed settings: both of Time Trial's times 0 in the ini make the time per target 0:15") {
    for (const std::string zero : {"0", "-5", "0.3"}) {
        CAPTURE(zero);
        const fr::TimedSettings settings =
            fr::ReadTimedSettings(Texts {{"timed_trial_base", "0"}, {"timed_trial_per_target", zero}});
        CHECK(settings.trialBase == 0);
        CHECK(settings.trialPerTarget == 15);
    }

    // One of them at 0 stays.
    CHECK(fr::ReadTimedSettings(Texts {{"timed_trial_per_target", "0"}}).trialPerTarget == 0);
}

TEST_CASE("timed settings: the example line under the time per target") {
    using E = fr::Edition;
    const std::string plain = "Set times for 1 to 4 targets: 4:00, 6:00, 8:00, 10:00";
    CHECK(Example(E::Essentials, {}) == plain);
    CHECK(Example(E::Randomizer, {}) == plain + ", each up to 0:30 longer or shorter");
    CHECK(Example(E::Randomizer, {{"timed_random", "false"}}) == plain);
    // A change of up to nothing is no change.
    CHECK(Example(E::Randomizer, {{"timed_random_seconds", "0"}}) == plain);
    // Essentials has no random limits, whatever its ini holds.
    CHECK(Example(E::Essentials, {{"timed_random", "true"}, {"timed_random_seconds", "60"}}) == plain);

    const Texts other {{"timed_trial_base", "30"}, {"timed_trial_per_target", "75"}, {"timed_random_seconds", "65"}};
    CHECK(Example(E::Essentials, other) == "Set times for 1 to 4 targets: 1:45, 3:00, 4:15, 5:30");
    CHECK(Example(E::Randomizer, other) ==
          "Set times for 1 to 4 targets: 1:45, 3:00, 4:15, 5:30, each up to 1:05 longer or shorter");

    // The pace doesn't change the set times, and two zeros show what the mod would use.
    CHECK(Example(E::Essentials, {{"timed_trial_pace", "false"}}) == Example(E::Essentials, {}));
    CHECK(Example(E::Essentials, {{"timed_trial_base", "0"}, {"timed_trial_per_target", "0"}}) ==
          "Set times for 1 to 4 targets: 0:15, 0:30, 0:45, 1:00");
}

TEST_CASE("timed settings: rows are grayed while a switch above them is off") {
    // The switch the menu names as the reason, or empty for a row it doesn't gray.
    const auto grayedBy = [](fr::Edition e, std::string_view key, const Texts& texts) -> std::string_view {
        const fr::ModSettings& mod = SettingsOf(e);
        const fr::SettingInfo* row = fr::FindSetting(mod, key);
        REQUIRE(row != nullptr);
        const fr::SettingInfo* off = fr::SettingOffSwitch(mod, *row, fr::LookupIn(texts));
        return off ? off->key : std::string_view {};
    };
    const Texts none;
    const Texts sectionOff {{"timed_objectives", "false"}};
    const Texts paceOff {{"timed_trial_pace", "false"}};
    const Texts bothOff {{"timed_objectives", "false"}, {"timed_trial_pace", "false"}};

    for (const fr::Edition e : kTimedEditions) {
        CAPTURE(e);

        // The section's switch grays every other row, those under a switch of their own too.
        for (const fr::SettingInfo* row : fr::SettingGroupRows(SettingsOf(e), fr::groups::TimedObjectives)) {
            CAPTURE(row->key);
            const bool isSwitch = row->key == "timed_objectives";
            CHECK(grayedBy(e, row->key, none).empty());
            CHECK(grayedBy(e, row->key, sectionOff) == (isSwitch ? "" : "timed_objectives"));
        }

        CHECK(grayedBy(e, "timed_trial_pace_percent", paceOff) == "timed_trial_pace");
        // Both off: the one to turn on first.
        CHECK(grayedBy(e, "timed_trial_pace_percent", bothOff) == "timed_objectives");
        // The set times are used without the pace too.
        CHECK(grayedBy(e, "timed_trial_base", paceOff).empty());
        CHECK(grayedBy(e, "timed_trial_per_target", paceOff).empty());

        const auto depth = [e](std::string_view key) {
            return fr::SettingDepth(SettingsOf(e), *fr::FindSetting(SettingsOf(e), key));
        };
        CHECK(depth("timed_objectives") == 0);
        CHECK(depth("timed_trial_pace") == 1);
        CHECK(depth("timed_trial_pace_percent") == 2);
    }

    CHECK(grayedBy(fr::Edition::Randomizer, "timed_random_seconds", {{"timed_random", "false"}}) == "timed_random");
}

TEST_CASE("timed settings: the Randomizer's intro sends players to the lists that keep the objectives out") {
    using Pool = fr::PrestigePool;
    const fr::ModSettings& mod = SettingsOf(fr::Edition::Randomizer);
    const auto rulesOf = [&](std::string_view key) {
        const auto it = std::find_if(mod.lists.begin(), mod.lists.end(),
                                     [key](const fr::SettingListRules& rules) { return rules.key == key; });
        REQUIRE(it != mod.lists.end());
        return *it;
    };
    const auto defaults = [&](std::string_view key) {
        const fr::SettingInfo* row = fr::FindSetting(mod, key);
        REQUIRE(row != nullptr);
        return rulesOf(key).ids(row->def);
    };
    const std::set<int32_t> regular = defaults("prestige_exclude");
    const std::set<int32_t> showdown = defaults("showdown_prestige_exclude");
    const auto offered = [](int objective, Pool pool, const std::set<int32_t>& first, const std::set<int32_t>& second) {
        const fr::PrestigeChoice* choice = fr::PrestigeChoiceByObjective(objective);
        REQUIRE(choice != nullptr);
        return fr::PrestigeChoiceDrawable(
            *choice, pool == Pool::Showdown ? fr::ShowdownPickExclude(first, second) : first, pool);
    };

    // What the intro says: none by default; the first list frees four for both kinds of mission, the second the last.
    for (const int objective : {117, 118, 119, 120}) {
        CAPTURE(objective);

        for (const Pool pool : {Pool::Regular, Pool::Showdown}) {
            CHECK_FALSE(offered(objective, pool, regular, showdown));
            CHECK(offered(objective, pool, {}, showdown));
        }
    }

    CHECK_FALSE(offered(126, Pool::Showdown, regular, showdown));
    CHECK(offered(126, Pool::Showdown, regular, {}));
    CHECK_FALSE(offered(126, Pool::Regular, {}, {}));

    // It names the lists as the menu does; Essentials has no such lists.
    const std::string_view intro = fr::SettingGroupIntro(mod, fr::groups::TimedObjectives);
    CHECK(intro.starts_with(fr::groups::TimedObjectives.intro));
    CHECK(intro.find(fr::groups::Prestige.name) != std::string_view::npos);

    for (const std::string_view key : {"prestige_exclude", "showdown_prestige_exclude"})
        CHECK(intro.find(fr::SettingLabel(mod, *fr::FindSetting(mod, key))) != std::string_view::npos);

    CHECK(fr::SettingGroupIntro(SettingsOf(fr::Edition::Essentials), fr::groups::TimedObjectives).find("Never pick") ==
          std::string_view::npos);
}

TEST_CASE("timed settings: a fold-out after Prestige objectives, a flat section after Missions & Objectives") {
    const fr::ModSettings& randomizer = SettingsOf(fr::Edition::Randomizer);
    const std::vector<const fr::SettingGroup*>& groups =
        fr::SettingSectionGroups(randomizer, fr::sections::ObjectivesMoney);
    const auto prestige = std::find(groups.begin(), groups.end(), &fr::groups::Prestige);
    REQUIRE(prestige != groups.end());
    REQUIRE(prestige + 1 != groups.end());
    CHECK(*(prestige + 1) == &fr::groups::TimedObjectives);
    CHECK_FALSE(fr::SettingGroupIsSection(randomizer, fr::groups::TimedObjectives));

    // The rows Essentials shows, in its order, then the Randomizer's own.
    const fr::ModSettings& essentials = SettingsOf(fr::Edition::Essentials);
    const std::vector<const fr::SettingInfo*>& all = fr::SettingGroupRows(randomizer, fr::groups::TimedObjectives);
    const std::vector<const fr::SettingInfo*>& shared = fr::SettingGroupRows(essentials, fr::groups::TimedObjectives);
    REQUIRE(all.size() == shared.size() + 2);
    CHECK(std::equal(shared.begin(), shared.end(), all.begin()));
    CHECK(all[shared.size()]->key == "timed_random");
    CHECK(all[shared.size() + 1]->key == "timed_random_seconds");

    // The two Time Trial sliders: the same place for the same time.
    const fr::SettingInfo& base = *all[1];
    const fr::SettingInfo& perTarget = *all[2];
    CHECK(fr::SettingStepCount(base) == fr::SettingStepCount(perTarget));

    for (const double seconds : {0.0, 15.0, 120.0, 585.0, 600.0}) {
        CAPTURE(seconds);
        CHECK(fr::SettingStepIndex(base, seconds) == fr::SettingStepIndex(perTarget, seconds));
        CHECK(fr::SettingStepValue(base, fr::SettingStepIndex(base, seconds)) == seconds);
    }
}
