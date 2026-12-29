#include "doctest.h"

#include "Edition.h"
#include "LogTopics.h"
#include "RandomizerLogTopics.h"
#include "SettingsTable.h"

#include <functional>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct ModTopics {
    fr::Edition edition;
    std::span<fr::LogTopic* const> topics;
    std::vector<std::string> readOrder;
};

// Each mod with the topics it loads, and the order it has always read their switches (a new ini gets them in it).
std::vector<ModTopics> Mods() {
    return {
        {fr::Edition::Randomizer,
         fr::RandomizerLogTopicsToLoad(),
         {"log_missions", "log_loadout", "log_supplier_crates", "log_common_objectives", "log_prestige_cards",
          "log_map_variants", "log_targets", "log_door_locks", "log_weapons", "log_money", "log_ai_difficulty",
          "log_safehouse"}},
        {fr::Edition::Essentials,
         fr::SharedLogTopics(),
         {"log_missions", "log_loadout", "log_supplier_crates", "log_prestige_cards", "log_weapons", "log_money",
          "log_ai_difficulty", "log_safehouse"}},
        {fr::Edition::Backup, fr::SharedLogTopics(), {"log_missions"}},
        {fr::Edition::Footsteps, fr::SharedLogTopics(), {"log_missions", "log_ai_difficulty"}},
    };
}

// The topics are the program's own, so each test leaves them on, as it found them.
struct TopicsOnAgain {
    ~TopicsOnAgain() {
        for (fr::LogTopic* const topic : fr::RandomizerLogTopicsToShow())
            topic->Set(true);
    }
};

// An ini's switches, read as FreelancerMod::LoadBool does: a missing key is written with its default.
struct Ini {
    std::map<std::string, bool, std::less<>> values;
    std::vector<std::string> read;

    void Load(const ModTopics& mod) {
        fr::LoadLogTopics(mod.topics, mod.edition, [this](std::string_view key, bool def) {
            read.emplace_back(key);
            return values.emplace(key, def).first->second;
        });
    }
};

} // namespace

TEST_CASE("log topics: a topic is on until it is set off") {
    fr::LogTopic topic {"log_something"};
    CHECK(topic.On());
    topic.Set(false);
    CHECK_FALSE(topic.On());
    topic.Set(true);
    CHECK(topic.On());
}

TEST_CASE("log topics: each mod reads the switches it has rows for, in its order") {
    const TopicsOnAgain restore;

    for (const ModTopics& mod : Mods()) {
        CAPTURE(static_cast<int>(mod.edition));
        Ini ini;
        ini.Load(mod);
        CHECK(ini.read == mod.readOrder);
        // A new ini turns no topic off.
        CHECK(fr::LogTopicsOff(fr::RandomizerLogTopicsToShow()).empty());
    }
}

TEST_CASE("log topics: a switch that is off in the ini silences only its topic, until it is on again") {
    const TopicsOnAgain restore;

    for (const ModTopics& mod : Mods()) {
        CAPTURE(static_cast<int>(mod.edition));

        for (const std::string& key : mod.readOrder) {
            CAPTURE(key);
            Ini ini;
            ini.values[key] = false;
            ini.Load(mod);
            CHECK(fr::LogTopicsOff(fr::RandomizerLogTopicsToShow()) == key);

            ini.values[key] = true;
            ini.Load(mod);
            CHECK(fr::LogTopicsOff(fr::RandomizerLogTopicsToShow()).empty());
        }
    }
}

TEST_CASE("log topics: a switch the mod has no row for is ignored") {
    const TopicsOnAgain restore;
    Ini ini;
    ini.values = {{"log_loadout", false}, {"log_ai_difficulty", false}};
    ini.Load({fr::Edition::Backup, fr::SharedLogTopics(), {}});
    CHECK(fr::topics::Loadout.On());
    CHECK(fr::topics::AiDifficulty.On());
}

TEST_CASE("log topics: the switches that are off are listed in the Randomizer's display order") {
    const TopicsOnAgain restore;

    for (fr::LogTopic* const topic : fr::RandomizerLogTopicsToLoad())
        topic->Set(false);

    fr::topics::SafeSpots.Set(false);
    CHECK(fr::LogTopicsOff(fr::RandomizerLogTopicsToShow()) ==
          "log_missions, log_loadout, log_supplier_crates, log_weapons, log_map_variants, log_safe_spots, "
          "log_door_locks, log_targets, log_ai_difficulty, log_common_objectives, log_prestige_cards, log_money, "
          "log_safehouse");
}

TEST_CASE("log topics: every Logs row is the switch of a topic its mod reads, and starts as the topic does") {
    const TopicsOnAgain restore;

    for (const ModTopics& mod : Mods()) {
        CAPTURE(static_cast<int>(mod.edition));
        Ini ini;
        ini.Load(mod);
        std::set<std::string> read(ini.read.begin(), ini.read.end());

        // The Randomizer reads this one with the safe spot log.
        if (mod.edition == fr::Edition::Randomizer)
            read.emplace(fr::topics::SafeSpots.Key());

        std::set<std::string> rows;

        for (const fr::SettingInfo* info : fr::SettingsTableFor(mod.edition)) {
            // The probe_* rows, no topics, are in Testing tools (see below).
            if (info->group != fr::SettingGroup::Logs)
                continue;

            CAPTURE(info->key);
            rows.emplace(info->key);
            CHECK(info->type == fr::SettingType::Bool);
            CHECK(fr::ParseSettingBool(info->def) == fr::LogTopic(info->key).On());
        }

        CHECK(rows == read);
    }
}

TEST_CASE("log topics: the probe_* rows are on/off switches in Testing tools, and none is a log topic") {
    std::set<std::string_view> topicKeys;

    for (const fr::LogTopic* const topic : fr::RandomizerLogTopicsToShow())
        topicKeys.insert(topic->Key());

    size_t probes = 0;

    for (const fr::SettingInfo* info : fr::SettingsTable()) {
        if (info->key.substr(0, 6) != "probe_")
            continue;

        ++probes;
        CAPTURE(info->key);
        CHECK(info->group == fr::SettingGroup::Testing);
        CHECK(info->type == fr::SettingType::Bool);
        CHECK_FALSE(topicKeys.contains(info->key));
    }

    CHECK(probes > 0);
}
