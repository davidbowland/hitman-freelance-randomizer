#include "doctest.h"

#include "Edition.h"
#include "LogTopics.h"
#include "QolLogTopics.h"
#include "RandomizerLogTopics.h"
#include "support/ModSettingsTestUtil.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using fr::test::SettingsOf;

namespace {

struct ModOrder {
    fr::Edition edition;
    std::vector<std::string> readOrder;
};

// The order each mod has always read its switches in (a new ini gets them in it).
std::vector<ModOrder> Mods() {
    return {
        {fr::Edition::Randomizer,
         {"log_missions", "log_loadout", "log_supplier_crates", "log_common_objectives", "log_prestige_cards",
          "log_map_variants", "log_targets", "log_door_locks", "log_weapons", "log_money", "log_ai_difficulty",
          "log_safehouse"}},
        {fr::Edition::Essentials,
         {"log_missions", "log_loadout", "log_supplier_crates", "log_prestige_cards", "log_weapons", "log_money",
          "log_ai_difficulty", "log_safehouse"}},
        {fr::Edition::Backup, {"log_missions"}},
        {fr::Edition::Footsteps, {"log_missions", "log_ai_difficulty"}},
        {fr::Edition::Timers, {"log_missions"}},
    };
}

// The Randomizer's topics: every one there is.
const std::vector<fr::LogTopic*>& AllTopics() {
    return SettingsOf(fr::Edition::Randomizer).topicsToShow;
}

// The topics are the program's own, so each test leaves them on, as it found them.
struct TopicsOnAgain {
    ~TopicsOnAgain() {
        for (fr::LogTopic* const topic : AllTopics())
            topic->Set(true);
    }
};

// An ini's switches, read as FreelancerMod::LoadBool does: a missing key is written with its default.
struct Ini {
    std::map<std::string, bool, std::less<>> values;
    std::vector<std::string> read;

    void Load(const fr::ModSettings& mod) {
        fr::LoadLogTopics(mod, [this](std::string_view key, bool def) {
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

    for (const ModOrder& mod : Mods()) {
        CAPTURE(static_cast<int>(mod.edition));
        Ini ini;
        ini.Load(SettingsOf(mod.edition));
        CHECK(ini.read == mod.readOrder);
        // A new ini turns no topic off.
        CHECK(fr::LogTopicsOff(AllTopics()).empty());
    }
}

TEST_CASE("log topics: a switch that is off in the ini silences only its topic, until it is on again") {
    const TopicsOnAgain restore;

    for (const ModOrder& mod : Mods()) {
        CAPTURE(static_cast<int>(mod.edition));

        for (const std::string& key : mod.readOrder) {
            CAPTURE(key);
            Ini ini;
            ini.values[key] = false;
            ini.Load(SettingsOf(mod.edition));
            CHECK(fr::LogTopicsOff(AllTopics()) == key);

            ini.values[key] = true;
            ini.Load(SettingsOf(mod.edition));
            CHECK(fr::LogTopicsOff(AllTopics()).empty());
        }
    }
}

TEST_CASE("log topics: a switch the mod has no row for is ignored") {
    const TopicsOnAgain restore;
    Ini ini;
    ini.values = {{"log_loadout", false}, {"log_ai_difficulty", false}};
    // Backup Investigations has neither row, so it leaves both alone even when its list names them.
    fr::ModSettings mod = SettingsOf(fr::Edition::Backup);
    mod.topicsToLoad = {&fr::topics::Missions, &fr::topics::Loadout, &fr::topics::AiDifficulty};
    ini.Load(mod);
    CHECK(ini.read == std::vector<std::string> {"log_missions"});
    CHECK(fr::topics::Loadout.On());
    CHECK(fr::topics::AiDifficulty.On());
}

TEST_CASE("log topics: each mod lists every topic of its Logs rows") {
    for (const fr::Edition e : fr::test::kEditions) {
        CAPTURE(static_cast<int>(e));
        std::multiset<std::string_view> rows, listed;

        for (const fr::SettingInfo* info : fr::SettingGroupRows(SettingsOf(e), fr::groups::Logs))
            rows.insert(info->key);

        for (const fr::LogTopic* const topic : SettingsOf(e).topicsToShow)
            listed.insert(topic->Key());

        CHECK(listed == rows);
    }
}

TEST_CASE("log topics: the switches that are off are listed in the Randomizer's display order") {
    const TopicsOnAgain restore;

    for (fr::LogTopic* const topic : SettingsOf(fr::Edition::Randomizer).topicsToLoad)
        topic->Set(false);

    fr::topics::SafeSpots.Set(false);
    CHECK(fr::LogTopicsOff(AllTopics()) ==
          "log_missions, log_loadout, log_supplier_crates, log_weapons, log_map_variants, log_safe_spots, "
          "log_door_locks, log_targets, log_ai_difficulty, log_common_objectives, log_prestige_cards, log_money, "
          "log_safehouse");
}

TEST_CASE("log topics: every Logs row is the switch of a topic its mod reads, and starts as the topic does") {
    const TopicsOnAgain restore;

    for (const ModOrder& mod : Mods()) {
        CAPTURE(static_cast<int>(mod.edition));
        Ini ini;
        ini.Load(SettingsOf(mod.edition));
        std::set<std::string> read(ini.read.begin(), ini.read.end());

        // The Randomizer reads this one with the safe spot log.
        if (mod.edition == fr::Edition::Randomizer)
            read.emplace(fr::topics::SafeSpots.Key());

        std::set<std::string> rows;

        for (const fr::SettingInfo* info : SettingsOf(mod.edition).rows) {
            // The probe_* rows, no topics, are in Testing tools (see below).
            if (!fr::test::ShowsUnder(SettingsOf(mod.edition), *info, fr::groups::Logs))
                continue;

            CAPTURE(info->key);
            rows.emplace(info->key);
            CHECK(info->type == fr::SettingType::Bool);
            // What the loader writes to an ini without the key; the safe spot log isn't loaded here.
            const auto written = ini.values.find(info->key);
            CHECK(fr::ParseSettingBool(info->def) ==
                  (written != ini.values.end() ? written->second : fr::LogTopic::kOnByDefault));
        }

        CHECK(rows == read);
    }
}

TEST_CASE("log topics: the probe_* rows are on/off switches in Testing tools, and none is a log topic") {
    std::set<std::string_view> topicKeys;

    for (const fr::LogTopic* const topic : AllTopics())
        topicKeys.insert(topic->Key());

    size_t probes = 0;

    for (const fr::SettingInfo* info : fr::BuiltSettings().rows) {
        if (info->key.substr(0, 6) != "probe_")
            continue;

        ++probes;
        CAPTURE(info->key);
        CHECK(fr::test::ShowsUnder(fr::BuiltSettings(), *info, fr::groups::Testing));
        CHECK(info->type == fr::SettingType::Bool);
        CHECK_FALSE(topicKeys.contains(info->key));
    }

    CHECK(probes > 0);
}
