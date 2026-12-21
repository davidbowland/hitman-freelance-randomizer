#include "doctest.h"

#include "Config.h"
#include "LogTopics.h"
#include "SettingsTable.h"

#include <set>
#include <string_view>
#include <vector>

TEST_CASE("log topics: one Logs row per topic") {
    std::vector<std::string_view> rows;

    for (const fr::SettingInfo* info : fr::SettingsTable()) {
        // Every Logs row is a topic's switch; the probe_* rows, no topics, are in Testing tools (see below).
        if (info->group == fr::SettingGroup::Logs)
            rows.push_back(info->key);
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

TEST_CASE("log topics: AllLogTopics holds every topic but Count") {
    // Every topic is one of its own: no two topics share a key, and none is Count.
    CHECK(fr::AllLogTopics().size() == fr::kLogTopicCount);

    for (const fr::LogTopic topic : fr::AllLogTopics())
        CHECK(topic != fr::LogTopic::Count);
}

TEST_CASE("log topics: the probe_* rows are on/off switches in Testing tools, and none is a log topic") {
    std::vector<std::string_view> probes;

    for (const fr::SettingInfo* info : fr::SettingsTable()) {
        if (info->key.substr(0, 6) == "probe_") {
            CHECK(info->group == fr::SettingGroup::Testing);
            probes.push_back(info->key);
        }
    }

    REQUIRE(!probes.empty());

    std::set<std::string_view> topicKeys;

    for (const fr::LogTopic topic : fr::AllLogTopics())
        topicKeys.insert(fr::LogTopicKey(topic));

    for (const std::string_view key : probes) {
        const fr::SettingInfo* info = fr::FindSetting(key);
        REQUIRE(info != nullptr);
        CAPTURE(key);
        CHECK(info->type == fr::SettingType::Bool);
        CHECK_FALSE(topicKeys.contains(key));
    }
}

TEST_CASE("log topics: every topic is in AllLogTopics once, in the enum's order") {
    size_t i = 0;

    for (const fr::LogTopic topic : fr::AllLogTopics())
        CHECK(static_cast<size_t>(topic) == i++);
}
