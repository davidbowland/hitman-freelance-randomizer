#include "doctest.h"

#include "CaseModels.h"
#include "Config.h"
#include "Edition.h"
#include "Footsteps.h"
#include "NpcItemLabels.h"
#include "ParamNames.h"
#include "PrestigeCards.h"
#include "RandomizerConfig.h"
#include "SensorDials.h"
#include "SettingsTable.h"
#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr std::array kEditions {fr::Edition::Randomizer, fr::Edition::Essentials};

// The row's place in the edition's table, or the table's size.
size_t IndexIn(fr::Edition edition, std::string_view key) {
    const auto table = fr::SettingsTableFor(edition);

    for (size_t i = 0; i < table.size(); ++i) {
        if (table[i]->key == key)
            return i;
    }

    return table.size();
}

} // namespace

TEST_CASE("settings table: rows are well formed") {
    std::set<std::string_view> keys;

    for (const fr::SettingInfo& info : fr::AllSettings()) {
        CAPTURE(info.key);
        CHECK(keys.insert(info.key).second);
        CHECK(info.group < fr::SettingGroup::Count);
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
                // The default is a choice in both editions, and Essentials' choices, when it narrows them, are some
                // of the row's own.
                for (const fr::Edition e : kEditions) {
                    CAPTURE(e);
                    CHECK(fr::SettingChoiceIndex(e, info, info.def) >= 0);

                    for (const std::string_view choice : fr::SettingChoices(e, info))
                        CHECK(fr::SettingChoiceIndex(fr::Edition::Randomizer, info, choice) >= 0);
                }

                break;
            }
            case fr::SettingType::List: break;
        }
    }

    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const auto table = fr::SettingsTableFor(e);
        REQUIRE(!table.empty());

        for (size_t i = 0; i < table.size(); ++i) {
            const fr::SettingInfo& info = *table[i];
            CAPTURE(info.key);

            // Every choice has a name the menu shows.
            if (info.type == fr::SettingType::Choice) {
                for (const std::string_view choice : fr::SettingChoices(e, info))
                    CHECK(!fr::SettingChoiceLabel(info, choice).empty());
            }

            // A choice Essentials draws as a checkbox offers there "off" and one other value (checked).
            if (info.essentialsCheckbox) {
                CHECK(info.type == fr::SettingType::Choice);
                const std::vector<std::string_view> choices = fr::SettingChoices(fr::Edition::Essentials, info);
                CHECK(choices.size() == 2);
                CHECK(std::count(choices.begin(), choices.end(), "off") == 1);
            }

            const std::string_view parentKey = fr::SettingParent(e, info);

            if (parentKey.empty())
                continue;

            // The switch is in the edition, drawn there as a checkbox, in the row's section, before it (the row is
            // drawn under it).
            const fr::SettingInfo* parent = fr::FindSettingIn(e, parentKey);
            REQUIRE(parent != nullptr);
            CHECK(fr::SettingIsCheckbox(e, *parent));
            CHECK(fr::SettingSectionOf(e, fr::DisplayGroup(e, *parent)) ==
                  fr::SettingSectionOf(e, fr::DisplayGroup(e, info)));
            CHECK(IndexIn(e, parent->key) < i);
        }

        CHECK(fr::FindSettingIn(e, "no_such_key") == nullptr);
    }

    CHECK(fr::FindSetting("no_such_key") == nullptr);
}

TEST_CASE("settings table: groups are contiguous, in the tab's order, testing tools last") {
    fr::SettingGroup last = fr::SettingGroup::General;
    std::set<fr::SettingGroup> seen;
    std::set<std::string_view> names;

    for (const fr::SettingInfo* info : fr::SettingsTable()) {
        CAPTURE(info->key);
        CHECK(info->group >= last);
        last = info->group;
        CHECK(fr::SettingGroupName(info->group) != "?");
        seen.insert(info->group);
    }

    CHECK(last == fr::SettingGroup::Testing);
    // No empty group the Randomizer shows, and no two with the same name.
    size_t shown = 0;

    for (size_t i = 0; i < static_cast<size_t>(fr::SettingGroup::Count); ++i)
        shown += fr::SettingSectionOf(fr::Edition::Randomizer, static_cast<fr::SettingGroup>(i)) !=
                 fr::SettingSection::Count;

    CHECK(seen.size() == shown);

    for (const fr::SettingGroup group : seen)
        CHECK(names.insert(fr::SettingGroupName(group)).second);

    // A capital first, then lower case but for "AI".
    const auto sentenceCase = [](std::string_view name) {
        CAPTURE(name);
        REQUIRE(!name.empty());
        CHECK(name.back() != ':');
        CHECK((name[0] >= 'A' && name[0] <= 'Z'));

        for (size_t at = name.find(' '); at != std::string_view::npos; at = name.find(' ', at + 1)) {
            const std::string_view word = name.substr(at + 1, name.find(' ', at + 1) - at - 1);
            CHECK((word == "AI" || word.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ") == std::string_view::npos));
        }
    };

    for (const fr::SettingGroup group : seen)
        sentenceCase(fr::SettingGroupName(group));

    for (const fr::SettingSection section : fr::SettingSectionsFor(fr::Edition::Randomizer))
        sentenceCase(fr::SettingSectionName(fr::Edition::Randomizer, section));

    // Labels, as each edition shows them: no trailing colon, one space after an inner one ("Log: payouts").
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);

        for (const fr::SettingInfo* info : fr::SettingsTableFor(e)) {
            const std::string_view label = fr::SettingLabel(e, *info);
            CAPTURE(info->key);
            REQUIRE(!label.empty());
            CHECK(!fr::SettingHelp(e, *info).empty());
            CHECK(label.back() != ':');
            CHECK(label.find(":  ") == std::string_view::npos);

            const size_t colon = label.find(':');
            if (colon != std::string_view::npos)
                CHECK(label.substr(colon, 2) == ": ");
        }
    }
}

TEST_CASE("settings table: every group is in a section, the sections in the tab's order") {
    // The Randomizer: each group in one section, the sections' groups together and in section order (so the
    // table, ordered by group, is ordered by section too).
    fr::SettingSection last = fr::SettingSection::General;

    for (size_t i = 0; i < static_cast<size_t>(fr::SettingGroup::Count); ++i) {
        const fr::SettingGroup group = static_cast<fr::SettingGroup>(i);
        const fr::SettingSection section = fr::SettingSectionOf(fr::Edition::Randomizer, group);

        if (section == fr::SettingSection::Count)
            continue;

        CAPTURE(fr::SettingGroupName(group));
        CHECK(section >= last);
        last = section;
    }

    CHECK(last == fr::SettingSection::Advanced);

    // The Randomizer's sections come in the order its table first reaches them.
    std::vector<fr::SettingSection> reached;

    for (const fr::SettingInfo* info : fr::SettingsTableFor(fr::Edition::Randomizer)) {
        const fr::SettingSection section =
            fr::SettingSectionOf(fr::Edition::Randomizer, fr::DisplayGroup(fr::Edition::Randomizer, *info));

        if (std::find(reached.begin(), reached.end(), section) == reached.end())
            reached.push_back(section);
    }

    const auto randomizerSections = fr::SettingSectionsFor(fr::Edition::Randomizer);
    CHECK(std::vector<fr::SettingSection>(randomizerSections.begin(), randomizerSections.end()) == reached);

    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        std::set<std::string_view> names;
        std::set<fr::SettingGroup> drawn;

        for (const fr::SettingSection section : fr::SettingSectionsFor(e)) {
            const std::vector<fr::SettingGroup> groups = fr::SettingSectionGroups(e, section);
            CAPTURE(fr::SettingSectionName(e, section));
            CHECK(fr::SettingSectionName(e, section) != "?");
            CHECK(names.insert(fr::SettingSectionName(e, section)).second);
            // No empty section; only General (Mod enabled, at the top) shows its rows with no group of its own.
            REQUIRE(!groups.empty());

            // Every group of a section with several gets a fold-out heading. A section's only group: none in
            // Essentials (flat); in the Randomizer, none only when it is named as its section.
            for (const fr::SettingGroup group : groups) {
                CHECK(fr::SettingSectionOf(e, group) == section);
                CHECK(drawn.insert(group).second);
                const bool flat =
                    groups.size() == 1 &&
                    (e == fr::Edition::Essentials || fr::SettingGroupName(group) == fr::SettingSectionName(e, section));
                CHECK(fr::SettingGroupIsSection(e, group) == flat);
            }
        }

        // Every row is drawn: its display group is in one of the edition's sections.
        for (const fr::SettingInfo* info : fr::SettingsTableFor(e)) {
            CAPTURE(info->key);
            CHECK(drawn.contains(fr::DisplayGroup(e, *info)));
        }

        CHECK(fr::SettingGroupIsSection(e, fr::SettingGroup::General));
        // Safehouse's one group, "Coin and fishing": a fold-out in the Randomizer, right under the section in
        // Essentials.
        CHECK(fr::SettingSectionGroups(e, fr::SettingSection::Safehouse) ==
              std::vector<fr::SettingGroup> {fr::SettingGroup::Safehouse});
        CHECK(fr::SettingGroupIsSection(e, fr::SettingGroup::Safehouse) == (e == fr::Edition::Essentials));
        CHECK(!fr::SettingSectionIntro(e, fr::SettingSection::Advanced).empty());

        // Sub-sections stay short. Map variants splits its chances under a heading per map; the Logs are alike
        // switches, one per log topic (Testing tools, beside them, holds five); supply crates (with gun crates) and
        // footsteps (with their ranges) were merged on purpose (a range or gun odds mean nothing without their
        // switch). Essentials' Weapons and Missions & Objectives are each their section's one group, drawn as the
        // section itself (no sub-section to keep short).
        for (const fr::SettingGroup group : drawn) {
            if (group == fr::SettingGroup::Variants || group == fr::SettingGroup::Logs ||
                group == fr::SettingGroup::Crates || group == fr::SettingGroup::Footsteps)
                continue;

            if (fr::SettingGroupIsSection(e, group) &&
                (group == fr::SettingGroup::EssentialsWeapons || group == fr::SettingGroup::EssentialsMissions))
                continue;

            size_t rows = 0;

            for (const fr::SettingInfo* info : fr::SettingsTableFor(e))
                rows += fr::DisplayGroup(e, *info) == group ? 1 : 0;

            CAPTURE(fr::SettingGroupName(group));
            CHECK(rows >= 1);
            CHECK(rows <= 10);
        }
    }
}

TEST_CASE("settings table: each group holds what its name says") {
    const auto groupOf = [](std::string_view key) {
        const fr::SettingInfo* info = fr::FindSetting(key);
        REQUIRE(info != nullptr);
        return info->group;
    };
    const auto sectionOf = [&groupOf](std::string_view key) {
        return fr::SettingSectionOf(fr::Edition::Randomizer, groupOf(key));
    };
    const auto index = [](std::string_view key) { return IndexIn(fr::Edition::Randomizer, key); };

    CHECK(groupOf("enabled") == fr::SettingGroup::General);
    CHECK(sectionOf("enabled") == fr::SettingSection::General);

    // Weapons & gear.
    CHECK(groupOf("random_loadout") == fr::SettingGroup::Loadout);
    // The NPC item labels' refinements sit right under their switch.
    CHECK(index("npc_item_labels_range") == index("npc_item_labels") + 1);
    CHECK(index("npc_item_labels_keys") == index("npc_item_labels") + 2);
    CHECK(groupOf("grant_coin") == fr::SettingGroup::FreeItems);
    CHECK(groupOf("lockpick_grant") == fr::SettingGroup::FreeItems);
    // The nail count and the slow lockpick's time follow the lockpick grant's choice, right under it.
    CHECK(index("lockpick_nails") == index("lockpick_grant") + 1);
    CHECK(index("lockpick_slow_picks") == index("lockpick_grant") + 2);
    CHECK(groupOf("supplier_steer") == fr::SettingGroup::Supplier);
    CHECK(groupOf("supplier_steer_gear") == fr::SettingGroup::Supplier);
    CHECK(fr::FindSetting("supplier_steer_gear")->parent == "supplier_steer");
    CHECK(groupOf("crate_items") == fr::SettingGroup::Crates);
    CHECK(groupOf("crate_items_unloaded") == fr::SettingGroup::Crates);
    CHECK(fr::FindSetting("crate_items_unloaded")->parent == "crate_items");
    CHECK(groupOf("crate_guns") == fr::SettingGroup::Crates);
    CHECK(groupOf("weapon_rarity") == fr::SettingGroup::Rarity);
    CHECK(groupOf("concealable_mace") == fr::SettingGroup::WeaponsMisc);
    CHECK(groupOf("legal_sniper_rifles") == fr::SettingGroup::WeaponsMisc);
    CHECK(groupOf("guard_weapons") == fr::SettingGroup::WeaponsMisc);
    CHECK(fr::FindSetting("legal_sniper_rifles")->parent.empty());
    // The holsterable mace is its own switch (not a weapon_rarity refinement), in the group with the sniper rifles'.
    CHECK(fr::FindSetting("concealable_mace")->parent.empty());

    for (const std::string_view key :
         {"random_loadout", "pickup_notice", "npc_item_labels", "grant_coin", "supplier_steer", "crate_items",
          "crate_guns", "weapon_rarity", "concealable_mace"}) {
        CAPTURE(key);
        CHECK(sectionOf(key) == fr::SettingSection::WeaponsGear);
    }

    // Maps: the door locks right after the map variants.
    CHECK(groupOf("variants") == fr::SettingGroup::Variants);
    CHECK(groupOf("variant_force") == fr::SettingGroup::Variants);
    CHECK(index("variant_force") == index("variants") + 1);
    // Full map variants (the packages built at game start, and the way to remove them) right under them.
    CHECK(groupOf("full_map_variants") == fr::SettingGroup::Variants);
    CHECK(index("full_map_variants") == index("variant_force") + 1);
    CHECK(fr::FindSetting("full_map_variants")->parent.empty());
    CHECK(groupOf("door_locks") == fr::SettingGroup::Doors);
    CHECK(groupOf("door_locks_share_min") == fr::SettingGroup::Doors);
    CHECK(groupOf("target_pool") == fr::SettingGroup::Targets);
    CHECK(groupOf("enforcers") == fr::SettingGroup::Enforcers);

    for (const std::string_view key : {"variants", "door_locks", "target_pool", "enforcers"}) {
        CAPTURE(key);
        CHECK(sectionOf(key) == fr::SettingSection::Maps);
    }

    // Guards & AI.
    CHECK(groupOf("dials") == fr::SettingGroup::Dials);
    CHECK(groupOf("sensor_dials") == fr::SettingGroup::Senses);
    CHECK(groupOf("footsteps") == fr::SettingGroup::Footsteps);
    CHECK(groupOf("footsteps_walk_range") == fr::SettingGroup::Footsteps);
    CHECK(sectionOf("footsteps_max") == fr::SettingSection::Guards);

    // Objectives & money.
    CHECK(groupOf("client_reqs_mode") == fr::SettingGroup::ClientReqs);
    CHECK(groupOf("prestige_shuffle") == fr::SettingGroup::Prestige);
    CHECK(groupOf("payouts") == fr::SettingGroup::Money);
    CHECK(groupOf("loot_amounts") == fr::SettingGroup::Loot);
    CHECK(sectionOf("loot_amount_mule_max") == fr::SettingSection::ObjectivesMoney);

    // The showdown prestige rows sit in Prestige objectives, after the regular ones.
    CHECK(groupOf("showdown_prestige_shuffle") == fr::SettingGroup::Prestige);
    CHECK(groupOf("showdown_prestige_exclude") == fr::SettingGroup::Prestige);
    CHECK(index("showdown_prestige_shuffle") == index("prestige_exclude") + 1);
    CHECK(index("showdown_prestige_shuffle") + 1 == index("showdown_prestige_exclude"));

    // The showdown camera's suspect marks come right after the arrange-meeting fix, in Objectives & money.
    CHECK(sectionOf("suspect_look_marks") == fr::SettingSection::ObjectivesMoney);
    CHECK(index("suspect_look_marks") == index("arrange_meeting_fix") + 1);

    CHECK(groupOf("fishing_script") == fr::SettingGroup::Safehouse);

    // Advanced: the logs and the testing tools only.
    for (const fr::SettingInfo* info : fr::SettingsTable()) {
        CAPTURE(info->key);
        CHECK((fr::SettingSectionOf(fr::Edition::Randomizer, info->group) == fr::SettingSection::Advanced) ==
              (info->group == fr::SettingGroup::Logs || info->group == fr::SettingGroup::Testing));
    }
}

TEST_CASE("settings table: each row with an accessor has its default in Config{}") {
    const fr::Config defaults;

    for (const fr::SettingInfo& info : fr::AllSettings()) {
        if (!info.current)
            continue;

        const std::string held = info.current(defaults);
        CAPTURE(info.key);
        CAPTURE(held);
        CHECK(fr::SameSettingValue(info, held, info.def));
    }
}

TEST_CASE("settings table: each row without an accessor has its default in RandomizerConfig{} (the extension)") {
    const fr::SettingsExtension* extension = fr::BuiltSettingsExtension();
    REQUIRE(extension != nullptr);
    const fr::RandomizerConfig defaults;

    for (const fr::SettingInfo& info : fr::AllSettings()) {
        if (info.current)
            continue;

        const std::optional<std::string> held = extension->current(info.key, defaults);
        CAPTURE(info.key);
        REQUIRE(held.has_value());
        CAPTURE(*held);
        CHECK(fr::SameSettingValue(info, *held, info.def));
    }
}

TEST_CASE("settings table: each row gets its value from exactly one of Config and the extension") {
    const fr::SettingsExtension* extension = fr::BuiltSettingsExtension();
    REQUIRE(extension != nullptr);
    const fr::RandomizerConfig defaults;

    for (const fr::SettingInfo& info : fr::AllSettings()) {
        CAPTURE(info.key);
        CHECK((info.current != nullptr) != extension->current(info.key, defaults).has_value());
    }

    // A key that is no row gets no value either.
    CHECK_FALSE(extension->current("no_such_setting", defaults).has_value());
}

TEST_CASE("settings table: every Essentials row reads the shared Config") {
    // Each accessor, run on a default Config, gives back the row's default.
    for (const fr::SettingInfo* info : fr::SettingsTableFor(fr::Edition::Essentials)) {
        CAPTURE(info->key);
        REQUIRE(info->current);
        CHECK(fr::SameSettingValue(*info, info->current(fr::Config {}), info->def));
    }
}

TEST_CASE("settings table: the Starting locations group and its rows") {
    const auto index = [](std::string_view key) { return IndexIn(fr::Edition::Randomizer, key); };

    // In Maps, right after Map variants.
    const std::vector<fr::SettingGroup> maps =
        fr::SettingSectionGroups(fr::Edition::Randomizer, fr::SettingSection::Maps);
    const auto variantsAt = std::find(maps.begin(), maps.end(), fr::SettingGroup::Variants);
    REQUIRE(variantsAt != maps.end());
    REQUIRE(variantsAt + 1 != maps.end());
    CHECK(*(variantsAt + 1) == fr::SettingGroup::Starts);
    CHECK(!fr::SettingGroupIntro(fr::Edition::Randomizer, fr::SettingGroup::Starts).empty());

    const fr::SettingInfo* even = fr::FindSetting("even_starting_locations");
    const fr::SettingInfo* blend = fr::FindSetting("blend_starts");
    const fr::SettingInfo* chance = fr::FindSetting("blend_start_chance");
    REQUIRE(even != nullptr);
    REQUIRE(blend != nullptr);
    REQUIRE(chance != nullptr);

    // In table order, together: Even starting locations, Start blended in, Blend start chance.
    CHECK(index("blend_starts") == index("even_starting_locations") + 1);
    CHECK(index("blend_start_chance") == index("blend_starts") + 1);

    for (const fr::SettingInfo* info : {even, blend, chance}) {
        CAPTURE(info->key);
        CHECK(info->group == fr::SettingGroup::Starts);
        CHECK(info->applies == fr::SettingApplies::NextLoad);
    }

    CHECK(even->type == fr::SettingType::Bool);
    CHECK(even->parent.empty());

    CHECK(blend->type == fr::SettingType::Bool);
    CHECK(blend->parent.empty());

    CHECK(chance->type == fr::SettingType::Int);
    CHECK(chance->parent == "blend_starts");
    CHECK(chance->lockedBy == "even_starting_locations");

    // The blend start probe's help names the group it overrides; the spawn probe's names it by its label.
    CHECK(fr::FindSetting("probe_blend_start")->help.find(fr::SettingGroupName(fr::SettingGroup::Starts)) !=
          std::string_view::npos);
    CHECK(fr::FindSetting("probe_hero_spawn")->help.find(fr::FindSetting("probe_blend_start")->label) !=
          std::string_view::npos);
}

TEST_CASE("settings table: a locked row names a switch of its own group and says so") {
    size_t locked = 0;

    for (const fr::SettingInfo* info : fr::SettingsTable()) {
        CAPTURE(info->key);
        // A note exactly when the row can be locked.
        CHECK(info->lockedBy.empty() == info->lockedNote.empty());

        if (info->lockedBy.empty())
            continue;

        ++locked;
        const fr::SettingInfo* by = fr::FindSetting(info->lockedBy);
        REQUIRE(by != nullptr);
        CHECK(by->type == fr::SettingType::Bool);
        CHECK(by->group == info->group);
        CHECK(by != info);
        // The note names the switch, so it does not rely on the graying alone.
        CHECK(info->lockedNote.find(by->label) != std::string_view::npos);
    }

    CHECK(locked >= 1);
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
    // The ini and the menu hold 33 for 33%; fr::RandomizerConfig keeps the fraction.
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
                                                 "random_loadout_briefcase_chance"};

    for (const fr::SettingInfo* info : fr::SettingsTable()) {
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
    for (const fr::SettingInfo& info : fr::AllSettings()) {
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
    for (const fr::SettingInfo* info : fr::SettingsTable()) {
        CAPTURE(info->key);
        CHECK((info->applies == fr::SettingApplies::Restart) ==
              (info->key == "enabled" || info->key == "full_map_variants"));
    }
}

TEST_CASE("settings table: with the mod off, everything but Now waits for a game restart") {
    using A = fr::SettingApplies;

    for (const A applies : {A::NextLoad, A::Restart, A::Now})
        CHECK(fr::SettingAppliesWhile(applies, true) == applies);

    CHECK(fr::SettingAppliesWhile(A::NextLoad, false) == A::Restart);
    CHECK(fr::SettingAppliesWhile(A::Restart, false) == A::Restart);
    CHECK(fr::SettingAppliesWhile(A::Now, false) == A::Now);
}

TEST_CASE("settings table: Mod enabled heads General, the update settings follow and act at once") {
    // Each update row is a General row that acts at once, and Config{} holds its default.
    const fr::SettingInfo* check = fr::FindSetting("check_for_updates");
    REQUIRE(check != nullptr);
    CHECK(check->group == fr::SettingGroup::General);
    CHECK(check->type == fr::SettingType::Bool);
    CHECK(check->parent.empty());
    CHECK(check->applies == fr::SettingApplies::Now);
    CHECK(check->current(fr::Config {}) == check->def);

    const fr::SettingInfo* autoUpdate = fr::FindSetting("auto_update");
    REQUIRE(autoUpdate != nullptr);
    CHECK(autoUpdate->group == fr::SettingGroup::General);
    CHECK(autoUpdate->type == fr::SettingType::Bool);
    CHECK(autoUpdate->parent == "check_for_updates");
    CHECK(autoUpdate->applies == fr::SettingApplies::Now);
    CHECK(autoUpdate->current(fr::Config {}) == autoUpdate->def);

    const fr::SettingInfo* channel = fr::FindSetting("update_channel");
    REQUIRE(channel != nullptr);
    CHECK(channel->group == fr::SettingGroup::General);
    CHECK(channel->type == fr::SettingType::Choice);
    CHECK(channel->parent == "check_for_updates");
    CHECK(channel->applies == fr::SettingApplies::Now);
    CHECK(fr::SettingChoices(*channel).size() == 2);
    CHECK(channel->current(fr::Config {}) == channel->def);

    // General's rows in each edition, in table order: Mod enabled heads it, then the update switches with the
    // channel between them.
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        std::vector<std::string_view> general;

        for (const fr::SettingInfo* info : fr::SettingsTableFor(e)) {
            if (fr::DisplayGroup(e, *info) == fr::SettingGroup::General)
                general.push_back(info->key);
        }

        CHECK(general ==
              std::vector<std::string_view> {"enabled", "check_for_updates", "update_channel", "auto_update"});
    }
}

TEST_CASE("settings table: the loadout's lockpick-first switch") {
    const fr::SettingInfo* info = fr::FindSetting("random_loadout_lockpick_first");
    REQUIRE(info != nullptr);
    CHECK(info->group == fr::SettingGroup::Loadout);
    CHECK(info->type == fr::SettingType::Bool);
    CHECK(info->parent == "random_loadout");
}

TEST_CASE("settings table: the loadout's objective items switch") {
    const fr::SettingInfo* info = fr::FindSetting("random_loadout_objective_items");
    REQUIRE(info != nullptr);
    CHECK(info->group == fr::SettingGroup::Loadout);
    CHECK(info->type == fr::SettingType::Bool);
    CHECK(info->parent == "random_loadout");
}

TEST_CASE("settings table: the pickup notice switch") {
    const fr::SettingInfo* info = fr::FindSetting("pickup_notice");
    REQUIRE(info != nullptr);
    CHECK(info->group == fr::SettingGroup::Loadout);
    CHECK(info->type == fr::SettingType::Bool);
    // Its own switch: it works with the random loadout off too.
    CHECK(info->parent.empty());
}

TEST_CASE("settings table: the NPC item labels, their range and the keys switch") {
    const fr::SettingInfo* info = fr::FindSetting("npc_item_labels");
    REQUIRE(info != nullptr);
    CHECK(info->group == fr::SettingGroup::Loadout);
    CHECK(info->type == fr::SettingType::Bool);
    CHECK(info->parent.empty());

    const fr::SettingInfo* range = fr::FindSetting("npc_item_labels_range");
    REQUIRE(range != nullptr);
    CHECK(range->group == fr::SettingGroup::Loadout);
    CHECK(range->type == fr::SettingType::Number);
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
    CHECK(range->parent == "npc_item_labels");

    const fr::SettingInfo* keys = fr::FindSetting("npc_item_labels_keys");
    REQUIRE(keys != nullptr);
    CHECK(keys->group == fr::SettingGroup::Loadout);
    CHECK(keys->type == fr::SettingType::Bool);
    CHECK(keys->parent == "npc_item_labels");
}

TEST_CASE("settings table: the small supplier zone switch") {
    const fr::SettingInfo* info = fr::FindSetting("supplier_small_zone");
    REQUIRE(info != nullptr);
    CHECK(info->group == fr::SettingGroup::Supplier);
    CHECK(info->type == fr::SettingType::Bool);
}

TEST_CASE("settings table: the showdown prestige switch and its never-pick list") {
    const fr::SettingInfo* info = fr::FindSetting("showdown_prestige_shuffle");
    REQUIRE(info != nullptr);
    CHECK(info->group == fr::SettingGroup::Prestige);
    CHECK(info->type == fr::SettingType::Bool);

    const fr::SettingInfo* exclude = fr::FindSetting("showdown_prestige_exclude");
    REQUIRE(exclude != nullptr);
    CHECK(exclude->group == fr::SettingGroup::Prestige);
    CHECK(exclude->type == fr::SettingType::List);
    CHECK(exclude->parent == "showdown_prestige_shuffle");
}

TEST_CASE("settings table: the Arrange Meeting fix switch") {
    const fr::SettingInfo* info = fr::FindSetting("arrange_meeting_fix");
    REQUIRE(info != nullptr);
    CHECK(info->group == fr::SettingGroup::Prestige);
    CHECK(info->type == fr::SettingType::Bool);
    CHECK(info->parent.empty());
}

TEST_CASE("settings table: holsterable items only replaces the briefcase switch") {
    const fr::SettingInfo* info = fr::FindSetting("random_loadout_holsterable_only");
    REQUIRE(info != nullptr);
    CHECK(info->group == fr::SettingGroup::Loadout);
    CHECK(info->type == fr::SettingType::Bool);
    CHECK(info->parent == "random_loadout");
    CHECK(fr::FindSetting("random_loadout_briefcase") == nullptr);
}

TEST_CASE("settings table: the Briefcases group follows Loadout; its chance rounds and its checklist parses") {
    const std::vector<fr::SettingGroup> gear =
        fr::SettingSectionGroups(fr::Edition::Randomizer, fr::SettingSection::WeaponsGear);
    REQUIRE(gear.size() >= 2);
    CHECK(gear[0] == fr::SettingGroup::Loadout);
    CHECK(gear[1] == fr::SettingGroup::Briefcases);

    REQUIRE(fr::FindSetting("random_loadout_briefcase_chance") != nullptr);
    REQUIRE(fr::FindSetting("random_loadout_briefcase_exclude") != nullptr);
    const fr::SettingInfo& chance = *fr::FindSetting("random_loadout_briefcase_chance");
    const fr::SettingInfo& models = *fr::FindSetting("random_loadout_briefcase_exclude");
    CHECK(fr::NormalizeSettingNumber(chance, 37) == "35");
    CHECK(fr::NormalizeSettingNumber(chance, 140) == "100");

    // Nothing is excluded by default: every entry is on.
    CHECK(fr::SettingListIds(models, models.def).empty());
    CHECK(fr::CaseModelIdsOn(fr::SettingListIds(models, models.def)) == fr::AllCaseModelIds());
    // Unknown ids drop out.
    CHECK(fr::SettingListIds(models, "3, 99, x") == std::set<int32_t> {3});
}

TEST_CASE("settings: the random briefcase never-pick list names each model and keeps one unchecked") {
    const fr::SettingInfo& models = *fr::FindSetting("random_loadout_briefcase_exclude");
    const std::vector<fr::SettingListOption> options = fr::SettingListOptions(models);
    CHECK(options.size() == fr::CaseModels().size());
    std::set<std::string> names;
    std::set<int32_t> ids;

    for (const fr::SettingListOption& option : options) {
        CAPTURE(option.name);
        CHECK(!option.name.empty());
        CHECK(names.insert(option.name).second);
        CHECK(ids.insert(option.id).second);
        // Each box round-trips through the ini text.
        CHECK(fr::SettingListIds(models, fr::SettingListToggle(models, "", option.id, true)) ==
              std::set<int32_t> {option.id});
        // Any one model left unchecked is enough.
        std::set<int32_t> allBut = fr::AllCaseModelIds();
        allBut.erase(option.id);
        CHECK(fr::SettingListLeavesEnough(models, allBut));
    }

    CHECK(ids == fr::AllCaseModelIds());

    // Excluding every entry leaves nothing; ids that name none don't count.
    CHECK(fr::SettingListLeavesEnough(models, {}));
    CHECK_FALSE(fr::SettingListLeavesEnough(models, ids));
    std::set<int32_t> withUnknown = ids;
    withUnknown.insert({0, 28});
    CHECK_FALSE(fr::SettingListLeavesEnough(models, withUnknown));
    CHECK(fr::SettingListToggle(models, "3, 14", 14, false) == "3");
    CHECK(fr::SettingListToggle(models, "3", 14, true) == "3, 14");

    // Its locked box has its own words; the other lists keep theirs.
    for (const std::string_view key :
         {"client_reqs_exclude", "prestige_exclude", "showdown_prestige_exclude", "dials_off", "sensor_dials_off"}) {
        CAPTURE(key);
        const fr::SettingInfo& info = *fr::FindSetting(key);
        CHECK(fr::SettingListLockedTip(info) != fr::SettingListLockedTip(models));
        CHECK(fr::SettingListLockedFooter(info) != fr::SettingListLockedFooter(models));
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
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("client_reqs_pool_size"), 7.6) == "8");
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("client_reqs_pool_size"), 0.0) == "3");
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("lockpick_slow_picks"), 0.0) == "1");
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("lockpick_slow_picks"), 9.0) == "4");
    CHECK(fr::FindSetting("lockpick_free_time_factor") == nullptr);
    CHECK(fr::NormalizeSettingNumber(*fr::FindSetting("dials_lean"), -0.30000000000000004) == "-0.3");
}

TEST_CASE("settings values: choices and lists") {
    const fr::SettingInfo& grant = *fr::FindSetting("lockpick_grant");
    CHECK(fr::SettingChoiceIndex(grant, " NAILS ") == 2);
    CHECK(fr::SettingChoiceIndex(grant, "both") == -1);
    CHECK(fr::SameSettingValue(grant, "Nails", "nails"));

    // Essentials offers no slow lockpick: Nothing and Rusty nails only.
    CHECK(fr::SettingChoices(fr::Edition::Essentials, grant) == std::vector<std::string_view> {"off", "nails"});
    CHECK(fr::SettingChoiceIndex(fr::Edition::Essentials, grant, " NAILS ") == 1);
    CHECK(fr::SettingChoiceIndex(fr::Edition::Essentials, grant, "slow_lockpick") == -1);
    CHECK(fr::SettingChoiceIndex(fr::Edition::Randomizer, grant, "slow_lockpick") == 1);
    // A row that doesn't narrow them offers the same in both.
    const fr::SettingInfo& channel = *fr::FindSetting("update_channel");
    CHECK(fr::SettingChoices(fr::Edition::Essentials, channel) == fr::SettingChoices(fr::Edition::Randomizer, channel));

    const fr::SettingInfo& force = *fr::FindSetting("variant_force");
    CHECK(fr::SettingChoices(force).front().empty()); // the seeded pick
    CHECK(fr::SettingChoiceIndex(force, "") == 0);
    CHECK(fr::IsDefaultSetting(force, ""));

    // The menu names the options; the ini keeps the ids.
    for (const std::string_view choice : fr::SettingChoices(force))
        CHECK(fr::SettingChoiceLabel(force, choice) != choice); // every option has a plain name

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
    CHECK(prestige.group == fr::SettingGroup::Prestige);
    CHECK(prestige.parent == "prestige_shuffle");

    const fr::SettingInfo& showdown = *fr::FindSetting("showdown_prestige_exclude");

    // Every option has a plain name; the defaults are among them.
    for (const fr::SettingInfo* info : {&reqs, &prestige, &showdown}) {
        CAPTURE(info->key);
        const std::vector<fr::SettingListOption> options = fr::SettingListOptions(*info);
        REQUIRE(!options.empty());
        std::set<int32_t> listed;

        for (const fr::SettingListOption& option : options) {
            CHECK(!option.name.empty());
            CHECK(listed.insert(option.id).second);
        }

        for (const int32_t id : fr::SettingListIds(*info, info->def))
            CHECK(listed.contains(id));

        CHECK(fr::SettingListLeavesEnough(*info, fr::SettingListIds(*info, info->def)));
        CHECK_FALSE(fr::SettingListLeavesEnough(*info, listed));
    }

    // 126 can be checked while prestige_exclude leaves a Silent Assassin or Timed objective for showdown card A.
    CHECK(fr::SettingListLeavesEnough(showdown, {126}));
    const std::set<int32_t> allCardA {101, 115, 116, 117, 118, 119, 120};
    CHECK(fr::SettingListLeavesEnough(showdown, {126}, &fr::DefaultPrestigeExclude()));
    const std::set<int32_t> allButOne {101, 115, 116, 117, 118, 119};
    CHECK(fr::SettingListLeavesEnough(showdown, {126}, &allButOne));
    CHECK_FALSE(fr::SettingListLeavesEnough(showdown, {126}, &allCardA));
    CHECK(fr::SettingListLeavesEnough(showdown, {}, &allCardA));

    CHECK(fr::SettingListOptions(*fr::FindSetting("dials")).empty());

    // A tick adds the id, an untick removes it; the ini keeps comma-separated ids.
    CHECK(fr::SettingListToggle(reqs, "3,4,18", 7, true) == "3, 4, 7, 18");
    CHECK(fr::SettingListToggle(reqs, "3, 4, 18", 4, false) == "3, 18");
    CHECK(fr::SettingListToggle(prestige, "", 115, true) == "115");
    CHECK(fr::SettingListToggle(prestige, "115", 115, false).empty());
    CHECK(fr::IsDefaultSetting(reqs, fr::SettingListToggle(reqs, "3,18,72", 4, true)));
}

TEST_CASE("settings: the never-changed lists are checklists that keep names in the ini") {
    const fr::SettingInfo& off = *fr::FindSetting("dials_off");
    const fr::SettingInfo& senses = *fr::FindSetting("sensor_dials_off");

    for (const fr::SettingInfo* info : {&off, &senses}) {
        CAPTURE(info->key);
        const std::vector<fr::SettingListOption> options = fr::SettingListOptions(*info);
        REQUIRE(!options.empty());
        std::set<int32_t> ids;

        for (const fr::SettingListOption& option : options) {
            CHECK(!option.name.empty());
            CHECK(ids.insert(option.id).second);
            // Each box round-trips through the ini text.
            const std::string text = fr::SettingListToggle(*info, "", option.id, true);
            CHECK(fr::SettingListIds(*info, text) == std::set<int32_t> {option.id});
        }

        // Nothing checked by default; any number may be checked.
        CHECK(fr::SettingListIds(*info, info->def).empty());
        CHECK(fr::SettingListLeavesEnough(*info, ids));
    }

    // The ini keeps the names the mod reads (fr::ParseOffList, fr::ParseSensorOffList).
    const int32_t hp = *fr::ParamFromName("EDP_PlayerHitPointsMax");
    CHECK(fr::SettingListToggle(off, "", hp, true) == "EDP_PlayerHitPointsMax");
    CHECK(fr::SettingListIds(off, "EDP_PlayerHitPointsMax, nonsense") == std::set<int32_t> {hp});
    const std::set<int32_t> cone = fr::SettingListIds(senses, "cone_combat");
    REQUIRE(cone.size() == 1);
    CHECK(fr::SettingListToggle(senses, "cone_combat", *cone.begin(), false).empty());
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
        const std::vector<fr::SettingListOption> listed = fr::SettingListOptions(*info);
        REQUIRE(listed.size() > 1);

        for (size_t i = 1; i < listed.size(); ++i) {
            CAPTURE(listed[i - 1].name);
            CAPTURE(listed[i].name);
            CHECK_FALSE(fr::LessNoCase(listed[i].name, listed[i - 1].name));
        }
    }
}

TEST_CASE("settings table: every checkbox list is A-Z by label") {
    // The menu draws a group's rows in table order, a row under its switch (when the switch is in the same group)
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
    // it still go A-Z. Essentials has no shuffle switches, so it pins nothing last. Likewise one row is pinned first
    // in both: the user wants Mod enabled at the very top of General, above the update switches, so it stands apart
    // from the list after it (like a head row).
    static constexpr std::array<std::string_view, 1> pinnedFirst {"enabled"};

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
        const auto table = fr::SettingsTableFor(e);
        std::set<fr::SettingSection> sectionsSeen;
        std::set<std::string_view> heads;
        const auto labelOf = [e](const fr::SettingInfo* info) { return fr::SettingLabel(e, *info); };

        for (const fr::SettingInfo* info : table) {
            if (sectionsSeen.insert(fr::SettingSectionOf(e, fr::DisplayGroup(e, *info))).second)
                heads.insert(info->key);
        }

        // The switch a row is drawn under in its group, or empty.
        const auto levelOf = [e](const fr::SettingInfo& info) -> std::string_view {
            const std::string_view key = fr::SettingParent(e, info);
            const fr::SettingInfo* parent = key.empty() ? nullptr : fr::FindSettingIn(e, key);
            return parent && fr::DisplayGroup(e, *parent) == fr::DisplayGroup(e, info) ? key : std::string_view {};
        };
        const auto leads = [&](const fr::SettingInfo& info) {
            if (!fr::SettingIsCheckbox(e, info) || !heads.contains(info.key))
                return false;

            return std::any_of(table.begin(), table.end(),
                               [&](const fr::SettingInfo* other) { return levelOf(*other) == info.key; });
        };

        size_t lists = 0;

        for (size_t g = 0; g < static_cast<size_t>(fr::SettingGroup::Count); ++g) {
            const fr::SettingGroup group = static_cast<fr::SettingGroup>(g);
            std::vector<std::string_view> levels;

            for (const fr::SettingInfo* info : table) {
                if (fr::DisplayGroup(e, *info) == group &&
                    std::find(levels.begin(), levels.end(), levelOf(*info)) == levels.end())
                    levels.push_back(levelOf(*info));
            }

            for (const std::string_view level : levels) {
                std::vector<const fr::SettingInfo*> run;

                const auto check = [&] {
                    lists += run.size() > 1;

                    for (size_t i = 1; i < run.size(); ++i) {
                        CAPTURE(fr::SettingGroupName(group));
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
                    if (fr::DisplayGroup(e, *info) != group || levelOf(*info) != level)
                        continue;

                    const bool first =
                        std::find(pinnedFirst.begin(), pinnedFirst.end(), info->key) != pinnedFirst.end();

                    // It must be the very first row of its group.
                    if (first) {
                        CHECK(levels.front().empty());
                        CHECK(run.empty());
                        ++pinnedFirstSeen;
                    }

                    if (fr::SettingIsCheckbox(e, *info) && !leads(*info) && !first)
                        run.push_back(info);
                    else
                        check();
                }

                check();
            }
        }

        // The lists are found: Logs, Free items, Footsteps, ... in the Randomizer; Weapons, Missions & Objectives,
        // Safehouse and Logs in Essentials (a broken walk would pass vacuously).
        CHECK(lists >= (e == fr::Edition::Randomizer ? 10u : 4u));
        // Every pinned row exists and ends a real list (a stale or misplaced pin fails here).
        CHECK(pinnedSeen == pinnedLast.size());
        CHECK(pinnedFirstSeen == pinnedFirst.size());

        // The Logs group is one list: every row a checkbox. So is Testing tools where it holds more than one.
        const auto checkSortedSwitches = [&](fr::SettingGroup group) {
            std::vector<std::string_view> labels;

            for (const fr::SettingInfo* info : table) {
                if (fr::DisplayGroup(e, *info) == group) {
                    CHECK(info->type == fr::SettingType::Bool);
                    labels.push_back(labelOf(info));
                }
            }

            REQUIRE(!labels.empty());
            CHECK(std::is_sorted(labels.begin(), labels.end(),
                                 [](std::string_view a, std::string_view b) { return fr::LessNoCase(a, b); }));
            return labels.size();
        };
        CHECK(checkSortedSwitches(fr::SettingGroup::Logs) > 1);
        const size_t testing = checkSortedSwitches(fr::SettingGroup::Testing);

        if (e == fr::Edition::Randomizer)
            CHECK(testing > 1);
    }
}

TEST_CASE("settings table: the Randomizer's table is every row in table order") {
    const auto all = fr::AllSettings();
    const auto table = fr::SettingsTableFor(fr::Edition::Randomizer);
    REQUIRE(table.size() == all.size());

    for (size_t i = 0; i < all.size(); ++i) {
        CAPTURE(all[i].key);
        CHECK(table[i] == &all[i]);
        // Its labels and help are the rows' own.
        CHECK(fr::SettingLabel(fr::Edition::Randomizer, all[i]) == all[i].label);
        CHECK(fr::SettingHelp(fr::Edition::Randomizer, all[i]) == all[i].help);
        CHECK(fr::DisplayGroup(fr::Edition::Randomizer, all[i]) == all[i].group);
    }

    // The built edition (the Randomizer in the host tests) is the one SettingsTable and FindSetting use.
    CHECK(fr::SettingsTable().data() == table.data());
    CHECK(fr::FindSetting("dials") == fr::FindSettingIn(fr::Edition::Randomizer, "dials"));
}

TEST_CASE("settings table: Essentials holds exactly the rows of its feature groups") {
    const auto table = fr::SettingsTableFor(fr::Edition::Essentials);
    const std::set<const fr::SettingInfo*> held(table.begin(), table.end());
    // No row twice.
    CHECK(held.size() == table.size());

    for (const fr::SettingInfo& info : fr::AllSettings()) {
        CAPTURE(info.key);
        CHECK(held.contains(&info) == fr::EditionHas(fr::Edition::Essentials, fr::FeatureOfSetting(info)));
        CHECK((fr::FindSettingIn(fr::Edition::Essentials, info.key) == &info) == held.contains(&info));
    }

    // A randomizer row isn't found in Essentials.
    CHECK(fr::FindSettingIn(fr::Edition::Essentials, "random_loadout") == nullptr);
    CHECK(fr::FindSettingIn(fr::Edition::Essentials, "variant_force") == nullptr);
}

TEST_CASE("settings table: a QOL group's rows are the same rows in both editions") {
    size_t rows = 0;

    for (const fr::FeatureGroupInfo& group : fr::FeatureGroups()) {
        if (group.kind != fr::FeatureKind::QualityOfLife)
            continue;

        INFO(group.name);

        for (const std::string_view key : group.keys) {
            CAPTURE(key);
            const fr::SettingInfo* randomizer = fr::FindSettingIn(fr::Edition::Randomizer, key);
            const fr::SettingInfo* essentials = fr::FindSettingIn(fr::Edition::Essentials, key);
            REQUIRE(randomizer != nullptr);
            REQUIRE(essentials != nullptr);
            // One row, so one key, type and default: the ini text means the same in both. Essentials may offer
            // fewer choices (a subset holding the default, checked above), draw a choice as a checkbox and hang a
            // row under it (essentialsCheckbox, essentialsParent).
            CHECK(randomizer == essentials);
            ++rows;
        }
    }

    CHECK(rows > 0);
}

TEST_CASE("settings table: Essentials' sections and display groups") {
    using S = fr::SettingSection;
    using G = fr::SettingGroup;
    constexpr fr::Edition e = fr::Edition::Essentials;

    const auto sections = fr::SettingSectionsFor(e);

    // The groups the tab draws, section by section.
    std::vector<G> drawn;

    for (const S section : sections) {
        for (const G group : fr::SettingSectionGroups(e, section))
            drawn.push_back(group);
    }

    CHECK(drawn ==
          std::vector<G> {G::General, G::EssentialsWeapons, G::EssentialsMissions, G::Safehouse, G::Logs, G::Testing});

    // Every row's display group is one of them.
    for (const fr::SettingInfo* info : fr::SettingsTableFor(e)) {
        CAPTURE(info->key);
        CHECK(std::find(drawn.begin(), drawn.end(), fr::DisplayGroup(e, *info)) != drawn.end());
    }

    // Weapons, Missions & Objectives and Safehouse are each their section's one group: no sub-heading (Essentials is
    // flat). Advanced's groups (Logs, Testing tools) keep theirs.
    CHECK(fr::SettingGroupIsSection(e, G::EssentialsWeapons));
    CHECK(fr::SettingGroupIsSection(e, G::EssentialsMissions));
    CHECK(fr::SettingSectionGroups(e, S::Safehouse) == std::vector<G> {G::Safehouse});
    CHECK(fr::SettingGroupIsSection(e, G::Safehouse));
    CHECK_FALSE(fr::SettingGroupIsSection(e, G::Logs));
    CHECK_FALSE(fr::SettingGroupIsSection(e, G::Testing));
    CHECK(!fr::SettingSectionIntro(e, S::Weapons).empty());
    CHECK(!fr::SettingSectionIntro(e, S::MissionsObjectives).empty());

    // The Randomizer never shows the Essentials groups.
    for (const fr::SettingInfo* info : fr::SettingsTableFor(fr::Edition::Randomizer)) {
        CAPTURE(info->key);
        CHECK(fr::DisplayGroup(fr::Edition::Randomizer, *info) != G::EssentialsWeapons);
        CHECK(fr::DisplayGroup(fr::Edition::Randomizer, *info) != G::EssentialsMissions);
    }

    CHECK(fr::SettingSectionGroups(fr::Edition::Randomizer, S::Weapons).empty());
    CHECK(fr::SettingSectionGroups(fr::Edition::Randomizer, S::MissionsObjectives).empty());
}

TEST_CASE("settings table: Essentials orders each section A-Z with children under their parent") {
    constexpr fr::Edition e = fr::Edition::Essentials;
    const auto labelsOf = [](fr::SettingGroup group) {
        std::vector<std::string_view> labels;

        for (const fr::SettingInfo* info : fr::SettingsTableFor(e)) {
            if (fr::DisplayGroup(e, *info) == group)
                labels.push_back(fr::SettingLabel(e, *info));
        }

        return labels;
    };

    const std::vector<std::string_view> weapons = labelsOf(fr::SettingGroup::EssentialsWeapons);
    CHECK(weapons ==
          std::vector<std::string_view> {
              "Free coin (bird's nest)", "Free fish (fishing)", "Free lethal poison (shack distilled mushroom)",
              "Free makeshift explosive (garage explosive bench)", "Holsterable mace", "Label NPCs' new items",
              "Label range", "Also label keys", "Long melee weapons fit in a briefcase",
              "Rusty nails when you bring no lockpick", "Rusty nails given",
              "Show notification when picking up an unowned weapon or tool", "Sniper rifles legal where guns are"});

    const std::vector<std::string_view> missions = labelsOf(fr::SettingGroup::EssentialsMissions);
    CHECK(missions == std::vector<std::string_view> {"Emetic poison: sick NPCs go where you can kill them",
                                                     "Emetic poison: how strongly they prefer those places",
                                                     "Fix Arrange Meeting", "Mark suspects' looks in the camera",
                                                     "Skip the penalty for deaths you didn't cause",
                                                     "Small supplier zone"});

    const std::vector<std::string_view> safehouse = labelsOf(fr::SettingGroup::Safehouse);
    CHECK(safehouse == std::vector<std::string_view> {"Bird's nest coin always spawns", "Scripted fishing catches"});
}

TEST_CASE("settings table: Essentials names its own log rows and log file") {
    // The log rows that name randomizer features read differently in Essentials; the rest read the same.
    const fr::SettingInfo* weapons = fr::FindSettingIn(fr::Edition::Essentials, "log_weapons");
    const fr::SettingInfo* supplier = fr::FindSettingIn(fr::Edition::Essentials, "log_supplier_crates");
    const fr::SettingInfo* safehouse = fr::FindSettingIn(fr::Edition::Essentials, "log_safehouse");
    REQUIRE(weapons != nullptr);
    REQUIRE(supplier != nullptr);
    REQUIRE(safehouse != nullptr);
    CHECK(fr::SettingLabel(fr::Edition::Essentials, *weapons) != fr::SettingLabel(fr::Edition::Randomizer, *weapons));
    CHECK(fr::SettingHelp(fr::Edition::Essentials, *weapons) != fr::SettingHelp(fr::Edition::Randomizer, *weapons));
    CHECK(fr::SettingLabel(fr::Edition::Essentials, *weapons).find("rarit") == std::string_view::npos);
    CHECK(fr::SettingLabel(fr::Edition::Essentials, *supplier).find("crate") == std::string_view::npos);
    CHECK(fr::SettingLabel(fr::Edition::Essentials, *safehouse) ==
          fr::SettingLabel(fr::Edition::Randomizer, *safehouse));

    // The NPC item labels probe names the log row its lines go to, as each edition labels it.
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const fr::SettingInfo* probe = fr::FindSettingIn(e, "probe_npc_item_labels_all");
        const fr::SettingInfo* loadout = fr::FindSettingIn(e, "log_loadout");
        REQUIRE(probe != nullptr);
        REQUIRE(loadout != nullptr);
        CHECK(fr::SettingHelp(e, *probe).find(fr::SettingLabel(e, *loadout)) != std::string_view::npos);
        const std::string_view otherLabel = fr::SettingLabel(fr::OtherEdition(e), *loadout);
        CHECK(fr::SettingHelp(e, *probe).find(otherLabel) == std::string_view::npos);
    }

    // The Logs intro names each edition's own log file.
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const std::string file = std::string(fr::EditionOf(e).modName) + ".log";
        CHECK(fr::SettingGroupIntro(e, fr::SettingGroup::Logs).find(file) != std::string_view::npos);
        const std::string other = std::string(fr::EditionOf(fr::OtherEdition(e)).modName) + ".log";
        CHECK(fr::SettingGroupIntro(e, fr::SettingGroup::Logs).find(other) == std::string_view::npos);
    }

    // Essentials has no loadouts or campaigns, so its Logs intro doesn't warn about them.
    const std::string_view essentialsIntro = fr::SettingGroupIntro(fr::Edition::Essentials, fr::SettingGroup::Logs);
    const std::string_view randomizerIntro = fr::SettingGroupIntro(fr::Edition::Randomizer, fr::SettingGroup::Logs);
    CHECK(essentialsIntro.find("loadout") == std::string_view::npos);
    CHECK(essentialsIntro.find("campaign") == std::string_view::npos);
    CHECK(randomizerIntro.find("loadouts") != std::string_view::npos);
    CHECK(randomizerIntro.find("campaign seeds") != std::string_view::npos);
}

TEST_CASE("settings table: a choice resolves to the edition's spelling, or falls back to the default") {
    const fr::SettingInfo* grant = fr::FindSettingIn(fr::Edition::Randomizer, "lockpick_grant");
    REQUIRE(grant != nullptr);

    // Essentials has no slow lockpick: it falls back to the default.
    const fr::ResolvedChoice essentialsSlow = fr::ResolveChoice(fr::Edition::Essentials, *grant, "slow_lockpick");
    CHECK(essentialsSlow.fellBack);
    CHECK(essentialsSlow.value == grant->def);

    // The Randomizer keeps it, spelled as the table spells it.
    const fr::ResolvedChoice randomizerSlow = fr::ResolveChoice(fr::Edition::Randomizer, *grant, " SLOW_Lockpick ");
    CHECK_FALSE(randomizerSlow.fellBack);
    CHECK(randomizerSlow.value == "slow_lockpick");

    // A choice both editions have resolves the same in each.
    for (const fr::Edition e : {fr::Edition::Randomizer, fr::Edition::Essentials}) {
        CAPTURE(e);
        const fr::ResolvedChoice off = fr::ResolveChoice(e, *grant, "Off");
        CHECK_FALSE(off.fellBack);
        CHECK(off.value == "off");

        // Text that is no choice at all: the default.
        const fr::ResolvedChoice garbage = fr::ResolveChoice(e, *grant, "spoon");
        CHECK(garbage.fellBack);
        CHECK(garbage.value == grant->def);
    }
}

TEST_CASE("settings table: Essentials draws the lockpick grant as a checkbox over its nail count") {
    using E = fr::Edition;
    const fr::SettingInfo* grant = fr::FindSettingIn(E::Essentials, "lockpick_grant");
    const fr::SettingInfo* nails = fr::FindSettingIn(E::Essentials, "lockpick_nails");
    REQUIRE(grant != nullptr);
    REQUIRE(nails != nullptr);

    // The Randomizer keeps its combo, and the nail count stands on its own there.
    CHECK_FALSE(fr::SettingIsCheckbox(E::Randomizer, *grant));
    CHECK(fr::SettingParent(E::Randomizer, *nails).empty());
    // Essentials: a checkbox, the nail count under it.
    CHECK(fr::SettingIsCheckbox(E::Essentials, *grant));
    CHECK(fr::SettingParent(E::Essentials, *nails) == "lockpick_grant");
    CHECK(IndexIn(E::Essentials, "lockpick_nails") == IndexIn(E::Essentials, "lockpick_grant") + 1);

    // Checked is nails, unchecked off: the same ini text the Randomizer writes, so the settings copy reads it as is.
    CHECK(fr::SettingCheckedValue(E::Essentials, *grant, true) == "nails");
    CHECK(fr::SettingCheckedValue(E::Essentials, *grant, false) == "off");
    CHECK(fr::SettingChecked(E::Essentials, *grant, "nails"));
    CHECK(fr::SettingChecked(E::Essentials, *grant, " Nails "));
    CHECK_FALSE(fr::SettingChecked(E::Essentials, *grant, "off"));
    CHECK_FALSE(fr::SettingChecked(E::Essentials, *grant, "OFF"));
    // The default (nails) is checked.
    CHECK(fr::SettingChecked(E::Essentials, *grant, grant->def));

    // A hand-edited slow lockpick, or anything else Essentials doesn't offer, falls back to nails: checked, as the mod
    // gives nails for it.
    for (const std::string_view text : {"slow_lockpick", "spoon", ""}) {
        CAPTURE(text);
        CHECK(fr::SettingChecked(E::Essentials, *grant, text));
        CHECK(fr::ResolveChoice(E::Essentials, *grant, text).value == "nails");
    }

    // Each state round-trips through its text.
    for (const bool on : {false, true}) {
        CAPTURE(on);
        CHECK(fr::SettingChecked(E::Essentials, *grant, fr::SettingCheckedValue(E::Essentials, *grant, on)) == on);
    }

    // The nail count's help reads without the combo's "With Rusty nails" in Essentials; neither row's Essentials help
    // names the Randomizer's slow lockpick or its loadout's Lockpick first.
    for (const fr::SettingInfo* info : {grant, nails}) {
        CAPTURE(info->key);
        const std::string_view help = fr::SettingHelp(E::Essentials, *info);
        CHECK(help.find("Slow lockpick") == std::string_view::npos);
        CHECK(help.find("Lockpick first") == std::string_view::npos);
        CHECK(help.find("With Rusty nails") == std::string_view::npos);
    }
}

TEST_CASE("settings table: a switch's checkbox state and written text") {
    // Every Bool is a checkbox in both editions, its state its word and its text true / false.
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);

        for (const fr::SettingInfo* info : fr::SettingsTableFor(e)) {
            CAPTURE(info->key);

            if (info->type != fr::SettingType::Bool) {
                // Only an essentialsCheckbox choice is drawn as one, and only in Essentials.
                CHECK(fr::SettingIsCheckbox(e, *info) ==
                      (e == fr::Edition::Essentials && info->type == fr::SettingType::Choice &&
                       info->essentialsCheckbox));
                continue;
            }

            CHECK(fr::SettingIsCheckbox(e, *info));
            CHECK(fr::SettingCheckedValue(e, *info, true) == "true");
            CHECK(fr::SettingCheckedValue(e, *info, false) == "false");
            CHECK(fr::SettingChecked(e, *info, "yes"));
            CHECK_FALSE(fr::SettingChecked(e, *info, "Off"));
            CHECK(fr::SettingChecked(e, *info, "garbage") == fr::SettingBoolOr(*info, info->def));
        }
    }

    // A row without an Essentials parent of its own has the same parent in both editions.
    const fr::SettingInfo* range = fr::FindSettingIn(fr::Edition::Essentials, "npc_item_labels_range");
    REQUIRE(range != nullptr);
    CHECK(fr::SettingParent(fr::Edition::Essentials, *range) == "npc_item_labels");
    CHECK(fr::SettingParent(fr::Edition::Randomizer, *range) == "npc_item_labels");
}
