#include "doctest.h"

#include "CaseModels.h"
#include "Edition.h"
#include "Footsteps.h"
#include "GearReturn.h"
#include "LogTopics.h"
#include "NpcItemLabels.h"
#include "ParamNames.h"
#include "PrestigeCards.h"
#include "RandomizerConfig.h"
#include "TextNoCase.h"
#include "support/ModSettingsTestUtil.h"

#include <algorithm>
#include <array>
#include <optional>
#include <map>
#include <set>
#include <span>
#include <string>
#include <vector>

using fr::test::AllRows;
using fr::test::kEditions;
using fr::test::SettingSectionOf;
using fr::test::SettingsOf;
using fr::test::ShowsUnder;

namespace {

// The two with the quality-of-life features.
constexpr std::array kQolEditions {fr::Edition::Randomizer, fr::Edition::Essentials};

fr::Edition OtherQolEdition(fr::Edition edition) {
    return edition == fr::Edition::Essentials ? fr::Edition::Randomizer : fr::Edition::Essentials;
}

std::vector<std::string_view> KeysOf(fr::Edition edition) {
    std::vector<std::string_view> keys;

    for (const fr::SettingInfo* info : SettingsOf(edition).rows)
        keys.push_back(info->key);

    return keys;
}

// The row's place among the edition's rows, or how many it has.
size_t IndexIn(fr::Edition edition, std::string_view key) {
    const auto& table = SettingsOf(edition).rows;

    for (size_t i = 0; i < table.size(); ++i) {
        if (table[i]->key == key)
            return i;
    }

    return table.size();
}

// Two times in seconds that may not both be 0, as a mod defines such rows.
constexpr fr::SettingInfo kFirstTime {"first_time",
                                      &fr::groups::General,
                                      "First time",
                                      "The first.",
                                      fr::SettingType::Int,
                                      "120",
                                      0,
                                      600,
                                      15,
                                      false,
                                      {},
                                      {},
                                      {},
                                      {},
                                      {},
                                      {},
                                      false,
                                      true,
                                      "second_time"};
constexpr fr::SettingInfo kSecondTime {"second_time",
                                       &fr::groups::General,
                                       "Second time",
                                       "The second.",
                                       fr::SettingType::Int,
                                       "120",
                                       0,
                                       600,
                                       15,
                                       false,
                                       {},
                                       {},
                                       {},
                                       {},
                                       {},
                                       {},
                                       false,
                                       true,
                                       "first_time"};

} // namespace

TEST_CASE("settings table: rows are well formed") {
    std::set<std::string_view> keys;

    for (const fr::SettingInfo* const row : AllRows()) {
        const fr::SettingInfo& info = *row;
        CAPTURE(info.key);
        CHECK(keys.insert(info.key).second);
        CHECK(info.group != nullptr);
        CHECK(!info.label.empty());
        CHECK(!info.help.empty());
        // random_loadout_delay is set by hand in the ini only; the mod never writes it.
        CHECK(info.key != "random_loadout_delay");

        switch (info.type) {
            case fr::SettingType::Bool: CHECK(fr::ParseSettingBool(info.def).has_value()); break;
            case fr::SettingType::Int:
            case fr::SettingType::Number: {
                CHECK(info.min < info.max);
                const auto def = fr::ParseSettingNumber(info.def);
                REQUIRE(def.has_value());
                CHECK(*def >= info.min);
                CHECK(*def <= info.max);
                // The default survives the menu's normalization unchanged.
                CHECK(fr::SameSettingValue(info, fr::NormalizeSettingNumber(info, *def), info.def));
                break;
            }
            case fr::SettingType::Choice: {
                // The default is one of the choices.
                CHECK(fr::SettingChoiceIndex(info, info.def) >= 0);
                break;
            }
            case fr::SettingType::List: break;
        }
    }

    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const auto& table = SettingsOf(e).rows;
        REQUIRE(!table.empty());

        for (size_t i = 0; i < table.size(); ++i) {
            const fr::SettingInfo& info = *table[i];
            CAPTURE(info.key);

            // Every choice has a name the menu shows.
            if (info.type == fr::SettingType::Choice) {
                for (const std::string_view choice : fr::SettingChoices(info))
                    CHECK(!fr::SettingChoiceLabel(fr::BuiltSettings(), info, choice).empty());
            }

            // A choice drawn as a checkbox offers "off" and one other value (checked).
            if (info.checkbox) {
                CHECK(info.type == fr::SettingType::Choice);
                const std::vector<std::string_view> choices = fr::SettingChoices(info);
                CHECK(choices.size() == 2);
                CHECK(std::count(choices.begin(), choices.end(), "off") == 1);
            }

            const std::string_view parentKey = fr::SettingParent(SettingsOf(e), info);

            if (parentKey.empty())
                continue;

            // The switch is in the edition (a small edition leaves out its feature's own switch), drawn there as a
            // checkbox, in the row's section, before it (the row is drawn under it).
            const fr::SettingInfo* parent = fr::FindSetting(SettingsOf(e), parentKey);

            if (!parent && fr::IsSmallEdition(e))
                continue;

            REQUIRE(parent != nullptr);
            CHECK(fr::SettingIsCheckbox(*parent));
            CHECK(SettingSectionOf(SettingsOf(e), fr::DisplayGroup(SettingsOf(e), *parent)) ==
                  SettingSectionOf(SettingsOf(e), fr::DisplayGroup(SettingsOf(e), info)));
            CHECK(IndexIn(e, parent->key) < i);
        }

        CHECK(fr::FindSetting(SettingsOf(e), "no_such_key") == nullptr);
    }

    CHECK(fr::FindSetting("no_such_key") == nullptr);
}

TEST_CASE("settings table: each group's rows are together, in the tab's order, testing tools last") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const fr::ModSettings& mod = SettingsOf(e);
        // The groups in the order the rows first reach them, and in the order the sections list them.
        std::vector<const fr::SettingGroup*> reached;
        std::vector<const fr::SettingGroup*> listed;
        std::set<std::string_view> names;

        for (const fr::SettingInfo* info : mod.rows) {
            CAPTURE(info->key);
            const fr::SettingGroup* group = &fr::DisplayGroup(mod, *info);

            if (reached.empty() || reached.back() != group) {
                // Not left and come back to.
                CHECK(std::find(reached.begin(), reached.end(), group) == reached.end());
                reached.push_back(group);
            }
        }

        // No empty group, and no two with the same name.
        for (const fr::SettingSectionLayout& section : mod.sections) {
            for (const fr::SettingGroup* group : section.groups) {
                CAPTURE(group->name);
                listed.push_back(group);
                CHECK(names.insert(group->name).second);
            }
        }

        CHECK(reached == listed);
    }

    CHECK(ShowsUnder(fr::BuiltSettings(), *fr::BuiltSettings().rows.back(), fr::groups::Testing));

    // A capital first, then lower case but for "AI" and "NPCs".
    const auto sentenceCase = [](std::string_view name) {
        CAPTURE(name);
        REQUIRE(!name.empty());
        CHECK(name.back() != ':');
        CHECK((name[0] >= 'A' && name[0] <= 'Z'));

        for (size_t at = name.find(' '); at != std::string_view::npos; at = name.find(' ', at + 1)) {
            const std::string_view word = name.substr(at + 1, name.find(' ', at + 1) - at - 1);
            CHECK((word == "AI" || word == "NPCs" ||
                   word.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ") == std::string_view::npos));
        }
    };

    for (const fr::SettingSectionLayout& section : fr::BuiltSettings().sections) {
        sentenceCase(section.section->name);

        for (const fr::SettingGroup* group : section.groups)
            sentenceCase(group->name);
    }

    // Labels, as each edition shows them: no trailing colon, one space after an inner one ("Log: payouts").
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);

        for (const fr::SettingInfo* info : SettingsOf(e).rows) {
            const std::string_view label = fr::SettingLabel(SettingsOf(e), *info);
            CAPTURE(info->key);
            REQUIRE(!label.empty());
            CHECK(!fr::SettingHelp(SettingsOf(e), *info).empty());
            CHECK(label.back() != ':');
            CHECK(label.find(":  ") == std::string_view::npos);

            const size_t colon = label.find(':');
            if (colon != std::string_view::npos)
                CHECK(label.substr(colon, 2) == ": ");
        }
    }
}

TEST_CASE("settings table: every group is in a section, the sections in the tab's order") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const fr::ModSettings& mod = SettingsOf(e);
        REQUIRE(!mod.sections.empty());
        CHECK(mod.sections.front().section == &fr::sections::General);
        CHECK(mod.sections.back().section == &fr::sections::Advanced);
        std::set<std::string_view> names;
        std::set<const fr::SettingGroup*> drawn;

        for (const fr::SettingSectionLayout& layout : mod.sections) {
            const fr::SettingSection& section = *layout.section;
            const std::vector<const fr::SettingGroup*> groups = fr::SettingSectionGroups(mod, section);
            CAPTURE(section.name);
            CHECK(!section.name.empty());
            CHECK(names.insert(section.name).second);
            // No empty section; only General (Mod enabled, at the top) shows its rows with no group of its own.
            REQUIRE(!groups.empty());

            // Every group of a section with several gets a fold-out heading. A section's only group: in the
            // Randomizer, none only when it is named as its section; none in the other editions (flat).
            for (const fr::SettingGroup* group : groups) {
                CHECK(drawn.insert(group).second);
                const bool flat = groups.size() == 1 && (e != fr::Edition::Randomizer || group->name == section.name);
                CHECK(fr::SettingGroupIsSection(mod, *group) == flat);
            }
        }

        // Every row is drawn once: its display group is in one of the edition's sections, and lists it once.
        for (const fr::SettingInfo* info : mod.rows) {
            CAPTURE(info->key);
            const fr::SettingGroup& group = fr::DisplayGroup(mod, *info);
            CHECK(drawn.contains(&group));
            const std::vector<const fr::SettingInfo*> rows = fr::SettingGroupRows(mod, group);
            CHECK(std::count(rows.begin(), rows.end(), info) == 1);
        }

        CHECK(fr::SettingGroupIsSection(mod, fr::groups::General));

        // Safehouse's one group, "Coin, crate, fishing and gear": a fold-out in the Randomizer, right under the section
        // in Essentials.
        if (!fr::IsSmallEdition(e)) {
            CHECK(fr::SettingSectionGroups(mod, fr::sections::Safehouse) ==
                  std::vector<const fr::SettingGroup*> {&fr::groups::Safehouse});
            CHECK(fr::SettingGroupIsSection(mod, fr::groups::Safehouse) == (e == fr::Edition::Essentials));
        }

        // Sub-sections stay short. Map variants splits its chances under a heading per map; the Logs are alike
        // switches, one per log topic (Testing tools, beside them, holds five); supply crates (with gun crates) and
        // footsteps (with their ranges) were merged on purpose (a range or gun odds mean nothing without their
        // switch); timed objectives have ten rows under the switch for them all.
        for (const fr::SettingGroup* group : drawn) {
            if (group == &fr::groups::Variants || group == &fr::groups::Logs || group == &fr::groups::Crates ||
                group == &fr::groups::Footsteps || group == &fr::groups::TimedObjectives)
                continue;

            CAPTURE(group->name);
            CHECK(fr::SettingGroupRows(mod, *group).size() <= 10);
        }
    }
}

TEST_CASE("settings table: Advanced holds only the logs and the testing tools") {
    for (const fr::SettingInfo* info : fr::BuiltSettings().rows) {
        CAPTURE(info->key);
        const fr::SettingGroup& group = fr::DisplayGroup(fr::BuiltSettings(), *info);
        CHECK((SettingSectionOf(fr::BuiltSettings(), group) == &fr::sections::Advanced) ==
              (&group == &fr::groups::Logs || &group == &fr::groups::Testing));
    }
}

TEST_CASE("settings table: each row's default is what its mod starts with") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);

        for (const fr::SettingInfo* info : SettingsOf(e).rows) {
            CAPTURE(info->key);
            // Exactly one owner, or one log topic, has the key.
            size_t owners = 0;

            for (const fr::SettingStartValue startValue : SettingsOf(e).startValues)
                owners += startValue(info->key).has_value();

            for (const fr::LogTopic* const topic : SettingsOf(e).topicsToShow)
                owners += topic->Key() == info->key;

            CHECK(owners == 1);
            const std::optional<std::string> held = fr::SettingStartValueOf(SettingsOf(e), info->key);
            REQUIRE(held.has_value());
            CAPTURE(*held);
            CHECK(fr::SameSettingValue(*info, *held, info->def));
        }

        CHECK_FALSE(fr::SettingStartValueOf(SettingsOf(e), "no_such_setting").has_value());
    }
}

TEST_CASE("settings table: the Starting locations group and its rows") {
    const auto index = [](std::string_view key) { return IndexIn(fr::Edition::Randomizer, key); };

    // In Maps, right after Map variants.
    const std::vector<const fr::SettingGroup*> maps = fr::SettingSectionGroups(fr::BuiltSettings(), fr::sections::Maps);
    const auto variantsAt = std::find(maps.begin(), maps.end(), &fr::groups::Variants);
    REQUIRE(variantsAt != maps.end());
    REQUIRE(variantsAt + 1 != maps.end());
    CHECK(*(variantsAt + 1) == &fr::groups::Starts);
    CHECK(!fr::SettingGroupIntro(fr::BuiltSettings(), fr::groups::Starts).empty());

    // In the tab's order, together: Even starting locations, Start blended in, Blend start chance.
    CHECK(index("blend_starts") == index("even_starting_locations") + 1);
    CHECK(index("blend_start_chance") == index("blend_starts") + 1);

    // The blend start probe's help names the group it overrides; the spawn probe's names it by its label.
    CHECK(fr::FindSetting("probe_blend_start")->help.find(fr::groups::Starts.name) != std::string_view::npos);
    CHECK(fr::FindSetting("probe_hero_spawn")->help.find(fr::FindSetting("probe_blend_start")->label) !=
          std::string_view::npos);
}

TEST_CASE("settings table: a locked row names a switch of its own group and says so") {
    size_t locked = 0;

    for (const fr::SettingInfo* info : fr::BuiltSettings().rows) {
        CAPTURE(info->key);
        // A note exactly when the row can be locked.
        CHECK(info->lockedBy.empty() == info->lockedNote.empty());

        if (info->lockedBy.empty())
            continue;

        ++locked;
        const fr::SettingInfo* by = fr::FindSetting(info->lockedBy);
        REQUIRE(by != nullptr);
        CHECK(by->type == fr::SettingType::Bool);
        CHECK(ShowsUnder(fr::BuiltSettings(), *by, fr::DisplayGroup(fr::BuiltSettings(), *info)));
        CHECK(by != info);
        // The note names the switch, so it does not rely on the graying alone.
        CHECK(info->lockedNote.find(by->label) != std::string_view::npos);
    }

    CHECK(locked >= 1);
}

TEST_CASE("settings table: a clock row holds whole seconds, and rows that may not both be 0 name each other") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const fr::ModSettings& mod = SettingsOf(e);

        for (const fr::SettingInfo* info : mod.rows) {
            CAPTURE(info->key);

            if (info->clock)
                CHECK(info->type == fr::SettingType::Int);

            if (info->notBothZero.empty())
                continue;

            const fr::SettingInfo* partner = fr::FindSetting(mod, info->notBothZero);
            REQUIRE(partner != nullptr);
            CHECK(partner != info);
            CHECK(partner->notBothZero == info->key);
            CHECK(ShowsUnder(mod, *partner, fr::DisplayGroup(mod, *info)));
            // Nor are their defaults, which a reset writes as they are.
            CHECK_FALSE(fr::NotBothZeroPartnerText(*info, info->def, *partner, partner->def).has_value());
            // Writing 0 here moves a partner at 0 to a value that loads as more than 0.
            const std::optional<std::string> moved = fr::NotBothZeroPartnerText(*info, "0", *partner, "0");
            REQUIRE(moved.has_value());
            CHECK(fr::LoadSettingNumber(*partner, *moved).value > 0.0);
        }
    }
}

TEST_CASE("settings table: every footstep gait has its switch and range rows") {
    for (const fr::FootstepGait& gait : fr::FootstepGaits()) {
        const std::string base = "footsteps_" + std::string(gait.key);
        CAPTURE(base);
        REQUIRE(fr::FindSetting(base) != nullptr);
        REQUIRE(fr::FindSetting(base + "_range") != nullptr);
        CHECK(fr::SettingBoolOr(*fr::FindSetting(base), "") == gait.defaultOn);
        CHECK(fr::SettingNumberOr(*fr::FindSetting(base + "_range"), "") == doctest::Approx(gait.defaultRange));
    }
}

TEST_CASE("settings table: shares and chances are whole percents") {
    // The ini and the menu hold 33 for 33%; fr::RandomizerConfig keeps the fraction (the timed pace, the percent).
    const std::set<std::string_view> percents = {"target_pool_swap_min",
                                                 "target_pool_swap_max",
                                                 "enforcers_share_min",
                                                 "enforcers_share_max",
                                                 "door_locks_share_min",
                                                 "door_locks_share_max",
                                                 "crate_gun_chance",
                                                 "crate_guns_share",
                                                 "weapon_rarity_keep_min",
                                                 "weapon_rarity_keep_max",
                                                 "payout_jackpot_chance",
                                                 "crate_all_tools_chance",
                                                 "crate_merces_chance",
                                                 "footsteps_investigate_chance",
                                                 "backup_guard_chance",
                                                 "blend_start_chance",
                                                 "random_loadout_briefcase_chance",
                                                 "timed_pace_percent"};

    for (const fr::SettingInfo* info : fr::BuiltSettings().rows) {
        CAPTURE(info->key);
        const bool variantChance = info->key.substr(0, 15) == "variant_chance_";

        if (!percents.count(info->key)) {
            // Every other "%" row is a variant chance, already a whole percent.
            CHECK((info->unit != "%" || variantChance));
            continue;
        }

        CHECK(info->type == fr::SettingType::Int);
        CHECK(info->unit == "%");
    }
}

TEST_CASE("settings table: every slider moves in steps over a reasonable span") {
    for (const fr::SettingInfo* const row : AllRows()) {
        const fr::SettingInfo& info = *row;
        if (info.type != fr::SettingType::Int && info.type != fr::SettingType::Number)
            continue;

        CAPTURE(info.key);
        CHECK(info.step > 0);
        CHECK(info.max > info.min);
        // At most 400 steps, so a swipe or the d-pad can reach a value.
        CHECK(fr::SettingStepCount(info) <= 400);
        // max sits on a step.
        CHECK(fr::SettingStepValue(info, fr::SettingStepCount(info)) == doctest::Approx(info.max));

        // The default sits on a step, so the slider can always go back to it.
        const double def = fr::SettingNumberOr(info, info.def);
        CHECK(fr::SettingStepValue(info, fr::SettingStepIndex(info, def)) == doctest::Approx(def));
    }

    const fr::SettingInfo& bonus = *fr::FindSetting("payout_jackpot_bonus");
    CHECK(fr::SettingStepCount(bonus) == 200);
    CHECK(fr::SettingStepIndex(bonus, 5000) == 100);
    CHECK(fr::SettingStepIndex(bonus, 5024) == 100);
    CHECK(fr::SettingStepIndex(bonus, 99999) == 200);
    CHECK(fr::SettingStepIndex(bonus, -3) == 0);
    CHECK(fr::SettingStepValue(bonus, 101) == 5050);

    const fr::SettingInfo& sigma = *fr::FindSetting("dials_sigma");
    CHECK(fr::SettingStepCount(sigma) == 30);
    CHECK(fr::SettingStepValue(sigma, 7) == 0.35);
    CHECK(fr::SettingStepIndex(sigma, 0.35) == 7);

    const fr::SettingInfo& lean = *fr::FindSetting("dials_lean");
    CHECK(fr::SettingStepIndex(lean, -2) == 0);
    CHECK(fr::SettingStepValue(lean, 17) == -0.3);

    const fr::SettingInfo& safe = *fr::FindSetting("loot_amount_safe_min");
    CHECK(fr::SettingStepValue(safe, 0) == 250);
    CHECK(fr::SettingStepIndex(safe, 1500) == 5);
}

TEST_CASE("settings values: percents and fractions") {
    CHECK(fr::PercentToFraction(33) == 0.33);
    CHECK(fr::PercentToFraction(5) == 0.05);
    CHECK(fr::PercentToFraction(0) == 0.0);
    CHECK(fr::PercentToFraction(100) == 1.0);
    CHECK(fr::PercentToFraction(12.5) == 0.125);
    // No float noise: 0.07 * 100 is 7.000000000000001.
    CHECK(fr::FractionToPercent(0.07) == 7.0);
    CHECK(fr::FractionToPercent(0.33) == 33.0);
    CHECK(fr::FractionToPercent(0.125) == 12.5);
    CHECK(fr::PercentText(0.07) == "7%");
    CHECK(fr::PercentText(0.9) == "90%");
    CHECK(fr::PercentText(1.5) == "150%");

    // Every whole percent goes to the fraction and back unchanged.
    for (int percent = 0; percent <= 100; ++percent) {
        CAPTURE(percent);
        CHECK(fr::FractionToPercent(fr::PercentToFraction(percent)) == percent);
        CHECK(fr::FormatSettingNumber(fr::FractionToPercent(fr::PercentToFraction(percent))) ==
              std::to_string(percent));
    }
}

TEST_CASE("settings table: only enabled and full_map_variants need a restart") {
    // Full map variants builds or removes the packages at game start.
    for (const fr::SettingInfo* info : fr::BuiltSettings().rows) {
        CAPTURE(info->key);
        CHECK((info->applies == fr::SettingApplies::Restart) ==
              (info->key == "enabled" || info->key == "full_map_variants"));
    }
}

TEST_CASE("settings table: with the mod off, everything but Now waits for a game restart") {
    using A = fr::SettingApplies;

    for (const A applies : {A::NextLoad, A::Restart, A::NextSyndicate, A::Now})
        CHECK(fr::SettingAppliesWhile(applies, true) == applies);

    CHECK(fr::SettingAppliesWhile(A::NextLoad, false) == A::Restart);
    CHECK(fr::SettingAppliesWhile(A::NextSyndicate, false) == A::Restart);
    CHECK(fr::SettingAppliesWhile(A::Restart, false) == A::Restart);
    CHECK(fr::SettingAppliesWhile(A::Now, false) == A::Now);
}

TEST_CASE("settings table: only the Randomizer and Essentials say a change waits for a safehouse visit") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        CHECK((fr::SettingAppliesText(SettingsOf(e), fr::SettingApplies::NextLoad).find("safehouse") !=
               std::string_view::npos) == !fr::IsSmallEdition(e));
    }
}

TEST_CASE("settings table: Mod enabled heads General, the update settings follow") {
    // General's rows in each edition, in the tab's order: Mod enabled heads it, then the update switches with the
    // channel between them.
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        std::vector<std::string_view> general;

        for (const fr::SettingInfo* info : SettingsOf(e).rows) {
            if (ShowsUnder(SettingsOf(e), *info, fr::groups::General))
                general.push_back(info->key);
        }

        CHECK(general ==
              std::vector<std::string_view> {"enabled", "check_for_updates", "update_channel", "auto_update"});
    }
}

TEST_CASE("settings table: the NPC item label range slider") {
    const fr::SettingInfo* range = fr::FindSetting("npc_item_labels_range");
    REQUIRE(range != nullptr);
    CHECK(range->step == fr::kNpcLabelRangeStep);
    CHECK(range->min == fr::kNpcLabelRangeMin);
    CHECK(range->max == fr::kNpcLabelRangeMax);
    // The slider: 5, 10, ..., 50.
    CHECK(fr::SettingStepCount(*range) == 9);
    CHECK(fr::SettingStepValue(*range, 0) == 5.0);
    CHECK(fr::SettingStepValue(*range, 3) == 20.0);
    CHECK(fr::SettingStepValue(*range, 9) == 50.0);
    CHECK(fr::SettingStepIndex(*range, 20.0) == 3);
    CHECK(fr::SettingStepIndex(*range, 22.0) == 3);
    CHECK(fr::SettingStepIndex(*range, 23.0) == 4);
    // An ini value off the step or out of range: the menu writes, and the mod loads, the same value: the nearest end
    // (5 or 50), then the nearest multiple of 5.
    CHECK(fr::NormalizeSettingNumber(*range, 12.0) == "10");
    CHECK(fr::NormalizeSettingNumber(*range, 13.0) == "15");
    CHECK(fr::NormalizeSettingNumber(*range, 3.0) == "5");
    CHECK(fr::NormalizeSettingNumber(*range, 51.0) == "50");
    CHECK(fr::ClampNpcLabelRange(12.0) == 10.0);
    CHECK(fr::ClampNpcLabelRange(13.0) == 15.0);
    CHECK(fr::ClampNpcLabelRange(47.5) == 50.0);
    CHECK(fr::ClampNpcLabelRange(3.0) == 5.0);
    CHECK(fr::ClampNpcLabelRange(51.0) == 50.0);
    for (int s_Step = 0; s_Step <= fr::SettingStepCount(*range); ++s_Step) {
        const double s_Value = fr::SettingStepValue(*range, s_Step);
        CHECK(fr::ClampNpcLabelRange(s_Value) == s_Value);
    }
}

TEST_CASE("settings table: the Briefcases group follows Loadout; its chance rounds and its checklist parses") {
    const std::vector<const fr::SettingGroup*> gear =
        fr::SettingSectionGroups(fr::BuiltSettings(), fr::sections::WeaponsGear);
    REQUIRE(gear.size() >= 2);
    CHECK(gear[0] == &fr::groups::Loadout);
    CHECK(gear[1] == &fr::groups::Briefcases);

    REQUIRE(fr::FindSetting("random_loadout_briefcase_chance") != nullptr);
    REQUIRE(fr::FindSetting("random_loadout_briefcase_exclude") != nullptr);
    const fr::SettingInfo& chance = *fr::FindSetting("random_loadout_briefcase_chance");
    const fr::SettingInfo& models = *fr::FindSetting("random_loadout_briefcase_exclude");
    CHECK(fr::NormalizeSettingNumber(chance, 37) == "35");
    CHECK(fr::NormalizeSettingNumber(chance, 140) == "100");

    // Nothing is excluded by default: every entry is on.
    CHECK(fr::SettingListIds(fr::BuiltSettings(), models, models.def).empty());
    CHECK(fr::CaseModelIdsOn(fr::SettingListIds(fr::BuiltSettings(), models, models.def)) == fr::AllCaseModelIds());
    // Unknown ids drop out.
    CHECK(fr::SettingListIds(fr::BuiltSettings(), models, "3, 99, x") == std::set<int32_t> {3});
}

TEST_CASE("settings: the random briefcase never-pick list names each model and keeps one unchecked") {
    const fr::SettingInfo& models = *fr::FindSetting("random_loadout_briefcase_exclude");
    const std::vector<fr::SettingListOption> options = fr::SettingListOptions(fr::BuiltSettings(), models);
    CHECK(options.size() == fr::CaseModels().size());
    std::set<std::string> names;
    std::set<int32_t> ids;

    for (const fr::SettingListOption& option : options) {
        CAPTURE(option.name);
        CHECK(!option.name.empty());
        CHECK(names.insert(option.name).second);
        CHECK(ids.insert(option.id).second);
        // Each box round-trips through the ini text.
        CHECK(fr::SettingListIds(fr::BuiltSettings(), models,
                                 fr::SettingListToggle(fr::BuiltSettings(), models, "", option.id, true)) ==
              std::set<int32_t> {option.id});
        // Any one model left unchecked is enough.
        std::set<int32_t> allBut = fr::AllCaseModelIds();
        allBut.erase(option.id);
        CHECK(fr::SettingListLeavesEnough(fr::BuiltSettings(), models, allBut));
    }

    CHECK(ids == fr::AllCaseModelIds());

    // Excluding every entry leaves nothing; ids that name none don't count.
    CHECK(fr::SettingListLeavesEnough(fr::BuiltSettings(), models, {}));
    CHECK_FALSE(fr::SettingListLeavesEnough(fr::BuiltSettings(), models, ids));
    std::set<int32_t> withUnknown = ids;
    withUnknown.insert({0, 28});
    CHECK_FALSE(fr::SettingListLeavesEnough(fr::BuiltSettings(), models, withUnknown));
    CHECK(fr::SettingListToggle(fr::BuiltSettings(), models, "3, 14", 14, false) == "3");
    CHECK(fr::SettingListToggle(fr::BuiltSettings(), models, "3", 14, true) == "3, 14");

    // Its locked box has its own words; the other lists keep theirs.
    for (const std::string_view key :
         {"client_reqs_exclude", "prestige_exclude", "showdown_prestige_exclude", "dials_off", "sensor_dials_off"}) {
        CAPTURE(key);
        const fr::SettingInfo& info = *fr::FindSetting(key);
        CHECK(fr::SettingListLockedTip(fr::BuiltSettings(), info) !=
              fr::SettingListLockedTip(fr::BuiltSettings(), models));
        CHECK(fr::SettingListLockedFooter(fr::BuiltSettings(), info) !=
              fr::SettingListLockedFooter(fr::BuiltSettings(), models));
    }
}

TEST_CASE("settings values: booleans") {
    for (const char* yes : {"true", "TRUE", " 1 ", "yes", "on", "y"})
        CHECK(fr::ParseSettingBool(yes) == true);

    for (const char* no : {"false", "0", "No", "off", "n"})
        CHECK(fr::ParseSettingBool(no) == false);

    CHECK_FALSE(fr::ParseSettingBool("maybe").has_value());
    CHECK_FALSE(fr::ParseSettingBool("").has_value());

    const fr::SettingInfo& dials = *fr::FindSetting("dials");
    CHECK(fr::SameSettingValue(dials, "true", "1"));
    CHECK_FALSE(fr::SameSettingValue(dials, "true", "false"));
    CHECK_FALSE(fr::SameSettingValue(dials, "junk", "junk"));                    // unparsable is never "the same value"
    CHECK(fr::SettingBoolOr(dials, "junk") == *fr::ParseSettingBool(dials.def)); // the default
}

TEST_CASE("settings values: numbers") {
    CHECK(fr::ParseSettingNumber(" 0.35 ") == doctest::Approx(0.35));
    CHECK(fr::ParseSettingNumber("+2") == doctest::Approx(2.0));
    CHECK_FALSE(fr::ParseSettingNumber("1.5x").has_value());
    CHECK_FALSE(fr::ParseSettingNumber("nan").has_value());
    CHECK_FALSE(fr::ParseSettingNumber("").has_value());
    CHECK(fr::ParseSettingInt("+5") == 5);
    CHECK(fr::ParseSettingInt("25.0") == 25);
    CHECK(fr::ParseSettingInt(" 24.6 ") == 25);
    CHECK(fr::ParseSettingInt("-3") == -3);
    CHECK_FALSE(fr::ParseSettingInt("5x").has_value());
    CHECK_FALSE(fr::ParseSettingInt("1e12").has_value());
    CHECK(fr::FormatSettingNumber(0.35) == "0.35");
    CHECK(fr::FormatSettingNumber(5000.0) == "5000");
    CHECK(fr::FormatSettingNumber(-0.0) == "0");

    const fr::SettingInfo& sigma = *fr::FindSetting("dials_sigma");
    CHECK(fr::SameSettingValue(sigma, "0.350000", "0.35"));
    CHECK_FALSE(fr::SameSettingValue(sigma, "0.36", "0.35"));
    CHECK(fr::IsDefaultSetting(sigma, "0.700000"));
    CHECK(fr::SettingNumberOr(sigma, "bad") == doctest::Approx(*fr::ParseSettingNumber(sigma.def)));

    // Clamped to the row's range and snapped to its step.
    CHECK(fr::NormalizeSettingNumber(sigma, 0.3549) == "0.35");
    CHECK(fr::NormalizeSettingNumber(sigma, 9.0) == "1.5");
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("payout_jackpot_bonus"), 5023.0) == "5000");
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("lockpick_nails"), 7.6) == "8");
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("lockpick_nails"), 0.0) == "1");
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("lockpick_nails"), 99.0) == "20");
    CHECK(fr::FindSetting("lockpick_free_time_factor") == nullptr);
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("dials_lean"), -0.30000000000000004) == "-0.3");
}

TEST_CASE("settings values: seconds as m:ss") {
    CHECK(fr::FormatClock(0) == "0:00");
    CHECK(fr::FormatClock(5) == "0:05");
    CHECK(fr::FormatClock(59) == "0:59");
    CHECK(fr::FormatClock(60) == "1:00");
    CHECK(fr::FormatClock(150) == "2:30");
    CHECK(fr::FormatClock(600) == "10:00");
    CHECK(fr::FormatClock(3661) == "61:01");
    // One sign, in front.
    CHECK(fr::FormatClock(-12) == "-0:12");
    CHECK(fr::FormatClock(-90) == "-1:30");
    CHECK(fr::FormatClock(INT32_MIN) == "-35791394:08");
}

TEST_CASE("settings values: a number row's text as the menu shows it") {
    fr::SettingInfo row = kFirstTime;
    CHECK(fr::SettingNumberLabel(row, "150") == "2:30");
    CHECK(fr::SettingNumberLabel(row, "0") == "0:00");
    CHECK(fr::SettingNumberLabel(row, "junk") == "junk");
    // What the menu writes to the ini stays in seconds.
    CHECK(fr::NormalizeSettingNumber(row, fr::SettingStepValue(row, 10)) == "150");

    row.clock = false;
    CHECK(fr::SettingNumberLabel(row, "150") == "150");
    row.unit = "s";
    CHECK(fr::SettingNumberLabel(row, "150") == "150 s");
}

TEST_CASE("settings values: of two rows that may not both be 0, the one not written goes to its step") {
    CHECK(fr::NotBothZeroPartnerText(kFirstTime, "0", kSecondTime, "0") == "15");
    CHECK(fr::NotBothZeroPartnerText(kSecondTime, "0", kFirstTime, "0") == "15");

    // Either above 0: the partner stays.
    CHECK_FALSE(fr::NotBothZeroPartnerText(kFirstTime, "0", kSecondTime, "15").has_value());
    CHECK_FALSE(fr::NotBothZeroPartnerText(kFirstTime, "15", kSecondTime, "0").has_value());

    // By the value the config load reads: hand-written text clamped or rounded to 0 is 0, junk is the default (120).
    CHECK(fr::NotBothZeroPartnerText(kFirstTime, "0", kSecondTime, "-30") == "15");
    CHECK(fr::NotBothZeroPartnerText(kFirstTime, "0", kSecondTime, "0.2") == "15");
    CHECK_FALSE(fr::NotBothZeroPartnerText(kFirstTime, "0", kSecondTime, "junk").has_value());
}

TEST_CASE("settings values: a loaded number is within its row's range") {
    using Fix = fr::SettingNumberFix;

    for (const fr::SettingInfo* const row : AllRows()) {
        const fr::SettingInfo& info = *row;
        if (info.type != fr::SettingType::Int && info.type != fr::SettingType::Number)
            continue;

        CAPTURE(info.key);

        // Beyond either end, by a little and by more than an int holds: that end, whose saved text loads as it is.
        for (const double beyond : {0.25, 1e12}) {
            const fr::LoadedSettingNumber low = fr::LoadSettingNumber(info, fr::FormatSettingNumber(info.min - beyond));
            CHECK(low.value == info.min);
            CHECK(low.fix == Fix::Clamped);
            CHECK(fr::LoadSettingNumber(info, fr::FormatSettingNumber(low.value)).fix == Fix::None);

            const fr::LoadedSettingNumber high =
                fr::LoadSettingNumber(info, fr::FormatSettingNumber(info.max + beyond));
            CHECK(high.value == info.max);
            CHECK(high.fix == Fix::Clamped);
            CHECK(fr::LoadSettingNumber(info, fr::FormatSettingNumber(high.value)).fix == Fix::None);
        }

        CHECK(fr::LoadSettingNumber(info, fr::FormatSettingNumber(info.min)).fix == Fix::None);
        CHECK(fr::LoadSettingNumber(info, fr::FormatSettingNumber(info.max)).fix == Fix::None);
        CHECK(fr::LoadSettingNumber(info, info.def).fix == Fix::None);

        for (const char* text : {"", "lots", "nan", "inf", "1,5", "5 ; nails", "1e999"}) {
            CAPTURE(text);
            const fr::LoadedSettingNumber loaded = fr::LoadSettingNumber(info, text);
            CHECK(fr::SameSettingValue(info, fr::FormatSettingNumber(loaded.value), info.def));
            CHECK(loaded.fix == Fix::NotANumber);
        }
    }
}

TEST_CASE("settings values: a number in range loads as written, off its step or oddly spelled") {
    using Fix = fr::SettingNumberFix;
    const fr::SettingInfo& share = *fr::FindSetting("door_locks_share_min"); // 5% steps
    CHECK(fr::LoadSettingNumber(share, "33").value == 33.0);
    CHECK(fr::LoadSettingNumber(share, "33").fix == Fix::None);

    const fr::SettingInfo& nails = *fr::FindSetting("lockpick_nails"); // whole numbers, 1 to 20
    CHECK(fr::LoadSettingNumber(nails, "+5").value == 5.0);
    CHECK(fr::LoadSettingNumber(nails, "+5").fix == Fix::None);
    CHECK(fr::LoadSettingNumber(nails, "7.6").value == 7.6);
    CHECK(fr::LoadSettingNumber(nails, "7.6").fix == Fix::None);
    // Outside the range, though it would round to its end.
    CHECK(fr::LoadSettingNumber(nails, "20.4").value == 20.0);
    CHECK(fr::LoadSettingNumber(nails, "20.4").fix == Fix::Clamped);

    const fr::SettingInfo& range = *fr::FindSetting("npc_item_labels_range");
    CHECK(fr::LoadSettingNumber(range, "25.0").value == 25.0);
    CHECK(fr::LoadSettingNumber(range, "25.0").fix == Fix::None);
}

TEST_CASE("settings values: choices and lists") {
    const fr::SettingInfo& grant = *fr::FindSetting("lockpick_grant");
    CHECK(fr::SettingChoiceIndex(grant, " NAILS ") == 1);
    CHECK(fr::SettingChoiceIndex(grant, "both") == -1);
    // The removed slow lockpick is no choice anymore.
    CHECK(fr::SettingChoiceIndex(grant, "slow_lockpick") == -1);
    CHECK(fr::SameSettingValue(grant, "Nails", "nails"));

    const fr::SettingInfo& force = *fr::FindSetting("variant_force");
    CHECK(fr::SettingChoices(force).front().empty()); // the seeded pick
    CHECK(fr::SettingChoiceIndex(force, "") == 0);
    CHECK(fr::IsDefaultSetting(force, ""));

    // The menu names the options; the ini keeps the ids.
    for (const std::string_view choice : fr::SettingChoices(force))
        CHECK(fr::SettingChoiceLabel(fr::BuiltSettings(), force, choice) != choice); // every option has a plain name

    const fr::SettingInfo& exclude = *fr::FindSetting("client_reqs_exclude");
    CHECK(fr::IsDefaultSetting(exclude, "72,18, 3,4"));
    CHECK(fr::IsDefaultSetting(exclude, "03,4,,18 ,072"));
    CHECK_FALSE(fr::IsDefaultSetting(exclude, "3,18"));
    CHECK_FALSE(fr::IsDefaultSetting(exclude, ""));

    const fr::SettingInfo& off = *fr::FindSetting("dials_off");
    CHECK(fr::IsDefaultSetting(off, " "));
    CHECK(fr::SameSettingValue(off, "EDP_A, EDP_B", "EDP_B,EDP_A"));
    CHECK_FALSE(fr::SameSettingValue(off, "EDP_A", "edp_a")); // names are case-sensitive
}

TEST_CASE("settings values: never-pick checklists") {
    const fr::SettingInfo& reqs = *fr::FindSetting("client_reqs_exclude");
    const fr::SettingInfo& prestige = *fr::FindSetting("prestige_exclude");
    const fr::SettingInfo& showdown = *fr::FindSetting("showdown_prestige_exclude");

    // Every option has a plain name; the defaults are among them.
    for (const fr::SettingInfo* info : {&reqs, &prestige, &showdown}) {
        CAPTURE(info->key);
        const std::vector<fr::SettingListOption> options = fr::SettingListOptions(fr::BuiltSettings(), *info);
        REQUIRE(!options.empty());
        std::set<int32_t> listed;

        for (const fr::SettingListOption& option : options) {
            CHECK(!option.name.empty());
            CHECK(listed.insert(option.id).second);
        }

        for (const int32_t id : fr::SettingListIds(fr::BuiltSettings(), *info, info->def))
            CHECK(listed.contains(id));

        CHECK(fr::SettingListLeavesEnough(fr::BuiltSettings(), *info,
                                          fr::SettingListIds(fr::BuiltSettings(), *info, info->def)));
        CHECK_FALSE(fr::SettingListLeavesEnough(fr::BuiltSettings(), *info, listed));
    }

    // 126 can be checked while prestige_exclude leaves a Silent Assassin or Timed objective for showdown card A.
    CHECK(fr::SettingListLeavesEnough(fr::BuiltSettings(), showdown, {126}));
    const std::set<int32_t> allCardA {101, 115, 116, 117, 118, 119, 120};
    CHECK(fr::SettingListLeavesEnough(fr::BuiltSettings(), showdown, {126}, &fr::DefaultPrestigeExclude()));
    const std::set<int32_t> allButOne {101, 115, 116, 117, 118, 119};
    CHECK(fr::SettingListLeavesEnough(fr::BuiltSettings(), showdown, {126}, &allButOne));
    CHECK_FALSE(fr::SettingListLeavesEnough(fr::BuiltSettings(), showdown, {126}, &allCardA));
    CHECK(fr::SettingListLeavesEnough(fr::BuiltSettings(), showdown, {}, &allCardA));
    CHECK(fr::SettingListMustClear(fr::BuiltSettings(), showdown, {126}, &allCardA));
    CHECK_FALSE(fr::SettingListMustClear(fr::BuiltSettings(), showdown, {126}, &allButOne));

    CHECK(fr::SettingListOptions(fr::BuiltSettings(), *fr::FindSetting("dials")).empty());

    // A tick adds the id, an untick removes it; the ini keeps comma-separated ids.
    CHECK(fr::SettingListToggle(fr::BuiltSettings(), reqs, "3,4,18", 7, true) == "3, 4, 7, 18");
    CHECK(fr::SettingListToggle(fr::BuiltSettings(), reqs, "3, 4, 18", 4, false) == "3, 18");
    CHECK(fr::SettingListToggle(fr::BuiltSettings(), prestige, "", 115, true) == "115");
    CHECK(fr::SettingListToggle(fr::BuiltSettings(), prestige, "115", 115, false).empty());
    CHECK(fr::IsDefaultSetting(reqs, fr::SettingListToggle(fr::BuiltSettings(), reqs, "3,18,72", 4, true)));
}

TEST_CASE("settings: the never-changed lists are checklists that keep names in the ini") {
    const fr::SettingInfo& off = *fr::FindSetting("dials_off");
    const fr::SettingInfo& senses = *fr::FindSetting("sensor_dials_off");

    for (const fr::SettingInfo* info : {&off, &senses}) {
        CAPTURE(info->key);
        const std::vector<fr::SettingListOption> options = fr::SettingListOptions(fr::BuiltSettings(), *info);
        REQUIRE(!options.empty());
        std::set<int32_t> ids;

        for (const fr::SettingListOption& option : options) {
            CHECK(!option.name.empty());
            CHECK(ids.insert(option.id).second);
            // Each box round-trips through the ini text.
            const std::string text = fr::SettingListToggle(fr::BuiltSettings(), *info, "", option.id, true);
            CHECK(fr::SettingListIds(fr::BuiltSettings(), *info, text) == std::set<int32_t> {option.id});
        }

        // Nothing checked by default; any number may be checked.
        CHECK(fr::SettingListIds(fr::BuiltSettings(), *info, info->def).empty());
        CHECK(fr::SettingListLeavesEnough(fr::BuiltSettings(), *info, ids));
    }

    // The ini keeps the names the mod reads (fr::ParseOffList, fr::ParseSensorOffList).
    const int32_t hp = *fr::ParamFromName("EDP_PlayerHitPointsMax");
    CHECK(fr::SettingListToggle(fr::BuiltSettings(), off, "", hp, true) == "EDP_PlayerHitPointsMax");
    CHECK(fr::SettingListIds(fr::BuiltSettings(), off, "EDP_PlayerHitPointsMax, nonsense") == std::set<int32_t> {hp});
    const std::set<int32_t> cone = fr::SettingListIds(fr::BuiltSettings(), senses, "cone_combat");
    REQUIRE(cone.size() == 1);
    CHECK(fr::SettingListToggle(fr::BuiltSettings(), senses, "cone_combat", *cone.begin(), false).empty());
}

TEST_CASE("settings: checklist options sort by name ignoring case, ties by id") {
    std::vector<fr::SettingListOption> options {
        {7, "beta"}, {3, "Alpha"}, {9, "alpha"}, {1, "Gamma"}, {2, "ALPHA"}, {5, "Alp"}, {4, "delta"},
    };
    fr::SortSettingListOptions(options);

    std::vector<int32_t> ids;

    for (const fr::SettingListOption& option : options)
        ids.push_back(option.id);

    CHECK(ids == std::vector<int32_t> {5, 2, 3, 9, 7, 4, 1});

    // The same however they start.
    std::vector<fr::SettingListOption> reversed(options.rbegin(), options.rend());
    fr::SortSettingListOptions(reversed);
    std::vector<int32_t> again;

    for (const fr::SettingListOption& option : reversed)
        again.push_back(option.id);

    CHECK(again == ids);

    // Every checklist the menu draws comes sorted.
    for (const std::string_view key : {"client_reqs_exclude", "prestige_exclude", "showdown_prestige_exclude",
                                       "dials_off", "sensor_dials_off", "random_loadout_briefcase_exclude"}) {
        CAPTURE(key);
        const fr::SettingInfo* info = fr::FindSetting(key);
        REQUIRE(info != nullptr);
        const std::vector<fr::SettingListOption> listed = fr::SettingListOptions(fr::BuiltSettings(), *info);
        REQUIRE(listed.size() > 1);

        for (size_t i = 1; i < listed.size(); ++i) {
            CAPTURE(listed[i - 1].name);
            CAPTURE(listed[i].name);
            CHECK_FALSE(fr::LessNoCase(listed[i].name, listed[i - 1].name));
        }
    }
}

TEST_CASE("settings table: every checkbox list is A-Z by label") {
    // The menu draws a group's rows in the mod's order, a row under its switch (when the switch is in the same group)
    // indented beneath it. The checkboxes at one level (the same switch, or none) form a list wherever no other
    // row (a slider, a choice, a checklist) stands between them; each such list goes A-Z by its full label, case
    // ignored ("AI ..." before "blend ..."). The rows other than checkboxes keep their places, as does a section's
    // first row when it is a switch others hang under (Random loadout, Map variants, Random AI difficulty, Shuffle
    // common objectives): it heads its section. The checklists' own options
    // (Never pick, Values never changed, ...) are checked above. Each edition's tab is checked as it draws it: by
    // display group, with the edition's labels.
    //
    // The exceptions: rows pinned last in their list. The user wants Fix Arrange Meeting after the shuffle
    // switches in the Randomizer's Prestige objectives, so it must be the last checkbox of its list; the rows before
    // it still go A-Z. The others have no shuffle switches, so they pin nothing last. Likewise one row is pinned first
    // in all: the user wants Mod enabled at the very top of General, above the update switches, so it stands apart
    // from the list after it (like a head row).
    static constexpr std::array<std::string_view, 1> pinnedFirst {"enabled"};
    // Guards investigate footsteps (with its chance) comes before the movements, so it stands apart from the
    // alphabetical list after it, like a head row; the position itself is pinned by the order tests.
    static constexpr std::array<std::string_view, 1> headRows {"footsteps_investigate"};

    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const std::vector<std::string_view> pinnedLast = e == fr::Edition::Randomizer
                                                             ? std::vector<std::string_view> {"arrange_meeting_fix"}
                                                             : std::vector<std::string_view> {};
        size_t pinnedFirstSeen = 0;
        const auto pinned = [&pinnedLast](const fr::SettingInfo& info) {
            return std::find(pinnedLast.begin(), pinnedLast.end(), info.key) != pinnedLast.end();
        };
        size_t pinnedSeen = 0;
        const auto& table = SettingsOf(e).rows;
        std::set<const fr::SettingSection*> sectionsSeen;
        std::set<std::string_view> heads;
        const auto labelOf = [e](const fr::SettingInfo* info) { return fr::SettingLabel(SettingsOf(e), *info); };

        for (const fr::SettingInfo* info : table) {
            if (sectionsSeen.insert(SettingSectionOf(SettingsOf(e), fr::DisplayGroup(SettingsOf(e), *info))).second)
                heads.insert(info->key);
        }

        // The switch a row is drawn under in its group, or empty.
        const auto levelOf = [e](const fr::SettingInfo& info) -> std::string_view {
            const std::string_view key = fr::SettingParent(SettingsOf(e), info);
            const fr::SettingInfo* parent = key.empty() ? nullptr : fr::FindSetting(SettingsOf(e), key);
            return parent && ShowsUnder(SettingsOf(e), *parent, fr::DisplayGroup(SettingsOf(e), info))
                       ? key
                       : std::string_view {};
        };
        const auto leads = [&](const fr::SettingInfo& info) {
            if (!fr::SettingIsCheckbox(info) || !heads.contains(info.key))
                return false;

            return std::any_of(table.begin(), table.end(),
                               [&](const fr::SettingInfo* other) { return levelOf(*other) == info.key; });
        };

        size_t lists = 0;

        std::vector<const fr::SettingGroup*> groups;

        for (const fr::SettingSectionLayout& section : SettingsOf(e).sections)
            groups.insert(groups.end(), section.groups.begin(), section.groups.end());

        for (const fr::SettingGroup* group : groups) {
            std::vector<std::string_view> levels;

            for (const fr::SettingInfo* info : table) {
                if (ShowsUnder(SettingsOf(e), *info, *group) &&
                    std::find(levels.begin(), levels.end(), levelOf(*info)) == levels.end())
                    levels.push_back(levelOf(*info));
            }

            for (const std::string_view level : levels) {
                std::vector<const fr::SettingInfo*> run;

                const auto check = [&] {
                    lists += run.size() > 1;

                    for (size_t i = 1; i < run.size(); ++i) {
                        CAPTURE(group->name);
                        CAPTURE(labelOf(run[i - 1]));
                        CAPTURE(labelOf(run[i]));
                        // A pinned row ends its list; the rows before it are not compared with it.
                        CHECK_FALSE(pinned(*run[i - 1]));

                        if (!pinned(*run[i]))
                            CHECK_FALSE(fr::LessNoCase(labelOf(run[i]), labelOf(run[i - 1])));
                    }

                    for (const fr::SettingInfo* row : run)
                        pinnedSeen += pinned(*row) && run.size() > 1;

                    run.clear();
                };

                for (const fr::SettingInfo* info : table) {
                    if (!ShowsUnder(SettingsOf(e), *info, *group) || levelOf(*info) != level)
                        continue;

                    const bool first =
                        std::find(pinnedFirst.begin(), pinnedFirst.end(), info->key) != pinnedFirst.end();

                    // It must be the very first row of its group.
                    if (first) {
                        CHECK(levels.front().empty());
                        CHECK(run.empty());
                        ++pinnedFirstSeen;
                    }

                    const bool head = std::find(headRows.begin(), headRows.end(), info->key) != headRows.end();

                    if (fr::SettingIsCheckbox(*info) && !leads(*info) && !first && !head)
                        run.push_back(info);
                    else
                        check();
                }

                check();
            }
        }

        // The lists are found: Logs, Free items, Footsteps, ... in the Randomizer; Free items, Weapons, Missions &
        // Objectives, Safehouse and Logs in Essentials; Where it works in the small editions that have it (a
        // broken walk would pass vacuously). Personalized Timers has no list of checkboxes.
        CHECK(lists >= (e == fr::Edition::Randomizer    ? 10u
                        : e == fr::Edition::Essentials  ? 5u
                        : fr::WorksOutsideFreelancer(e) ? 1u
                                                        : 0u));
        // Every pinned row exists and ends a real list (a stale or misplaced pin fails here).
        CHECK(pinnedSeen == pinnedLast.size());
        CHECK(pinnedFirstSeen == pinnedFirst.size());

        // The Logs group is one list: every row a checkbox. So is Testing tools where it holds more than one.
        const auto checkSortedSwitches = [&](const fr::SettingGroup& group) {
            std::vector<std::string_view> labels;

            for (const fr::SettingInfo* info : table) {
                if (ShowsUnder(SettingsOf(e), *info, group)) {
                    CHECK(info->type == fr::SettingType::Bool);
                    labels.push_back(labelOf(info));
                }
            }

            REQUIRE(!labels.empty());
            CHECK(std::is_sorted(labels.begin(), labels.end(),
                                 [](std::string_view a, std::string_view b) { return fr::LessNoCase(a, b); }));
            return labels.size();
        };
        const size_t logs = checkSortedSwitches(fr::groups::Logs);

        // The small editions have no testing tools.
        if (fr::IsSmallEdition(e)) {
            if (fr::WorksOutsideFreelancer(e))
                CHECK(checkSortedSwitches(fr::groups::Places) > 1);

            continue;
        }

        CHECK(logs > 1);
        const size_t testing = checkSortedSwitches(fr::groups::Testing);

        if (e == fr::Edition::Randomizer)
            CHECK(testing > 1);
    }
}

TEST_CASE("settings table: the Randomizer lists every row but the places and Essentials' own, once") {
    const std::vector<const fr::SettingInfo*>& table = SettingsOf(fr::Edition::Randomizer).rows;
    const std::set<std::string_view> leftOut {"where_campaign", "where_escalations", "where_freelancer", "gear_slots"};

    // It lists the keys of a group it shares with other owners by hand: one left out, listed twice or misspelled fails
    // here.
    for (const fr::SettingInfo* const row : AllRows()) {
        CAPTURE(row->key);
        CHECK(std::count(table.begin(), table.end(), row) == (leftOut.contains(row->key) ? 0 : 1));
    }

    CHECK(table.size() + leftOut.size() == AllRows().size());

    // Its own rows are under the groups they name.
    for (const fr::SettingInfo& info : fr::RandomizerRows()) {
        CAPTURE(info.key);
        CHECK(ShowsUnder(SettingsOf(fr::Edition::Randomizer), info, *info.group));
    }

    // The built mod (the Randomizer in the host tests) is the one FindSetting uses without a mod.
    CHECK(fr::FindSetting("dials") == fr::FindSetting(SettingsOf(fr::Edition::Randomizer), "dials"));
}

TEST_CASE("settings table: Backup Investigations' rows, in the order its tab shows them") {
    CHECK(KeysOf(fr::Edition::Backup) ==
          std::vector<std::string_view> {"enabled", "check_for_updates", "update_channel", "auto_update",
                                         "where_campaign", "where_escalations", "where_freelancer",
                                         "backup_guard_chance", "backup_guard_delay_min", "backup_guard_delay_max",
                                         "backup_guard_notice", "log_missions"});
}

TEST_CASE("settings table: Loud Footsteps' rows, in the order its tab shows them") {
    // Guards investigate footsteps first, its chance right under it; then the movement checkboxes A-Z by label
    // ("Crouch running heard", ..., "Slow crouch walking heard", ...), each with its range right under it.
    CHECK(KeysOf(fr::Edition::Footsteps) == std::vector<std::string_view> {"enabled",
                                                                           "check_for_updates",
                                                                           "update_channel",
                                                                           "auto_update",
                                                                           "where_campaign",
                                                                           "where_escalations",
                                                                           "where_freelancer",
                                                                           "footsteps_investigate",
                                                                           "footsteps_investigate_chance",
                                                                           "footsteps_crouch_run",
                                                                           "footsteps_crouch_run_range",
                                                                           "footsteps_crouch_walk",
                                                                           "footsteps_crouch_walk_range",
                                                                           "footsteps_run",
                                                                           "footsteps_run_range",
                                                                           "footsteps_crouch_walk_slow",
                                                                           "footsteps_crouch_walk_slow_range",
                                                                           "footsteps_walk_slow",
                                                                           "footsteps_walk_slow_range",
                                                                           "footsteps_walk",
                                                                           "footsteps_walk_range",
                                                                           "log_ai_difficulty",
                                                                           "log_missions"});
}

TEST_CASE("settings table: Personalized Timers' rows, in the order its tab shows them") {
    CHECK(KeysOf(fr::Edition::Timers) ==
          std::vector<std::string_view> {"enabled", "check_for_updates", "update_channel", "auto_update",
                                         "timed_trial_base", "timed_trial_per_target", "timed_get_disguises",
                                         "timed_hide_and_seek", "timed_silent_takedown", "timed_pacify_suspects",
                                         "timed_pace", "timed_pace_percent", "log_missions"});
}

TEST_CASE("settings table: the small editions draw a range or chance under a switch they have") {
    // The switch each row hangs under in the edition; empty for a row on its own.
    const auto drawnUnder = [](fr::Edition e, std::string_view key) -> std::string_view {
        const fr::SettingInfo* info = fr::FindSetting(SettingsOf(e), key);
        REQUIRE(info != nullptr);
        const fr::SettingInfo* parent = fr::FindSetting(SettingsOf(e), fr::SettingParent(SettingsOf(e), *info));
        return parent ? parent->key : std::string_view {};
    };

    // Loud Footsteps: a range under its own movement. The Randomizer keeps every range under Guards hear footsteps.
    for (const fr::FootstepGait& gait : fr::FootstepGaits()) {
        const std::string movement = "footsteps_" + std::string(gait.key);
        CAPTURE(movement);
        CHECK(drawnUnder(fr::Edition::Footsteps, movement).empty());
        CHECK(drawnUnder(fr::Edition::Footsteps, movement + "_range") == movement);
        CHECK(IndexIn(fr::Edition::Footsteps, movement + "_range") == IndexIn(fr::Edition::Footsteps, movement) + 1);
        CHECK(drawnUnder(fr::Edition::Randomizer, movement + "_range") == "footsteps");
    }

    CHECK(drawnUnder(fr::Edition::Footsteps, "footsteps_investigate_chance") == "footsteps_investigate");
    CHECK(drawnUnder(fr::Edition::Footsteps, "footsteps_investigate").empty());

    // Backup Investigations: no row is under a switch, since its feature's switch isn't there.
    for (const fr::SettingInfo* info : SettingsOf(fr::Edition::Backup).rows) {
        if (!ShowsUnder(SettingsOf(fr::Edition::Backup), *info, fr::groups::Backup))
            continue;

        CAPTURE(info->key);
        CHECK(drawnUnder(fr::Edition::Backup, info->key).empty());
        CHECK(drawnUnder(fr::Edition::Randomizer, info->key) == "backup_guard");
    }
}

TEST_CASE("settings table: Essentials' rows, in the order its tab shows them") {
    CHECK(KeysOf(fr::Edition::Essentials) == std::vector<std::string_view> {"enabled",
                                                                            "check_for_updates",
                                                                            "update_channel",
                                                                            "auto_update",
                                                                            "grant_coin",
                                                                            "grant_fish",
                                                                            "grant_lethal_poison",
                                                                            "grant_makeshift_explosive",
                                                                            "lockpick_grant",
                                                                            "lockpick_nails",
                                                                            "npc_item_labels",
                                                                            "npc_item_labels_range",
                                                                            "npc_item_labels_keys",
                                                                            "pickup_notice",
                                                                            "holster_long_melee",
                                                                            "concealable_mace",
                                                                            "long_melee_briefcase",
                                                                            "legal_sniper_rifles",
                                                                            "new_york_toilet_fix",
                                                                            "arrange_meeting_fix",
                                                                            "suspect_look_marks",
                                                                            "sick_spot_kills",
                                                                            "sick_spot_kill_boost",
                                                                            "waive_death_penalty",
                                                                            "supplier_small_zone",
                                                                            "safehouse_coin",
                                                                            "supply_crate_coin",
                                                                            "fishing_script",
                                                                            "put_gear_away",
                                                                            "gear_slots",
                                                                            "log_prestige_cards",
                                                                            "log_money",
                                                                            "log_ai_difficulty",
                                                                            "log_weapons",
                                                                            "log_missions",
                                                                            "log_loadout",
                                                                            "log_safehouse",
                                                                            "log_supplier_crates",
                                                                            "probe_npc_item_labels_all"});
}

TEST_CASE("settings table: the small editions' sections") {
    namespace G = fr::groups;
    using Groups = std::vector<const fr::SettingGroup*>;

    const auto drawn = [](fr::Edition e) {
        Groups groups;

        for (const fr::SettingSectionLayout& section : SettingsOf(e).sections) {
            for (const fr::SettingGroup* group : fr::SettingSectionGroups(SettingsOf(e), *section.section)) {
                CHECK(fr::SettingGroupIsSection(SettingsOf(e), *group));
                groups.push_back(group);
            }
        }

        return groups;
    };

    CHECK(drawn(fr::Edition::Backup) == Groups {&G::General, &G::Places, &G::Backup, &G::Logs});
    CHECK(drawn(fr::Edition::Footsteps) == Groups {&G::General, &G::Places, &G::Footsteps, &G::Logs});
    CHECK(drawn(fr::Edition::Timers) == Groups {&G::General, &G::TimedObjectives, &G::Logs});

    // The editions that run in Freelancer alone never show the places.
    for (const fr::Edition e : kEditions) {
        if (fr::WorksOutsideFreelancer(e))
            continue;

        CAPTURE(e);
        CHECK(SettingSectionOf(SettingsOf(e), G::Places) == nullptr);
        CHECK(fr::SettingSectionGroups(SettingsOf(e), fr::sections::Places).empty());
    }
}

TEST_CASE("settings table: the small editions' words don't name what they lack") {
    // Loud Footsteps has no per-mission variation and no AI difficulty; Backup Investigations none of either.
    for (const fr::Edition e : {fr::Edition::Backup, fr::Edition::Footsteps}) {
        CAPTURE(e);

        for (const fr::SettingInfo* info : SettingsOf(e).rows) {
            CAPTURE(info->key);

            for (const std::string_view word : {"random", "AI difficulty", "emetic", "poison", "syndicate seed",
                                                "loadout", "prestige", "Randomizer"}) {
                CAPTURE(word);
                CHECK(fr::SettingLabel(SettingsOf(e), *info).find(word) == std::string_view::npos);
                CHECK(fr::SettingHelp(SettingsOf(e), *info).find(word) == std::string_view::npos);
            }
        }
    }

    // Personalized Timers' update card never shows in the safehouse, and it has no random limits.
    for (const fr::SettingInfo* info : SettingsOf(fr::Edition::Timers).rows) {
        CAPTURE(info->key);

        for (const std::string_view word : {"safehouse", "random", "Randomizer"}) {
            CAPTURE(word);
            CHECK(fr::SettingLabel(SettingsOf(fr::Edition::Timers), *info).find(word) == std::string_view::npos);
            CHECK(fr::SettingHelp(SettingsOf(fr::Edition::Timers), *info).find(word) == std::string_view::npos);
        }
    }

    // One row, three names: each mod's own words for it.
    const fr::SettingInfo* log = fr::FindSetting("log_ai_difficulty");
    REQUIRE(log != nullptr);
    CHECK(fr::SettingLabel(SettingsOf(fr::Edition::Footsteps), *log) == "Log: footsteps");
    CHECK(fr::SettingLabel(SettingsOf(fr::Edition::Essentials), *log) == "Log: emetic poison spots");
    CHECK(fr::SettingLabel(SettingsOf(fr::Edition::Randomizer), *log) == "Log: AI difficulty rolls");
    // A row that neither mod has words of its own for reads the same in both.
    const fr::SettingInfo* missions = fr::FindSetting("log_missions");
    REQUIRE(missions != nullptr);
    CHECK(fr::SettingLabel(SettingsOf(fr::Edition::Backup), *missions) ==
          fr::SettingLabel(SettingsOf(fr::Edition::Essentials), *missions));
    CHECK(fr::SettingHelp(SettingsOf(fr::Edition::Backup), *missions) ==
          fr::SettingHelp(SettingsOf(fr::Edition::Essentials), *missions));
}

TEST_CASE("settings table: each owner's rows are the same rows in every mod that has its features, and in no other") {
    using E = fr::Edition;

    struct Owner {
        std::string_view name;
        std::span<const fr::SettingInfo> rows;
        std::set<E> mods;
    };

    const std::vector<Owner> owners {
        {"core", fr::CoreRows(), {E::Randomizer, E::Essentials, E::Backup, E::Footsteps, E::Timers}},
        {"AI log", fr::AiLogRows(), {E::Randomizer, E::Essentials, E::Footsteps}},
        {"places", fr::PlaceRows(), {E::Backup, E::Footsteps}},
        {"quality of life", fr::QolRows(), {E::Randomizer, E::Essentials}},
        {"timed objectives", fr::TimedRows(), {E::Randomizer, E::Timers}},
        {"backup", fr::BackupRows(), {E::Randomizer, E::Backup}},
        {"footsteps", fr::FootstepsRows(), {E::Randomizer, E::Footsteps}},
        {"Randomizer", fr::RandomizerRows(), {E::Randomizer}},
    };
    std::map<E, size_t> held;

    for (const Owner& owner : owners) {
        CAPTURE(owner.name);
        CHECK(!owner.rows.empty());

        for (const fr::SettingInfo& info : owner.rows) {
            CAPTURE(info.key);

            for (const E e : kEditions) {
                CAPTURE(e);
                // The Randomizer has Random gear slots instead, and Personalized Timers' Mod enabled is its switch.
                const bool has = owner.mods.contains(e) && !(info.key == "gear_slots" && e == E::Randomizer) &&
                                 !(info.key == "timed_objectives" && e == E::Timers);
                // One row, so one key, type, default and choices: the ini text means the same in every mod.
                CHECK(fr::FindSetting(SettingsOf(e), info.key) == (has ? &info : nullptr));
                held[e] += has;
            }
        }
    }

    // No row twice, and none without an owner.
    for (const E e : kEditions) {
        CAPTURE(e);
        CHECK(SettingsOf(e).rows.size() == held[e]);
    }
}

TEST_CASE("settings table: a mod's own words, choices and checklists are for rows it has") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const fr::ModSettings& mod = SettingsOf(e);
        std::set<std::string_view> overridden;

        for (const fr::SettingOverride& entry : mod.overrides) {
            CAPTURE(entry.key);
            CHECK(fr::FindSetting(mod, entry.key) != nullptr);
            // Only a key's first entry would count.
            CHECK(overridden.insert(entry.key).second);
        }

        for (const fr::SettingChoiceName& name : mod.choiceNames) {
            CAPTURE(name.key);
            CAPTURE(name.choice);
            const fr::SettingInfo* info = fr::FindSetting(mod, name.key);
            REQUIRE(info != nullptr);
            CHECK(fr::SettingChoiceIndex(*info, name.choice) >= 0);
        }

        for (const fr::SettingListRules& rules : mod.lists) {
            CAPTURE(rules.key);
            const fr::SettingInfo* info = fr::FindSetting(mod, rules.key);
            REQUIRE(info != nullptr);
            CHECK(info->type == fr::SettingType::List);
            CHECK((rules.dependsOn.empty() || fr::FindSetting(mod, rules.dependsOn) != nullptr));

            // A list that can lock a box says why, beside the box and under the list.
            if (rules.leavesEnough) {
                CHECK(!fr::SettingListLockedTip(mod, *info).empty());
                CHECK(!fr::SettingListLockedFooter(mod, *info).empty());
            }
        }

        std::set<std::string_view> noted;

        for (const fr::SettingNote& note : mod.notes) {
            CAPTURE(note.key);
            const fr::SettingInfo* info = fr::FindSetting(mod, note.key);
            REQUIRE(info != nullptr);
            CHECK(noted.insert(note.key).second);
            // It has something to say about the defaults.
            CHECK(!fr::SettingNoteText(mod, *info, {}).empty());
        }
    }
}

TEST_CASE("settings: a row's note is worked out from the current values") {
    fr::ModSettings mod;
    mod.rows = {&kFirstTime, &kSecondTime};
    mod.notes = {{"second_time", [](const fr::SettingLookup& value) {
                      return value("first_time") + "+" + value("second_time") + "+" + value("no_such_key");
                  }}};
    fr::IndexSettings(mod);

    CHECK(fr::SettingNoteText(mod, kSecondTime, {{"first_time", "45"}, {"second_time", "30"}}) == "45+30+");
    // A key the ini doesn't have: the row's default.
    CHECK(fr::SettingNoteText(mod, kSecondTime, {{"first_time", "45"}}) == "45+120+");
    // Only under the row it names.
    CHECK(fr::SettingNoteText(mod, kFirstTime, {{"first_time", "45"}}).empty());
}

TEST_CASE("settings: a mod indexed again shows an override changed since") {
    fr::ModSettings mod = fr::EssentialsSettings();
    const fr::SettingInfo* info = fr::FindSetting(mod, "log_ai_difficulty");
    REQUIRE(info != nullptr);
    const fr::SettingGroup& before = fr::DisplayGroup(mod, *info);

    for (fr::SettingOverride& entry : mod.overrides) {
        if (entry.key == info->key) {
            entry.group = &fr::groups::General;
            entry.label = "Another label";
            entry.help = "Another help.";
        }
    }

    fr::IndexSettings(mod);

    CHECK(fr::SettingLabel(mod, *info) == "Another label");
    CHECK(fr::SettingHelp(mod, *info) == "Another help.");

    const auto rowsUnder = [&](const fr::SettingGroup& group) {
        const auto& rows = fr::SettingGroupRows(mod, group);
        return std::count(rows.begin(), rows.end(), info);
    };
    CHECK(rowsUnder(fr::groups::General) == 1);
    CHECK(rowsUnder(before) == 0);
}

TEST_CASE("settings table: Essentials' sections and display groups") {
    namespace G = fr::groups;
    namespace S = fr::sections;
    using Groups = std::vector<const fr::SettingGroup*>;
    const fr::ModSettings& mod = SettingsOf(fr::Edition::Essentials);

    // The groups the tab draws, section by section.
    Groups drawn;

    for (const fr::SettingSectionLayout& section : mod.sections) {
        for (const fr::SettingGroup* group : fr::SettingSectionGroups(mod, *section.section))
            drawn.push_back(group);
    }

    CHECK(drawn == Groups {&G::General, &G::FreeItems, &G::UnownedItems, &G::Weapons, &G::MissionsObjectives,
                           &G::Safehouse, &G::Logs, &G::Testing});

    // Every row's display group is one of them.
    for (const fr::SettingInfo* info : mod.rows) {
        CAPTURE(info->key);
        CHECK(std::find(drawn.begin(), drawn.end(), &fr::DisplayGroup(mod, *info)) != drawn.end());
    }

    // Each feature section has one group: no sub-heading (Essentials is flat). Advanced's groups (Logs, Testing tools)
    // keep theirs.
    for (const fr::SettingGroup* group :
         {&G::FreeItems, &G::UnownedItems, &G::Weapons, &G::MissionsObjectives, &G::Safehouse}) {
        CAPTURE(group->name);
        CHECK(fr::SettingGroupIsSection(mod, *group));
    }

    CHECK_FALSE(fr::SettingGroupIsSection(mod, G::Logs));
    CHECK_FALSE(fr::SettingGroupIsSection(mod, G::Testing));

    // The Randomizer never shows the groups or sections only Essentials has.
    const fr::ModSettings& randomizer = SettingsOf(fr::Edition::Randomizer);

    for (const fr::SettingInfo* info : randomizer.rows) {
        CAPTURE(info->key);

        for (const fr::SettingGroup* group : {&G::UnownedItems, &G::Weapons, &G::MissionsObjectives})
            CHECK_FALSE(ShowsUnder(randomizer, *info, *group));
    }

    for (const fr::SettingSection* section : {&S::FreeItems, &S::UnownedItems, &S::Weapons, &S::MissionsObjectives})
        CHECK(fr::SettingSectionGroups(randomizer, *section).empty());
}

TEST_CASE("settings table: each edition draws a row right under its switch") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        size_t children = 0;

        for (const fr::SettingInfo* info : SettingsOf(e).rows) {
            const fr::SettingGroup& group = fr::DisplayGroup(SettingsOf(e), *info);
            const fr::SettingInfo* parent = fr::FindSetting(SettingsOf(e), fr::SettingParent(SettingsOf(e), *info));

            // The map variants' chances are drawn map by map under headings of their own, not under the switch.
            if (&group == &fr::groups::Variants || !parent || !ShowsUnder(SettingsOf(e), *parent, group))
                continue;

            CAPTURE(info->key);
            ++children;

            // Only rows under the same switch (at any depth) come between the two in their group.
            for (size_t i = IndexIn(e, parent->key) + 1; i < IndexIn(e, info->key); ++i) {
                const fr::SettingInfo* between = SettingsOf(e).rows[i];

                if (!ShowsUnder(SettingsOf(e), *between, group))
                    continue;

                CAPTURE(between->key);
                const fr::SettingInfo* above = between;

                while (above && above != parent)
                    above = fr::FindSetting(SettingsOf(e), fr::SettingParent(SettingsOf(e), *above));

                CHECK(above == parent);
            }
        }

        // update_channel under check_for_updates, at least.
        CHECK(children > 0);
    }
}

TEST_CASE("settings table: Essentials names its own log rows and log file") {
    // The log rows that name randomizer features read differently in Essentials; the rest read the same.
    const fr::SettingInfo* weapons = fr::FindSetting(SettingsOf(fr::Edition::Essentials), "log_weapons");
    const fr::SettingInfo* supplier = fr::FindSetting(SettingsOf(fr::Edition::Essentials), "log_supplier_crates");
    const fr::SettingInfo* safehouse = fr::FindSetting(SettingsOf(fr::Edition::Essentials), "log_safehouse");
    REQUIRE(weapons != nullptr);
    REQUIRE(supplier != nullptr);
    REQUIRE(safehouse != nullptr);
    CHECK(fr::SettingLabel(SettingsOf(fr::Edition::Essentials), *weapons) !=
          fr::SettingLabel(SettingsOf(fr::Edition::Randomizer), *weapons));
    CHECK(fr::SettingHelp(SettingsOf(fr::Edition::Essentials), *weapons) !=
          fr::SettingHelp(SettingsOf(fr::Edition::Randomizer), *weapons));
    CHECK(fr::SettingLabel(SettingsOf(fr::Edition::Essentials), *weapons).find("rarit") == std::string_view::npos);
    CHECK(fr::SettingLabel(SettingsOf(fr::Edition::Essentials), *supplier).find("crate") == std::string_view::npos);
    CHECK(fr::SettingLabel(SettingsOf(fr::Edition::Essentials), *safehouse) ==
          fr::SettingLabel(SettingsOf(fr::Edition::Randomizer), *safehouse));

    // The NPC item labels probe names the log row its lines go to, as each edition labels it.
    for (const fr::Edition e : kQolEditions) {
        CAPTURE(e);
        const fr::SettingInfo* probe = fr::FindSetting(SettingsOf(e), "probe_npc_item_labels_all");
        const fr::SettingInfo* loadout = fr::FindSetting(SettingsOf(e), "log_loadout");
        REQUIRE(probe != nullptr);
        REQUIRE(loadout != nullptr);
        CHECK(fr::SettingHelp(SettingsOf(e), *probe).find(fr::SettingLabel(SettingsOf(e), *loadout)) !=
              std::string_view::npos);
        const std::string_view otherLabel = fr::SettingLabel(SettingsOf(OtherQolEdition(e)), *loadout);
        CHECK(fr::SettingHelp(SettingsOf(e), *probe).find(otherLabel) == std::string_view::npos);
    }

    // The Logs intro names each edition's own log file.
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const std::string file = std::string(fr::EditionOf(e).modName) + ".log";
        CHECK(fr::SettingGroupIntro(SettingsOf(e), fr::groups::Logs).find(file) != std::string_view::npos);

        for (const fr::Edition other : kEditions) {
            if (other == e)
                continue;

            const std::string otherFile = std::string(fr::EditionOf(other).modName) + ".log";
            CHECK(fr::SettingGroupIntro(SettingsOf(e), fr::groups::Logs).find(otherFile) == std::string_view::npos);
        }
    }

    // Essentials has no loadouts or syndicate seeds, so its Logs intro doesn't warn about them.
    const std::string_view essentialsIntro =
        fr::SettingGroupIntro(SettingsOf(fr::Edition::Essentials), fr::groups::Logs);
    const std::string_view randomizerIntro =
        fr::SettingGroupIntro(SettingsOf(fr::Edition::Randomizer), fr::groups::Logs);
    CHECK(essentialsIntro.find("loadout") == std::string_view::npos);
    CHECK(essentialsIntro.find("syndicate") == std::string_view::npos);
    // Only a mod that keeps win times warns about them; Backup Investigations' log holds none.
    for (const fr::Edition e : {fr::Edition::Essentials, fr::Edition::Backup, fr::Edition::Footsteps})
        CHECK(fr::SettingGroupIntro(SettingsOf(e), fr::groups::Logs).find("win times") == std::string_view::npos);

    CHECK(fr::SettingGroupIntro(SettingsOf(fr::Edition::Timers), fr::groups::Logs).find("win times") !=
          std::string_view::npos);
    CHECK(randomizerIntro.find("loadouts") != std::string_view::npos);
    CHECK(randomizerIntro.find("syndicate seeds") != std::string_view::npos);
}

TEST_CASE("settings table: a choice resolves to the table's spelling, or falls back to the default") {
    const fr::SettingInfo* grant = fr::FindSetting("lockpick_grant");
    REQUIRE(grant != nullptr);

    const fr::ResolvedChoice off = fr::ResolveChoice(*grant, " Off ");
    CHECK_FALSE(off.fellBack);
    CHECK(off.value == "off");

    // The removed slow lockpick, or text that is no choice at all: the default (nails).
    for (const std::string_view text : {"slow_lockpick", " SLOW_Lockpick ", "spoon", ""}) {
        CAPTURE(text);
        const fr::ResolvedChoice resolved = fr::ResolveChoice(*grant, text);
        CHECK(resolved.fellBack);
        CHECK(resolved.value == grant->def);
    }
}

TEST_CASE("settings table: Put gear away is a drop-down whose every choice the mod can act on") {
    for (const fr::Edition e : kQolEditions) {
        CAPTURE(e);
        const fr::SettingInfo* row = fr::FindSetting(SettingsOf(e), "put_gear_away");
        REQUIRE(row != nullptr);
        CHECK_FALSE(fr::SettingIsCheckbox(*row));
        CHECK(SettingSectionOf(SettingsOf(e), fr::DisplayGroup(SettingsOf(e), *row)) == &fr::sections::Safehouse);
    }

    for (const fr::Edition e : {fr::Edition::Backup, fr::Edition::Footsteps, fr::Edition::Timers})
        CHECK(fr::FindSetting(SettingsOf(e), "put_gear_away") == nullptr);

    const fr::SettingInfo& row = *fr::FindSetting("put_gear_away");
    std::set<fr::PutAway> modes;
    std::set<std::string> labels;

    for (const std::string_view choice : fr::SettingChoices(row)) {
        CAPTURE(choice);
        const std::optional<fr::PutAway> mode = fr::ParsePutAway(choice);
        REQUIRE(mode.has_value());
        CHECK(modes.insert(*mode).second);

        // The menu shows words of its own, a different one for each.
        const std::string label = fr::SettingChoiceLabel(fr::BuiltSettings(), row, choice);
        CHECK(label != choice);
        CHECK(labels.insert(label).second);
    }

    CHECK(modes == std::set<fr::PutAway> {fr::PutAway::All, fr::PutAway::Owned, fr::PutAway::Off});

    // However the ini spells it, the text resolves to one the mod can act on; no choice at all is the default.
    const fr::ResolvedChoice typed = fr::ResolveChoice(row, " ALL ");
    CHECK_FALSE(typed.fellBack);
    CHECK(fr::ParsePutAway(typed.value) == fr::PutAway::All);

    for (const std::string_view text : {"everything", "true", ""}) {
        CAPTURE(text);
        CHECK_FALSE(fr::ParsePutAway(text).has_value());
        const fr::ResolvedChoice resolved = fr::ResolveChoice(row, text);
        CHECK(resolved.fellBack);
        CHECK(fr::ParsePutAway(resolved.value).has_value());
        CHECK(fr::IsDefaultSetting(row, resolved.value));
    }
}

TEST_CASE("settings table: the Randomizer and Essentials draw the lockpick grant as a checkbox over its nail count") {
    for (const fr::Edition e : kQolEditions) {
        CAPTURE(e);
        const fr::SettingInfo* grant = fr::FindSetting(SettingsOf(e), "lockpick_grant");
        const fr::SettingInfo* nails = fr::FindSetting(SettingsOf(e), "lockpick_nails");
        REQUIRE(grant != nullptr);
        REQUIRE(nails != nullptr);
        CHECK(fr::SettingIsCheckbox(*grant));
        CHECK(IndexIn(e, "lockpick_nails") == IndexIn(e, "lockpick_grant") + 1);
    }

    const fr::SettingInfo& grant = *fr::FindSetting("lockpick_grant");

    // Checked is nails, unchecked off: the ini text the Randomizer and Essentials always wrote, so the settings copy
    // reads it as is.
    CHECK(fr::SettingCheckedValue(grant, true) == "nails");
    CHECK(fr::SettingCheckedValue(grant, false) == "off");
    CHECK(fr::SettingChecked(grant, "nails"));
    CHECK(fr::SettingChecked(grant, " Nails "));
    CHECK_FALSE(fr::SettingChecked(grant, "off"));
    CHECK_FALSE(fr::SettingChecked(grant, "OFF"));
    // The default (nails) is checked.
    CHECK(fr::SettingChecked(grant, grant.def));

    // An older Randomizer's slow lockpick, or anything else that is no choice, falls back to nails: checked, as the
    // mod gives nails for it.
    for (const std::string_view text : {"slow_lockpick", "spoon", ""})
        CHECK(fr::SettingChecked(grant, text));

    // Each state round-trips through its text.
    for (const bool on : {false, true}) {
        CAPTURE(on);
        CHECK(fr::SettingChecked(grant, fr::SettingCheckedValue(grant, on)) == on);
    }
}

TEST_CASE("settings table: a switch's checkbox state and written text") {
    // Every Bool is a checkbox in every edition, its state its word and its text true / false.
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);

        for (const fr::SettingInfo* info : SettingsOf(e).rows) {
            CAPTURE(info->key);

            if (info->type != fr::SettingType::Bool) {
                // Only a checkbox choice is drawn as one.
                CHECK(fr::SettingIsCheckbox(*info) == (info->type == fr::SettingType::Choice && info->checkbox));
                continue;
            }

            CHECK(fr::SettingIsCheckbox(*info));
            CHECK(fr::SettingCheckedValue(*info, true) == "true");
            CHECK(fr::SettingCheckedValue(*info, false) == "false");
            CHECK(fr::SettingChecked(*info, "yes"));
            CHECK_FALSE(fr::SettingChecked(*info, "Off"));
            CHECK(fr::SettingChecked(*info, "garbage") == fr::SettingBoolOr(*info, info->def));
        }
    }
}

TEST_CASE("settings: a never-pick list that leaves too few is cleared, once") {
    for (const std::string_view key :
         {"client_reqs_exclude", "prestige_exclude", "random_loadout_briefcase_exclude", "showdown_prestige_exclude"}) {
        CAPTURE(key);
        const fr::SettingInfo* info = fr::FindSetting(key);
        REQUIRE(info != nullptr);
        std::set<int32_t> everything;

        for (const fr::SettingListOption& option : fr::SettingListOptions(fr::BuiltSettings(), *info))
            everything.insert(option.id);

        CHECK(fr::SettingListMustClear(fr::BuiltSettings(), *info, everything));
        CHECK_FALSE(fr::SettingListMustClear(fr::BuiltSettings(), *info, {}));
        CHECK_FALSE(fr::SettingListMustClear(fr::BuiltSettings(), *info,
                                             fr::SettingListIds(fr::BuiltSettings(), *info, info->def)));
    }

    // A never-changed list can hold everything.
    const fr::SettingInfo& dials = *fr::FindSetting("dials_off");
    std::set<int32_t> allDials;

    for (const fr::SettingListOption& option : fr::SettingListOptions(fr::BuiltSettings(), dials))
        allDials.insert(option.id);

    CHECK_FALSE(fr::SettingListMustClear(fr::BuiltSettings(), dials, allDials));
}
