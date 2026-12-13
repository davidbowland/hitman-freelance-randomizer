#include "doctest.h"

#include "Config.h"
#include "LogTopics.h"
#include "SettingsTable.h"

#include <set>
#include <string_view>
#include <vector>

TEST_CASE("log topics: one Logs row per topic") {
    std::vector<std::string_view> rows;

    for (const fr::SettingInfo& info : fr::SettingsTable()) {
        // Every Logs row is a topic's switch; the probe_* rows, no topics, are in Testing tools (see below).
        if (info.group == fr::SettingGroup::Logs)
            rows.push_back(info.key);
    }

    std::vector<std::string_view> topics;

    for (const fr::LogTopic topic : fr::AllLogTopics())
        topics.push_back(fr::LogTopicKey(topic));

    CHECK(topics.size() == fr::kLogTopicCount);
    // The rows go A-Z by label (test_settings_table), not in the topics' order.
    CHECK(std::set<std::string_view>(rows.begin(), rows.end()) ==
          std::set<std::string_view>(topics.begin(), topics.end()));
    CHECK(rows.size() == topics.size());
    CHECK(std::set<std::string_view>(topics.begin(), topics.end()).size() == topics.size());

    for (const fr::LogTopic topic : fr::AllLogTopics()) {
        const fr::SettingInfo* info = fr::FindSetting(fr::LogTopicKey(topic));
        REQUIRE(info != nullptr);
        CAPTURE(info->key);
        CHECK(info->type == fr::SettingType::Bool);
        // The switch Config holds for the topic is the row's.
        CHECK(fr::SettingBoolOr(*info, "") == fr::LogTopicSwitch(fr::Config {}, topic));
    }
}

TEST_CASE("log topics: every log (log_*) is on by default") {
    for (const fr::LogTopic topic : fr::AllLogTopics()) {
        const std::string_view key = fr::LogTopicKey(topic);
        CAPTURE(key);
        CHECK(key.substr(0, 4) == "log_");
        CHECK(fr::LogTopicSwitch(fr::Config {}, topic));
        CHECK(fr::FindSetting(key)->def == "true");
    }
}

TEST_CASE("log topics: ApplyLogTopics sets each topic from its switch") {
    fr::Config config;
    config.logMapVariants = false;
    config.logSafehouse = false;
    fr::ApplyLogTopics(config);

    CHECK_FALSE(fr::LogTopicOn(fr::LogTopic::MapVariants));
    CHECK_FALSE(fr::LogTopicOn(fr::LogTopic::Safehouse));
    CHECK(fr::LogTopicOn(fr::LogTopic::Loadout));
    CHECK(fr::LogTopicOn(fr::LogTopic::SupplierCrates));

    // Back to the defaults for the other tests.
    fr::ApplyLogTopics(fr::Config {});
    CHECK(fr::LogTopicOn(fr::LogTopic::MapVariants));
    CHECK(fr::LogTopicOn(fr::LogTopic::Safehouse));
    CHECK(fr::LogTopicOn(fr::LogTopic::SafeSpots));
}

TEST_CASE("log topics: every Logs row is a plain switch that writes to the log file") {
    for (const fr::LogTopic topic : fr::AllLogTopics()) {
        const fr::SettingInfo* info = fr::FindSetting(fr::LogTopicKey(topic));
        REQUIRE(info != nullptr);
        CAPTURE(info->key);
        CHECK(info->label.substr(0, 5) == "Log: ");
        CHECK(info->help.find("to the log file, for troubleshooting.") != std::string_view::npos);
    }

    // Every topic is one of its own: no two topics share a key, and none is Count.
    CHECK(fr::AllLogTopics().size() == fr::kLogTopicCount);

    for (const fr::LogTopic topic : fr::AllLogTopics())
        CHECK(topic != fr::LogTopic::Count);
}

TEST_CASE("log topics: the probes are no topics: Testing tools rows, off by default") {
    std::vector<std::string_view> others;

    for (const fr::SettingInfo& info : fr::SettingsTable()) {
        if (info.key.substr(0, 6) == "probe_") {
            CHECK(info.group == fr::SettingGroup::Testing);
            others.push_back(info.key);
        }
    }

    // A-Z by label (test_settings_table checks the order).
    REQUIRE(others == std::vector<std::string_view> {"probe_npc_item_labels_all", "probe_roles", "probe_blend_start",
                                                     "probe_hero_spawn", "probe_effective_values"});

    for (const std::string_view key : others) {
        const fr::SettingInfo* info = fr::FindSetting(key);
        REQUIRE(info != nullptr);
        CAPTURE(key);
        CHECK(info->type == fr::SettingType::Bool);
        CHECK(info->def == std::string_view("false"));
        CHECK(info->help.find("to the log") != std::string_view::npos);
    }

    CHECK_FALSE(fr::Config {}.probeRoles);
    CHECK_FALSE(fr::Config {}.probeEffectiveValues);
    CHECK_FALSE(fr::Config {}.probeBlendStart);
    CHECK_FALSE(fr::Config {}.probeHeroSpawn);
    CHECK_FALSE(fr::Config {}.probeNpcItemLabelsAll);
    // The item labels check says it overrides the labels' own switch and names its log lines.
    const fr::SettingInfo* labels = fr::FindSetting("probe_npc_item_labels_all");
    CHECK(labels->help.find("even with Label NPCs' new items off") != std::string_view::npos);
    CHECK(labels->help.find("npc labels:") != std::string_view::npos);

    // The NPC movement recorder says what it writes, the variant and crate spot lines included.
    const fr::SettingInfo* roles = fr::FindSetting("probe_roles");
    CHECK(roles->label == "Record NPC movement (for mapping new variants)");
    CHECK(roles->help.find("variant spot:") != std::string_view::npos);
    CHECK(roles->help.find("crate spot:") != std::string_view::npos);
    CHECK(fr::FindSetting("probe_effective_values")->label == "Verify the AI uses the mod's difficulty");
    // The blend start probe names its lines.
    const fr::SettingInfo* blend = fr::FindSetting("probe_blend_start");
    CHECK(blend->label == "Start at each blend spot in turn");
    CHECK(blend->help.find("blend probe:") != std::string_view::npos);
    // So does the spawn probe.
    CHECK(fr::FindSetting("probe_hero_spawn")->help.find("spawn probe:") != std::string_view::npos);
}

TEST_CASE("log topics: every topic is in AllLogTopics once, in the enum's order") {
    size_t i = 0;

    for (const fr::LogTopic topic : fr::AllLogTopics())
        CHECK(static_cast<size_t>(topic) == i++);
}
