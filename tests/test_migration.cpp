#include "doctest.h"

#include "Edition.h"
#include "Investigations.h"
#include "Migration.h"
#include "SettingsTable.h"
#include "support/ModSettingsTestUtil.h"

#include <algorithm>
#include <initializer_list>
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using fr::test::SettingsOf;

namespace {

using fr::CopyOutcome;
using fr::MigrationNotice;
using fr::MigrationNoticeState;

const fr::SettingsSnapshot kNoSnapshot;
constexpr std::array kSmallEditions {fr::Edition::Backup, fr::Edition::Footsteps, fr::Edition::Timers};
// PlanSmallCopy's p_Loaded: in the SDK's mod list, or out of it.
constexpr bool kLoaded = true;
constexpr bool kRemoved = false;
// PlanSmallCopy's p_Randomizer: no value of its own, so every row at its default.
const fr::SettingLookup kRandomizerDefaults = [](std::string_view) { return std::string(); };

// The value the plan writes for p_Key, or empty when it doesn't write it.
std::optional<std::string> Written(const fr::SettingsCopyPlan& p_Plan, const std::string& p_Key) {
    std::optional<std::string> s_Value;
    int s_Count = 0;

    for (const auto& [s_Key, s_Text] : p_Plan.write) {
        if (s_Key == p_Key) {
            s_Value = s_Text;
            ++s_Count;
        }
    }

    CHECK(s_Count <= 1);
    return s_Value;
}

// The value the plan writes to p_Key's snapshot line, or empty when it doesn't write it.
std::optional<std::string> Snapshotted(const fr::SettingsCopyPlan& p_Plan, const std::string& p_Key) {
    const std::string s_Line = fr::SnapshotKey(p_Key);

    for (const auto& [s_Key, s_Text] : p_Plan.snapshotWrite) {
        if (s_Key == s_Line)
            return s_Text;
    }

    return std::nullopt;
}

bool Lists(const std::vector<std::string>& p_Keys, const std::string& p_Key) {
    return std::find(p_Keys.begin(), p_Keys.end(), p_Key) != p_Keys.end();
}

// The Randomizer's [migration] section, as the glue keeps it: the plan's snapshot lines written over it.
using MigrationSection = std::map<std::string, std::string, std::less<>>;

void WriteSnapshot(MigrationSection& p_Migration, const fr::SettingsCopyPlan& p_Plan) {
    for (const auto& [s_Key, s_Value] : p_Plan.snapshotWrite)
        p_Migration.insert_or_assign(s_Key, s_Value);
}

// The snapshot as the glue reads it back: for each copyable row, the line at its SnapshotKey.
fr::SettingsSnapshot ReadSnapshot(const MigrationSection& p_Migration) {
    fr::SettingsSnapshot s_Snapshot;

    for (const fr::SettingInfo* s_Info : fr::CopyableSettings()) {
        if (const auto s_It = p_Migration.find(fr::SnapshotKey(s_Info->key)); s_It != p_Migration.end())
            s_Snapshot.emplace(std::string(s_Info->key), s_It->second);
    }

    return s_Snapshot;
}

// The plan turns the Randomizer's gear slots on with both ends at p_Slots, and never writes Essentials' own key.
void CheckGearSlotsWritten(const fr::SettingsCopyPlan& p_Plan, const std::string& p_Slots) {
    CHECK(Written(p_Plan, "random_gear_slots") == "true");
    CHECK(Written(p_Plan, "random_gear_slots_min") == p_Slots);
    CHECK(Written(p_Plan, "random_gear_slots_max") == p_Slots);
    CHECK_FALSE(Written(p_Plan, "gear_slots").has_value());
}

} // namespace

TEST_CASE("migration: IniSection reads one section as mINI does") {
    const std::string s_Ini = "; written by ZHMModSDK\n"
                              "[Updates]\n"
                              "last_version = 1.5.0\n"
                              "\n"
                              "[SETTINGS]\n"
                              "# a comment\n"
                              "; another comment\n"
                              "  Pickup_Notice   =   false  \n"
                              "\tlog_loadout\t=\ttrue\t\n"
                              "safehouse_coin = true\n"
                              "safehouse_coin = false\n"
                              "[other]\n"
                              "pickup_notice = true\n"
                              "[settings]\n"
                              "fishing_script = false\n";

    const auto s_Settings = fr::IniSection(s_Ini, "settings");

    CHECK(s_Settings.size() == 4);
    CHECK(s_Settings.at("pickup_notice") == "false");
    CHECK(s_Settings.at("log_loadout") == "true");
    // A later duplicate wins, and a section heading seen again adds to it.
    CHECK(s_Settings.at("safehouse_coin") == "false");
    CHECK(s_Settings.at("fishing_script") == "false");

    // The asked name's case doesn't matter either.
    const auto s_Updates = fr::IniSection(s_Ini, "UPDATES");
    const auto s_Other = fr::IniSection(s_Ini, "other");
    CHECK(s_Updates.size() == 1);
    CHECK(s_Updates.at("last_version") == "1.5.0");
    CHECK(s_Other.size() == 1);
    CHECK(s_Other.at("pickup_notice") == "true");
    CHECK(fr::IniSection(s_Ini, "missing").empty());
    CHECK(fr::IniSection("", "settings").empty());
}

TEST_CASE("migration: IniSection reads odd lines as mINI does") {
    const std::string s_Ini = "\xEF\xBB\xBF[ Settings ]\r\n"
                              "a line with no equals sign\r\n"
                              "update_channel =\r\n"
                              "k = a=b\r\n"
                              "PICKUP_NOTICE = false\r\n"
                              "log_weapons = true";

    const auto s_Settings = fr::IniSection(s_Ini, "settings");

    CHECK(s_Settings.size() == 4);
    CHECK(s_Settings.at("update_channel").empty());
    CHECK(s_Settings.at("k") == "a=b");
    CHECK(s_Settings.at("pickup_notice") == "false");
    // The last line has no line end; CRLF ends are trimmed from the others.
    CHECK(s_Settings.at("log_weapons") == "true");
    CHECK_FALSE(s_Settings.contains("a line with no equals sign"));
}

TEST_CASE("migration: CopyableSettings is Essentials' rows without enabled and the logs") {
    const std::vector<const fr::SettingInfo*> s_Rows = fr::CopyableSettings();
    const auto& s_Table = SettingsOf(fr::Edition::Essentials).rows;

    for (const fr::SettingInfo* s_Info : s_Table) {
        CAPTURE(s_Info->key);
        const bool s_Left = s_Info->key == "enabled" ||
                            fr::test::ShowsUnder(SettingsOf(fr::Edition::Essentials), *s_Info, fr::groups::Logs);
        CHECK((std::find(s_Rows.begin(), s_Rows.end(), s_Info) == s_Rows.end()) == s_Left);
    }

    for (const fr::SettingInfo* s_Info : s_Rows) {
        CAPTURE(s_Info->key);
        CHECK(std::find(s_Table.begin(), s_Table.end(), s_Info) != s_Table.end());
        // Copied under its own key, so the Randomizer has the row too; the gear slot number is converted instead.
        const bool s_Converted = s_Info->key == "gear_slots";
        CHECK((fr::FindSetting(SettingsOf(fr::Edition::Randomizer), s_Info->key) != nullptr) == !s_Converted);
    }
}

TEST_CASE("migration: SnapshotKey gives each copyable row its own [migration] line") {
    std::set<std::string> s_Keys;

    for (const fr::SettingInfo* s_Info : fr::CopyableSettings()) {
        CAPTURE(s_Info->key);
        const std::string s_Key = fr::SnapshotKey(s_Info->key);
        CHECK(s_Keys.insert(s_Key).second);
        // Never one of the notice's own lines.
        CHECK(s_Key != "notice");
        CHECK(s_Key != "notice_seen");
        // Nor the setting's own key: the snapshot lives beside, not over, the [settings] copy.
        CHECK(s_Key != s_Info->key);
    }
}

TEST_CASE("migration: PlanSettingsCopy with no snapshot copies Essentials' changed QOL values") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "enabled = true\n"
                                                             "pickup_notice = false\n"
                                                             "npc_item_labels_range = 35\n"
                                                             "update_channel = Beta\n",
                                                             kNoSnapshot);

    CHECK(s_Plan.essentialsOn);
    CHECK(s_Plan.write.size() == 3);
    CHECK(Written(s_Plan, "pickup_notice") == "false");
    CHECK(Written(s_Plan, "npc_item_labels_range") == "35");
    // Written as Essentials had it, not normalized.
    CHECK(Written(s_Plan, "update_channel") == "Beta");
    // `enabled` is each edition's own.
    CHECK_FALSE(Written(s_Plan, "enabled").has_value());
    CHECK_FALSE(Snapshotted(s_Plan, "enabled").has_value());
    CHECK(s_Plan.unknown.empty());
    CHECK(s_Plan.invalid.empty());

    // Each copied value gets its snapshot line, with the same text (every present row here is copied).
    CHECK(s_Plan.snapshotWrite.size() == s_Plan.write.size());

    for (const auto& [s_Key, s_Value] : s_Plan.write) {
        CAPTURE(s_Key);
        CHECK(Snapshotted(s_Plan, s_Key) == s_Value);
    }
}

TEST_CASE("migration: a timed objectives' key in Essentials' file is neither copied nor unknown") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "timed_objectives = false\n"
                                                             "timed_hide_and_seek = 60\n"
                                                             "pickup_notice = false\n",
                                                             kNoSnapshot);
    CHECK(s_Plan.write == std::vector<std::pair<std::string, std::string>> {{"pickup_notice", "false"}});
    CHECK(s_Plan.snapshotWrite.size() == 1);
    CHECK(s_Plan.unknown.empty());
}

TEST_CASE("migration: PlanSettingsCopy leaves the QOL log rows out") {
    // In Essentials a log row covers fewer features than the same key in the Randomizer, so a changed one isn't
    // copied (it could turn off Randomizer logging the player never chose to drop) and gets no snapshot line.
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "log_loadout = false\n"
                                                             "log_missions = false\n"
                                                             "pickup_notice = false\n",
                                                             kNoSnapshot);

    for (const char* s_Key : {"log_loadout", "log_missions"}) {
        CAPTURE(s_Key);
        CHECK_FALSE(Written(s_Plan, s_Key).has_value());
        CHECK_FALSE(Snapshotted(s_Plan, s_Key).has_value());
        CHECK_FALSE(Lists(s_Plan.unknown, s_Key));
        CHECK_FALSE(Lists(s_Plan.invalid, s_Key));
    }

    CHECK(s_Plan.write.size() == 1);
    CHECK(Written(s_Plan, "pickup_notice") == "false");
}

TEST_CASE("migration: an untouched gear slot slider copies nothing") {
    // Essentials writes the default itself; the line only records it.
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\ngear_slots = 15\n", kNoSnapshot);

    CHECK(s_Plan.write.empty());
    CHECK(Snapshotted(s_Plan, "gear_slots") == "15");
}

TEST_CASE("migration: a gear slot number is copied as both ends of the Randomizer's range, turned on") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\ngear_slots = 20\n", kNoSnapshot);

    CheckGearSlotsWritten(s_Plan, "20");
    CHECK(s_Plan.write.size() == 3);
    // Written one at a time: the checkbox only once the range is right.
    CHECK(s_Plan.write.back().first == "random_gear_slots");
    CHECK(Snapshotted(s_Plan, "gear_slots") == "20");
    CHECK(s_Plan.unknown.empty());
    CHECK(s_Plan.invalid.empty());

    // From one number to another.
    CheckGearSlotsWritten(fr::PlanSettingsCopy("[settings]\ngear_slots = 12\n", {{"gear_slots", "20"}}), "12");
}

TEST_CASE("migration: the gear slot slider back at 15 copies only the Randomizer's checkbox, off") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\ngear_slots = 15\n", {{"gear_slots", "20"}});

    // The Randomizer's range stays as the player has it.
    CHECK(s_Plan.write.size() == 1);
    CHECK(Written(s_Plan, "random_gear_slots") == "false");
    CHECK(Snapshotted(s_Plan, "gear_slots") == "15");
}

TEST_CASE("migration: a gear slot number outside the slider's range is copied as the nearest end") {
    CheckGearSlotsWritten(fr::PlanSettingsCopy("[settings]\ngear_slots = 99\n", kNoSnapshot), "30");
    CheckGearSlotsWritten(fr::PlanSettingsCopy("[settings]\ngear_slots = 1\n", kNoSnapshot), "5");
    // More than an int holds.
    CheckGearSlotsWritten(fr::PlanSettingsCopy("[settings]\ngear_slots = 1e12\n", kNoSnapshot), "30");
}

TEST_CASE("migration: a number outside its slider's range is copied and snapshotted as the nearest end") {
    using Write = std::vector<std::pair<std::string, std::string>>;

    for (const auto& [s_Text, s_Copied] : {std::pair {"99", "50"}, std::pair {"-3", "5"}, std::pair {"1e12", "50"}}) {
        CAPTURE(s_Text);
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy(
            "[settings]\nnpc_item_labels_range = " + std::string(s_Text) + "\n", {{"npc_item_labels_range", "20"}});
        CHECK(s_Plan.write == Write {{"npc_item_labels_range", s_Copied}});
        CHECK(s_Plan.snapshotWrite == Write {{fr::SnapshotKey("npc_item_labels_range"), s_Copied}});
        CHECK(s_Plan.invalid.empty());
    }

    const std::string s_Chance = "[settings]\nbackup_guard_chance = -20\n";
    const std::string s_ChanceLine = fr::SmallSnapshotKey(fr::Edition::Backup, "backup_guard_chance");
    const fr::SmallCopyPlan s_Small =
        fr::PlanSmallCopy(fr::Edition::Backup, s_Chance, kNoSnapshot, false, kRemoved, kRandomizerDefaults);
    CHECK(s_Small.write == Write {{"backup_guard_chance", "0"}});
    CHECK(s_Small.snapshotWrite == Write {{s_ChanceLine, "0"}});

    // An earlier release's copy, seeded with the mod still on: the line alone.
    const fr::SmallCopyPlan s_Seeded =
        fr::PlanSmallCopy(fr::Edition::Backup, s_Chance, kNoSnapshot, true, kLoaded, kRandomizerDefaults);
    CHECK(s_Seeded.write.empty());
    CHECK(s_Seeded.snapshotWrite == Write {{s_ChanceLine, "0"}});
}

TEST_CASE("migration: another mod bringing its own number into range is no change to copy") {
    // The last copy's line, from a release that kept the text as written; the mod's ini as it was, then corrected.
    for (const char* s_Text : {"99", "50"}) {
        CAPTURE(s_Text);
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy(
            "[settings]\nnpc_item_labels_range = " + std::string(s_Text) + "\n", {{"npc_item_labels_range", "99"}});
        CHECK(s_Plan.write.empty());
        CHECK(s_Plan.snapshotWrite.empty());
    }

    for (const char* s_Text : {"1e12", "100"}) {
        CAPTURE(s_Text);
        const fr::SmallCopyPlan s_Plan =
            fr::PlanSmallCopy(fr::Edition::Backup, "[settings]\nbackup_guard_chance = " + std::string(s_Text) + "\n",
                              {{"backup_guard_chance", "1e12"}}, false, kRemoved, kRandomizerDefaults);
        CHECK(s_Plan.write.empty());
        CHECK(s_Plan.snapshotWrite.empty());
    }

    // A change the player made after it is still copied.
    CHECK(Written(fr::PlanSettingsCopy("[settings]\nnpc_item_labels_range = 30\n", {{"npc_item_labels_range", "99"}}),
                  "npc_item_labels_range") == "30");
}

TEST_CASE("migration: a number in range is copied as written, off its step or oddly spelled") {
    for (const char* s_Text : {"33", "+30", "25.0"}) {
        CAPTURE(s_Text);
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy(
            "[settings]\nnpc_item_labels_range = " + std::string(s_Text) + "\n", {{"npc_item_labels_range", "20"}});
        CHECK(Written(s_Plan, "npc_item_labels_range") == s_Text);
        CHECK(Snapshotted(s_Plan, "npc_item_labels_range") == s_Text);
    }
}

TEST_CASE("migration: a copied gear slot number isn't copied again until it changes") {
    MigrationSection s_Migration;

    // Each change in turn, then the same settings again.
    for (const char* s_Slots : {"20", "99", "15", "8"}) {
        CAPTURE(s_Slots);
        const std::string s_Ini = "[settings]\ngear_slots = " + std::string(s_Slots) + "\n";
        const fr::SettingsCopyPlan s_First = fr::PlanSettingsCopy(s_Ini, ReadSnapshot(s_Migration));
        CHECK_FALSE(s_First.write.empty());
        WriteSnapshot(s_Migration, s_First);

        const fr::SettingsCopyPlan s_Second = fr::PlanSettingsCopy(s_Ini, ReadSnapshot(s_Migration));
        CHECK(s_Second.write.empty());
        CHECK(s_Second.snapshotWrite.empty());
    }
}

TEST_CASE("migration: a gear slot line gone from Essentials' settings changes nothing") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n", {{"gear_slots", "20"}});

    CHECK(s_Plan.write.empty());
    CHECK(s_Plan.snapshotWrite.empty());
}

TEST_CASE("migration: a gear slot value that isn't a number isn't copied") {
    for (const char* s_Bad : {"false", "true", "many", ""}) {
        CAPTURE(s_Bad);
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy(
            "[settings]\npickup_notice = false\ngear_slots = " + std::string(s_Bad) + "\n", {{"gear_slots", "20"}});
        CHECK(s_Plan.invalid == std::vector<std::string> {"gear_slots"});
        // The other settings are still copied.
        CHECK(s_Plan.write.size() == 1);
        CHECK(Written(s_Plan, "pickup_notice") == "false");
        CHECK_FALSE(Snapshotted(s_Plan, "gear_slots").has_value());
    }
}

TEST_CASE("migration: PlanSettingsCopy copies each changed QOL key once") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "safehouse_coin = true\n"
                                                             "fishing_script = false\n"
                                                             "safehouse_coin = false\n",
                                                             kNoSnapshot);

    CHECK(s_Plan.write.size() == 2);
    CHECK(Written(s_Plan, "safehouse_coin") == "false");
    CHECK(Written(s_Plan, "fishing_script") == "false");
    CHECK(s_Plan.snapshotWrite.size() == 2);
}

TEST_CASE("migration: PlanSettingsCopy with no snapshot leaves out values equal to the row's default") {
    // Essentials writes a default for every key it reads, so a default isn't the player's choice: copying it would
    // overwrite a value the player set in the Randomizer.
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "pickup_notice = true\n"
                                                             "safehouse_coin = True\n"
                                                             "fishing_script = 1\n"
                                                             "npc_item_labels_range = 20.0\n"
                                                             "update_channel = Stable\n"
                                                             "auto_update = no\n"
                                                             "npc_item_labels_keys = off\n",
                                                             kNoSnapshot);

    // Defaults, as written and spelled otherwise ("True", "1", "20.0", "Stable"): not copied, and not invalid. Each
    // still gets its snapshot line, as Essentials had it.
    for (const auto& [s_Key, s_Text] :
         std::initializer_list<std::pair<const char*, const char*>> {{"pickup_notice", "true"},
                                                                     {"safehouse_coin", "True"},
                                                                     {"fishing_script", "1"},
                                                                     {"npc_item_labels_range", "20.0"},
                                                                     {"update_channel", "Stable"},
                                                                     {"auto_update", "no"}}) {
        CAPTURE(s_Key);
        CHECK_FALSE(Written(s_Plan, s_Key).has_value());
        CHECK(Snapshotted(s_Plan, s_Key) == s_Text);
        CHECK_FALSE(Lists(s_Plan.invalid, s_Key));
    }

    // The one the player changed (default true).
    CHECK(s_Plan.write.size() == 1);
    CHECK(Written(s_Plan, "npc_item_labels_keys") == "off");
    CHECK(s_Plan.invalid.empty());
}

TEST_CASE("migration: PlanSettingsCopy copies a value just off the default") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\nnpc_item_labels_range = 25\n", kNoSnapshot);

    CHECK(Written(s_Plan, "npc_item_labels_range") == "25");
}

TEST_CASE("migration: PlanSettingsCopy compares with the snapshot by value") {
    const fr::SettingsSnapshot s_Snapshot {
        {"pickup_notice", "false"},
        {"npc_item_labels_range", "35"},
        {"update_channel", "beta"},
    };

    SUBCASE("a value equal to its snapshot line, spelled otherwise, isn't copied") {
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                                 "pickup_notice = False\n"
                                                                 "npc_item_labels_range = 35.0\n"
                                                                 "update_channel = BETA\n",
                                                                 s_Snapshot);
        CHECK(s_Plan.write.empty());
        CHECK(s_Plan.snapshotWrite.empty());
    }

    SUBCASE("a value changed since the snapshot is copied, including a change back to the default") {
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                                 "pickup_notice = true\n"
                                                                 "npc_item_labels_range = 40\n"
                                                                 "update_channel = beta\n",
                                                                 s_Snapshot);
        CHECK(s_Plan.write.size() == 2);
        // true is pickup_notice's default: with a snapshot of false, it is the player's change.
        CHECK(Written(s_Plan, "pickup_notice") == "true");
        CHECK(Snapshotted(s_Plan, "pickup_notice") == "true");
        CHECK(Written(s_Plan, "npc_item_labels_range") == "40");
        CHECK(Snapshotted(s_Plan, "npc_item_labels_range") == "40");
        CHECK_FALSE(Written(s_Plan, "update_channel").has_value());
    }

    SUBCASE("a row with no snapshot line compares with the default") {
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                                 "safehouse_coin = true\n"
                                                                 "fishing_script = false\n",
                                                                 s_Snapshot);
        CHECK(s_Plan.write.size() == 1);
        CHECK(Written(s_Plan, "fishing_script") == "false");
        // The default, not copied, still gets its line.
        CHECK(Snapshotted(s_Plan, "safehouse_coin") == "true");
        CHECK(Snapshotted(s_Plan, "fishing_script") == "false");
    }

    SUBCASE("a row Essentials' [settings] lacks is neither copied nor written to the snapshot") {
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\nsafehouse_coin = false\n", s_Snapshot);
        CHECK(s_Plan.write.size() == 1);
        CHECK(Written(s_Plan, "safehouse_coin") == "false");

        for (const char* s_Key : {"pickup_notice", "npc_item_labels_range", "update_channel"}) {
            CAPTURE(s_Key);
            CHECK_FALSE(Written(s_Plan, s_Key).has_value());
            CHECK_FALSE(Snapshotted(s_Plan, s_Key).has_value());
        }
    }
}

TEST_CASE("migration: PlanSettingsCopy reads a snapshot line that doesn't load as the default") {
    const fr::SettingsSnapshot s_Snapshot {{"pickup_notice", "maybe"}, {"npc_item_labels_range", "far"}};

    // The defaults: nothing changed, and the bad lines replaced.
    const fr::SettingsCopyPlan s_Same =
        fr::PlanSettingsCopy("[settings]\npickup_notice = true\nnpc_item_labels_range = 20\n", s_Snapshot);
    CHECK(s_Same.write.empty());
    CHECK(Snapshotted(s_Same, "pickup_notice") == "true");
    CHECK(Snapshotted(s_Same, "npc_item_labels_range") == "20");

    // Off the defaults: copied, and the bad lines replaced.
    const fr::SettingsCopyPlan s_Changed =
        fr::PlanSettingsCopy("[settings]\npickup_notice = false\nnpc_item_labels_range = 30\n", s_Snapshot);
    CHECK(Written(s_Changed, "pickup_notice") == "false");
    CHECK(Snapshotted(s_Changed, "pickup_notice") == "false");
    CHECK(Written(s_Changed, "npc_item_labels_range") == "30");
    CHECK(Snapshotted(s_Changed, "npc_item_labels_range") == "30");
}

TEST_CASE("migration: PlanSettingsCopy's snapshot reads back so the next plan copies nothing") {
    const std::string s_Ini = "[settings]\n"
                              "pickup_notice = false\n"
                              "safehouse_coin = true\n"
                              "npc_item_labels_range = 35\n"
                              "update_channel = Beta\n"
                              "auto_update = yes\n";
    MigrationSection s_Migration {{"notice", "copied"}, {"notice_seen", "false"}};

    const fr::SettingsCopyPlan s_First = fr::PlanSettingsCopy(s_Ini, ReadSnapshot(s_Migration));
    REQUIRE(s_First.write.size() == 4);
    // safehouse_coin is its default: not copied, but snapshotted with the four copied keys.
    CHECK_FALSE(Written(s_First, "safehouse_coin").has_value());
    CHECK(s_First.snapshotWrite.size() == 5);

    for (const char* s_Key :
         {"pickup_notice", "safehouse_coin", "npc_item_labels_range", "update_channel", "auto_update"}) {
        CAPTURE(s_Key);
        CHECK(Snapshotted(s_First, s_Key).has_value());
    }

    WriteSnapshot(s_Migration, s_First);
    // The notice's lines are left alone.
    CHECK(s_Migration.at("notice") == "copied");
    CHECK(s_Migration.at("notice_seen") == "false");

    const fr::SettingsCopyPlan s_Second = fr::PlanSettingsCopy(s_Ini, ReadSnapshot(s_Migration));
    CHECK(s_Second.write.empty());
    CHECK(s_Second.snapshotWrite.empty());
}

TEST_CASE("migration: a default Essentials' ini holds is snapshotted, so it never reads as a change later") {
    // First start: Essentials' loader wrote pickup_notice's default. Nothing to copy, but the line is recorded.
    MigrationSection s_Migration;
    const std::string s_Ini = "[settings]\npickup_notice = true\n";
    const fr::SettingsCopyPlan s_First = fr::PlanSettingsCopy(s_Ini, ReadSnapshot(s_Migration));
    CHECK(s_First.write.empty());
    CHECK(Snapshotted(s_First, "pickup_notice") == "true");
    WriteSnapshot(s_Migration, s_First);

    // The next start with the same ini writes nothing: no copy, no snapshot line.
    const fr::SettingsCopyPlan s_Again = fr::PlanSettingsCopy(s_Ini, ReadSnapshot(s_Migration));
    CHECK(s_Again.write.empty());
    CHECK(s_Again.snapshotWrite.empty());

    // A value off the row's default that equals its snapshot line (as an old default would, after a release changes
    // the default) isn't copied and needs no new line.
    const fr::SettingsCopyPlan s_Recorded =
        fr::PlanSettingsCopy("[settings]\nnpc_item_labels_range = 35\n", {{"npc_item_labels_range", "35"}});
    CHECK(s_Recorded.write.empty());
    CHECK(s_Recorded.snapshotWrite.empty());
}

TEST_CASE("migration: switching back and forth copies only Essentials' changes since the last copy") {
    MigrationSection s_Migration;

    // Session A, Randomizer on: Essentials' changes are copied.
    const fr::SettingsCopyPlan s_A =
        fr::PlanSettingsCopy("[settings]\npickup_notice = false\n", ReadSnapshot(s_Migration));
    CHECK(s_A.write.size() == 1);
    WriteSnapshot(s_Migration, s_A);

    // Session B, Randomizer off: the player changes Y (fishing_script) in Essentials. X, changed in the Randomizer,
    // is unknown to Essentials. Session C, Randomizer on: only Y is copied.
    const fr::SettingsCopyPlan s_C =
        fr::PlanSettingsCopy("[settings]\npickup_notice = false\nfishing_script = false\n", ReadSnapshot(s_Migration));
    CHECK(s_C.write.size() == 1);
    CHECK(Written(s_C, "fishing_script") == "false");
    WriteSnapshot(s_Migration, s_C);

    // Had the player changed X in Essentials too, Essentials' X would be copied: a change since the last copy wins.
    const fr::SettingsCopyPlan s_D =
        fr::PlanSettingsCopy("[settings]\npickup_notice = true\nfishing_script = false\n", ReadSnapshot(s_Migration));
    CHECK(s_D.write.size() == 1);
    CHECK(Written(s_D, "pickup_notice") == "true");
}

TEST_CASE("migration: PlanSettingsCopy copies nothing while Essentials' own Mod enabled is off") {
    const std::string s_Changes = "pickup_notice = false\n"
                                  "gear_slots = 8\n"
                                  "future_feature = true\n"
                                  "update_channel = nightly\n";

    for (const char* s_Off : {"false", "0", "No", "off"}) {
        CAPTURE(s_Off);
        const fr::SettingsCopyPlan s_Plan =
            fr::PlanSettingsCopy("[settings]\nenabled = " + std::string(s_Off) + "\n" + s_Changes, kNoSnapshot);
        CHECK_FALSE(s_Plan.essentialsOn);
        CHECK(s_Plan.write.empty());
        CHECK(s_Plan.snapshotWrite.empty());
        // Still reported, for the log.
        CHECK(s_Plan.unknown == std::vector<std::string> {"future_feature"});
        CHECK(s_Plan.invalid == std::vector<std::string> {"update_channel"});
    }

    // Absent, empty or unparseable: the default, on.
    for (const char* s_Enabled : {"", "enabled =\n", "enabled = maybe\n", "enabled = True\n"}) {
        CAPTURE(s_Enabled);
        const fr::SettingsCopyPlan s_Plan =
            fr::PlanSettingsCopy("[settings]\n" + std::string(s_Enabled) + s_Changes, kNoSnapshot);
        CHECK(s_Plan.essentialsOn);
        CHECK(Written(s_Plan, "pickup_notice") == "false");
    }

    // Only [settings] says: an enabled line elsewhere doesn't count.
    CHECK(fr::PlanSettingsCopy("[other]\nenabled = false\n[settings]\n" + s_Changes, kNoSnapshot).essentialsOn);
}

TEST_CASE("migration: SettingValueLoads reads each value as the mod loads it") {
    const fr::SettingInfo* s_Int = fr::FindSetting(SettingsOf(fr::Edition::Randomizer), "lockpick_nails");
    const fr::SettingInfo* s_Number = fr::FindSetting(SettingsOf(fr::Edition::Essentials), "npc_item_labels_range");
    const fr::SettingInfo* s_Bool = fr::FindSetting(SettingsOf(fr::Edition::Essentials), "pickup_notice");
    const fr::SettingInfo* s_Choice = fr::FindSetting(SettingsOf(fr::Edition::Essentials), "update_channel");
    REQUIRE(s_Int != nullptr);
    REQUIRE(s_Number != nullptr);
    REQUIRE(s_Bool != nullptr);
    REQUIRE(s_Choice != nullptr);
    REQUIRE(s_Int->type == fr::SettingType::Int);
    REQUIRE(s_Number->type == fr::SettingType::Number);

    // Any number loads, for an Int row as for a Number row: one outside the row's range as the nearest end.
    CHECK(fr::SettingValueLoads(*s_Int, "7"));
    CHECK(fr::SettingValueLoads(*s_Int, "7.0"));
    CHECK(fr::SettingValueLoads(*s_Int, "1e10"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Int, "many"));
    CHECK(fr::SettingValueLoads(*s_Number, "1e10"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Number, "far"));

    CHECK(fr::SettingValueLoads(*s_Bool, "Off"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Bool, "maybe"));
    CHECK(fr::SettingValueLoads(*s_Choice, "BETA"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Choice, "nightly"));

    // The lockpick grant's checkbox text loads; the removed slow lockpick doesn't, so a hand-edited one isn't copied.
    const fr::SettingInfo* s_Grant = fr::FindSetting(SettingsOf(fr::Edition::Essentials), "lockpick_grant");
    REQUIRE(s_Grant != nullptr);
    CHECK(fr::SettingValueLoads(*s_Grant, "nails"));
    CHECK(fr::SettingValueLoads(*s_Grant, "off"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Grant, "slow_lockpick"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Grant, "both"));
}

TEST_CASE("migration: every Essentials row has a type the copy loads") {
    // SettingValueLoads turns down every List value, so the copy depends on Essentials having no List row.
    for (const fr::SettingInfo* s_Info : SettingsOf(fr::Edition::Essentials).rows) {
        CAPTURE(s_Info->key);
        CHECK(s_Info->type != fr::SettingType::List);
    }
}

TEST_CASE("migration: PlanSettingsCopy reports keys from a newer Essentials") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "pickup_notice = false\n"
                                                             "future_feature = true\n",
                                                             kNoSnapshot);

    CHECK(Written(s_Plan, "pickup_notice") == "false");
    CHECK_FALSE(Written(s_Plan, "future_feature").has_value());
    CHECK_FALSE(Snapshotted(s_Plan, "future_feature").has_value());
    CHECK(s_Plan.unknown == std::vector<std::string> {"future_feature"});
    CHECK(s_Plan.invalid.empty());
}

TEST_CASE("migration: PlanSettingsCopy leaves Randomizer-only keys alone") {
    // A Randomizer key in Essentials' file (edited by hand) is known, but not Essentials' to copy.
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\nrandom_loadout = false\n", kNoSnapshot);

    CHECK(s_Plan.write.empty());
    CHECK(s_Plan.snapshotWrite.empty());
    CHECK(s_Plan.unknown.empty());
    CHECK(s_Plan.invalid.empty());
}

TEST_CASE("migration: PlanSettingsCopy skips values the row can't parse") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "pickup_notice = maybe\n"
                                                             "update_channel = nightly\n"
                                                             "npc_item_labels_range = far\n"
                                                             "safehouse_coin =\n"
                                                             "fishing_script = off\n",
                                                             kNoSnapshot);

    CHECK(s_Plan.write.size() == 1);
    CHECK(Written(s_Plan, "fishing_script") == "off");
    CHECK(s_Plan.invalid.size() == 4);

    for (const char* s_Key : {"pickup_notice", "update_channel", "npc_item_labels_range", "safehouse_coin"}) {
        CAPTURE(s_Key);
        CHECK(Lists(s_Plan.invalid, s_Key));
        CHECK_FALSE(Written(s_Plan, s_Key).has_value());
    }

    CHECK(s_Plan.unknown.empty());
}

TEST_CASE("migration: an invalid value leaves its snapshot line as it was") {
    // The snapshot says false; a newer Essentials wrote a value this build can't parse.
    const fr::SettingsSnapshot s_Snapshot {{"pickup_notice", "false"}};
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\npickup_notice = maybe\n", s_Snapshot);

    CHECK(Lists(s_Plan.invalid, "pickup_notice"));
    CHECK(s_Plan.write.empty());
    CHECK_FALSE(Snapshotted(s_Plan, "pickup_notice").has_value());
}

TEST_CASE("migration: PlanSettingsCopy reads only [settings]") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("pickup_notice = false\n"
                                                             "[updates]\n"
                                                             "last_version = 1.5.0\n"
                                                             "check_for_updates = false\n"
                                                             "[other]\n"
                                                             "safehouse_coin = false\n"
                                                             "[settings]\n",
                                                             kNoSnapshot);

    CHECK(s_Plan.write.empty());
    CHECK(s_Plan.snapshotWrite.empty());
    CHECK(s_Plan.unknown.empty());
    CHECK(s_Plan.invalid.empty());
}

TEST_CASE("migration: PlanSettingsCopy of an empty [settings] plans nothing") {
    for (const char* s_Ini : {"", "[settings]\n", "[settings]\n; nothing here\n\n"}) {
        CAPTURE(s_Ini);
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy(s_Ini, kNoSnapshot);

        CHECK(s_Plan.essentialsOn);
        CHECK(s_Plan.write.empty());
        CHECK(s_Plan.snapshotWrite.empty());
        CHECK(s_Plan.unknown.empty());
        CHECK(s_Plan.invalid.empty());
    }
}

TEST_CASE("migration: PlanSmallCopy's first copy takes a small mod's changed feature rows and nothing else") {
    // Every row of each small mod, off its default and in its range, beside the Randomizer switches it doesn't
    // have.
    for (const fr::Edition s_Small : kSmallEditions) {
        CAPTURE(s_Small);
        std::string s_Ini = "[settings]\nfootsteps = false\nbackup_guard = false\ntimed_objectives = false\n"
                            "timed_random = false\nfuture_key = 1\n";
        std::map<std::string, std::string> s_Changed;

        for (const fr::SettingInfo* s_Info : SettingsOf(s_Small).rows) {
            if (s_Info->key == "enabled")
                continue;

            std::string s_Value;

            switch (s_Info->type) {
                case fr::SettingType::Bool: s_Value = s_Info->def == "true" ? "false" : "true"; break;
                case fr::SettingType::Int:
                case fr::SettingType::Number:
                    s_Value = fr::FormatSettingNumber(s_Info->max);

                    if (fr::IsDefaultSetting(*s_Info, s_Value))
                        s_Value = fr::FormatSettingNumber(s_Info->min);

                    break;
                case fr::SettingType::Choice: s_Value = "beta"; break;
                case fr::SettingType::List: break;
            }

            s_Ini += std::string(s_Info->key) + " = " + s_Value + "\n";
            s_Changed.emplace(s_Info->key, s_Value);
        }

        const fr::SmallCopyPlan s_Plan =
            fr::PlanSmallCopy(s_Small, s_Ini, kNoSnapshot, false, kRemoved, kRandomizerDefaults);
        CHECK(s_Plan.modOn);
        CHECK_FALSE(s_Plan.dropFlag);
        CHECK(s_Plan.invalid.empty());
        const std::map<std::string, std::string> s_Written(s_Plan.write.begin(), s_Plan.write.end());
        CHECK(s_Written.size() == s_Plan.write.size());
        const std::string s_Prefix = s_Small == fr::Edition::Backup      ? "backup_guard_"
                                     : s_Small == fr::Edition::Footsteps ? "footsteps_"
                                                                         : "timed_";

        // Only the feature rows: never Mod enabled, the update switches, Where it works or the logs.
        for (const auto& [s_Key, s_Value] : s_Changed) {
            CAPTURE(s_Key);
            const auto s_It = s_Written.find(s_Key);
            CHECK((s_It != s_Written.end()) == s_Key.starts_with(s_Prefix));

            if (s_It != s_Written.end())
                CHECK(s_It->second == s_Value);
        }

        for (const auto& [s_Key, s_Value] : s_Written) {
            CAPTURE(s_Key);
            CHECK(s_Changed.contains(s_Key));
        }

        // Each copied row gets its snapshot line, with the value copied.
        const std::map<std::string, std::string> s_Lines(s_Plan.snapshotWrite.begin(), s_Plan.snapshotWrite.end());
        CHECK(s_Lines.size() == s_Written.size());

        for (const auto& [s_Key, s_Value] : s_Written)
            CHECK(s_Lines.at(fr::SmallSnapshotKey(s_Small, s_Key)) == s_Value);
    }
}

TEST_CASE("migration: PlanSmallCopy leaves defaults and values that don't load") {
    const fr::SmallCopyPlan s_Plan = fr::PlanSmallCopy(fr::Edition::Backup,
                                                       "[settings]\n"
                                                       "backup_guard_chance = 085\n"
                                                       "backup_guard_delay_min = soon\n"
                                                       "backup_guard_delay_max = 60\n"
                                                       "backup_guard_notice = True\n"
                                                       "where_campaign = perhaps\n",
                                                       kNoSnapshot, false, kRemoved, kRandomizerDefaults);
    using Write = std::vector<std::pair<std::string, std::string>>;
    // The chance and the notice are their defaults, spelled otherwise.
    CHECK(s_Plan.write == Write {{"backup_guard_delay_max", "60"}});
    // A row it never copies isn't reported either.
    CHECK(s_Plan.invalid == std::vector<std::string> {"backup_guard_delay_min"});
    // The rows at their defaults get a line too (as Essentials'); the one that doesn't load gets none.
    const std::map<std::string, std::string> s_Lines(s_Plan.snapshotWrite.begin(), s_Plan.snapshotWrite.end());
    CHECK(s_Lines.size() == 3);
    CHECK(s_Lines.at(fr::SmallSnapshotKey(fr::Edition::Backup, "backup_guard_chance")) == "085");
    CHECK_FALSE(s_Lines.contains(fr::SmallSnapshotKey(fr::Edition::Backup, "backup_guard_delay_min")));

    // An empty file, or one with no [settings]: nothing to copy.
    CHECK(
        fr::PlanSmallCopy(fr::Edition::Footsteps, "", kNoSnapshot, false, kRemoved, kRandomizerDefaults).write.empty());
    CHECK(fr::PlanSmallCopy(fr::Edition::Footsteps, "[other]\nfootsteps_run = false\n", kNoSnapshot, false, kRemoved,
                            kRandomizerDefaults)
              .write.empty());
}

TEST_CASE("migration: PlanSmallCopy copies only while the small mod is off") {
    const std::string s_Changes = "footsteps_run = false\nfootsteps_walk_range = far\n";

    // Loaded and on (Mod enabled absent or unparseable reads as on, as the mod loads it): it keeps its settings.
    for (const char* s_Enabled : {"", "enabled = true\n", "enabled = maybe\n"}) {
        CAPTURE(s_Enabled);
        const fr::SmallCopyPlan s_On =
            fr::PlanSmallCopy(fr::Edition::Footsteps, "[settings]\n" + std::string(s_Enabled) + s_Changes, kNoSnapshot,
                              false, kLoaded, kRandomizerDefaults);
        CHECK(s_On.modOn);
        CHECK_FALSE(s_On.copies);
        CHECK(s_On.write.empty());
        CHECK(s_On.snapshotWrite.empty());
        CHECK(s_On.invalid == std::vector<std::string> {"footsteps_walk_range"});
    }

    // Off by Mod enabled, or not loaded (out of the SDK's mod list) whatever its Mod enabled says: copied.
    for (const auto& [s_Enabled, s_Loaded] : {std::pair {"enabled = off\n", kLoaded}, std::pair {"", kRemoved},
                                              std::pair {"enabled = false\n", kRemoved}}) {
        CAPTURE(s_Enabled);
        CAPTURE(s_Loaded);
        const fr::SmallCopyPlan s_Off =
            fr::PlanSmallCopy(fr::Edition::Footsteps, "[settings]\n" + std::string(s_Enabled) + s_Changes, kNoSnapshot,
                              false, s_Loaded, kRandomizerDefaults);
        CHECK(s_Off.copies);
        CHECK(s_Off.write == std::vector<std::pair<std::string, std::string>> {{"footsteps_run", "false"}});
    }
}

TEST_CASE("migration: PlanSmallCopy reads a BOM, CRLF and duplicate keys as the Essentials copy does") {
    const fr::SmallCopyPlan s_Plan = fr::PlanSmallCopy(fr::Edition::Footsteps,
                                                       "\xEF\xBB\xBF[Settings]\r\n"
                                                       "Footsteps_Run_Range = 9\r\n"
                                                       "footsteps_walk = false\r\n"
                                                       "footsteps_run_range = 21.5\r\n"
                                                       "footsteps_walk = true\r\n",
                                                       kNoSnapshot, false, kRemoved, kRandomizerDefaults);
    using Write = std::vector<std::pair<std::string, std::string>>;
    // The later duplicate wins: the range's is copied, the switch's is its default.
    CHECK(s_Plan.write == Write {{"footsteps_run_range", "21.5"}});
}

TEST_CASE("migration: a copied backup delay minimum above the Randomizer's maximum loads as a valid range") {
    const fr::SmallCopyPlan s_Plan = fr::PlanSmallCopy(fr::Edition::Backup, "[settings]\nbackup_guard_delay_min = 90\n",
                                                       kNoSnapshot, false, kRemoved, kRandomizerDefaults);
    REQUIRE(s_Plan.write.size() == 1);
    REQUIRE(s_Plan.write[0].first == "backup_guard_delay_min");

    // Beside the Randomizer's own, lower maximum, as its loader reads the pair.
    const fr::BackupDelays s_Delays = fr::ClampBackupDelays(std::stoi(s_Plan.write[0].second), 45);
    CHECK(s_Delays.min == 90);
    CHECK(s_Delays.max == 90);
}

namespace {

// The Randomizer's files as one small mod's start leaves them, run as RandomizerMod::CopySmallMod runs the plan.
struct RandomizerFiles {
    MigrationSection migration;
    std::map<std::string, std::string> settings; // its [settings]
};

// One start's check of a small mod, run as RandomizerMod::CopySmallMod runs it. p_Ini: its settings file (empty: none,
// so its lines are forgotten). p_Loaded: in the SDK's mod list.
fr::SmallCopyPlan SmallStart(fr::Edition p_Small, const std::optional<std::string>& p_Ini, bool p_Loaded,
                             RandomizerFiles& p_Files) {
    if (!p_Ini) {
        for (const std::string& s_Line : fr::SmallCopyLines(p_Small))
            p_Files.migration.erase(s_Line);

        return {};
    }

    fr::SettingsSnapshot s_Snapshot;

    for (const fr::SettingInfo* s_Info : fr::SmallCopyableSettings(p_Small)) {
        if (const auto s_It = p_Files.migration.find(fr::SmallSnapshotKey(p_Small, s_Info->key));
            s_It != p_Files.migration.end())
            s_Snapshot.emplace(std::string(s_Info->key), s_It->second);
    }

    const auto s_Flag = p_Files.migration.find(fr::CopiedFlagKey(p_Small));
    const bool s_CopiedBefore = s_Flag != p_Files.migration.end() && s_Flag->second == "true";
    const fr::SmallCopyPlan s_Plan =
        fr::PlanSmallCopy(p_Small, *p_Ini, s_Snapshot, s_CopiedBefore, p_Loaded, fr::LookupIn(p_Files.settings));

    for (const auto& [s_Key, s_Value] : s_Plan.write)
        p_Files.settings.insert_or_assign(s_Key, s_Value);

    for (const auto& [s_Key, s_Value] : s_Plan.snapshotWrite)
        p_Files.migration.insert_or_assign(s_Key, s_Value);

    if (s_Plan.dropFlag)
        p_Files.migration.erase(std::string(fr::CopiedFlagKey(p_Small)));

    return s_Plan;
}

} // namespace

TEST_CASE("migration: a small mod that is on keeps its settings; turned off, they move to the Randomizer") {
    using Write = std::vector<std::pair<std::string, std::string>>;
    const std::string s_Ini = "[settings]\nfootsteps_run = false\nfootsteps_walk_range = 10\n";

    // On: nothing copied, no line written, start after start.
    RandomizerFiles s_Files;
    CHECK(SmallStart(fr::Edition::Footsteps, s_Ini, kLoaded, s_Files).write.empty());
    CHECK(s_Files.migration.empty());
    CHECK(s_Files.settings.empty());

    // Off by its Mod enabled: what differs from the default moves over.
    const std::string s_Disabled = "[settings]\nenabled = false\nfootsteps_run = false\nfootsteps_walk_range = 10\n";
    CHECK(SmallStart(fr::Edition::Footsteps, s_Disabled, kLoaded, s_Files).write == Write {{"footsteps_run", "false"}});

    // A second start while it is off: nothing new.
    const fr::SmallCopyPlan s_Again = SmallStart(fr::Edition::Footsteps, s_Disabled, kLoaded, s_Files);
    CHECK(s_Again.write.empty());
    CHECK(s_Again.snapshotWrite.empty());

    // Back on, a change, then off again by the SDK's mod list: the change moves over, and only it.
    const std::string s_Changed = "[settings]\nfootsteps_run = true\nfootsteps_walk_range = 14\n";
    CHECK(SmallStart(fr::Edition::Footsteps, s_Changed, kLoaded, s_Files).write.empty());
    CHECK(s_Files.settings.at("footsteps_run") == "false");
    CHECK(SmallStart(fr::Edition::Footsteps, s_Changed, kRemoved, s_Files).write ==
          Write {{"footsteps_run", "true"}, {"footsteps_walk_range", "14"}});
    CHECK(SmallStart(fr::Edition::Footsteps, s_Changed, kRemoved, s_Files).write.empty());
}

TEST_CASE("migration: Personalized Timers' changed settings are copied on, off or removed, once per change") {
    using Write = std::vector<std::pair<std::string, std::string>>;

    struct Start {
        std::string enabled;
        bool loaded;
    };

    for (const auto& [s_Enabled, s_Loaded] :
         {Start {"", kLoaded}, Start {"enabled = false\n", kLoaded}, Start {"", kRemoved}}) {
        CAPTURE(s_Enabled);
        CAPTURE(s_Loaded);
        const std::string s_Head = "[settings]\n" + s_Enabled;
        RandomizerFiles s_Files;

        // Its first start at its defaults: nothing to copy.
        CHECK(SmallStart(fr::Edition::Timers, s_Head + "timed_hide_and_seek = 180\n", s_Loaded, s_Files).write.empty());

        const std::string s_Changed = s_Head + "timed_hide_and_seek = 60\ntimed_pace = false\n";
        const fr::SmallCopyPlan s_First = SmallStart(fr::Edition::Timers, s_Changed, s_Loaded, s_Files);
        CHECK(s_First.copies);
        CHECK_FALSE(s_First.dropFlag);
        CHECK(s_First.write == Write {{"timed_hide_and_seek", "60"}, {"timed_pace", "false"}});

        // Changed in the Randomizer since: kept while Personalized Timers' own stays as it was.
        s_Files.settings["timed_hide_and_seek"] = "90";
        const fr::SmallCopyPlan s_Again = SmallStart(fr::Edition::Timers, s_Changed, s_Loaded, s_Files);
        CHECK(s_Again.write.empty());
        CHECK(s_Again.snapshotWrite.empty());
        CHECK(s_Files.settings.at("timed_hide_and_seek") == "90");

        const std::string s_Later = s_Head + "timed_hide_and_seek = 75\ntimed_pace = false\n";
        CHECK(SmallStart(fr::Edition::Timers, s_Later, s_Loaded, s_Files).write ==
              Write {{"timed_hide_and_seek", "75"}});

        // Its settings file gone: so are its lines.
        SmallStart(fr::Edition::Timers, std::nullopt, kRemoved, s_Files);
        CHECK(s_Files.migration.empty());
    }
}

TEST_CASE("migration: a copied 0 never leaves both of Time Trial's times at 0 in the Randomizer") {
    using Write = std::vector<std::pair<std::string, std::string>>;

    struct Case {
        std::string zero;  // the row Personalized Timers has at 0
        std::string other; // the row the Randomizer has at 0
    };

    for (const auto& [s_Zero, s_Other] :
         {Case {"timed_trial_base", "timed_trial_per_target"}, Case {"timed_trial_per_target", "timed_trial_base"}}) {
        CAPTURE(s_Zero);
        const std::string s_ZeroOnly = "[settings]\n" + s_Zero + " = 0\n";

        // Its other time at its default, 120: in its ini, missing there, or unreadable.
        for (const std::string& s_Line : {s_Other + " = 120\n", std::string(), s_Other + " = soon\n"}) {
            CAPTURE(s_Line);
            RandomizerFiles s_Files;
            s_Files.settings = {{s_Zero, "120"}, {s_Other, "0"}};
            SmallStart(fr::Edition::Timers, s_ZeroOnly + s_Line, kLoaded, s_Files);
            CHECK(s_Files.settings == std::map<std::string, std::string> {{s_Zero, "0"}, {s_Other, "120"}});

            // The next start copies nothing, whatever the player made of the other time in the Randomizer since.
            s_Files.settings[s_Other] = "45";
            const fr::SmallCopyPlan s_Again = SmallStart(fr::Edition::Timers, s_ZeroOnly + s_Line, kLoaded, s_Files);
            CHECK(s_Again.write.empty());
            CHECK(s_Again.snapshotWrite.empty());

            // A later change of it in Personalized Timers is still one to copy.
            CHECK(SmallStart(fr::Edition::Timers, s_ZeroOnly + s_Other + " = 75\n", kLoaded, s_Files).write ==
                  Write {{s_Other, "75"}});
        }

        // Its other time was copied before, and the player has since set the Randomizer's to 0: copied again.
        RandomizerFiles s_Earlier;
        SmallStart(fr::Edition::Timers, "[settings]\n" + s_Other + " = 75\n", kLoaded, s_Earlier);
        s_Earlier.settings[s_Other] = "0";
        SmallStart(fr::Edition::Timers, s_ZeroOnly + s_Other + " = 75\n", kLoaded, s_Earlier);
        CHECK(s_Earlier.settings == std::map<std::string, std::string> {{s_Zero, "0"}, {s_Other, "75"}});

        // The extra time is written ahead of the 0, so the two are never both 0 in between.
        RandomizerFiles s_Order;
        s_Order.settings = {{s_Other, "0"}};
        CHECK(SmallStart(fr::Edition::Timers, s_ZeroOnly, kLoaded, s_Order).write ==
              Write {{s_Other, "120"}, {s_Zero, "0"}});

        // The Randomizer's other time isn't 0, its own or its default: it stays.
        RandomizerFiles s_Own;
        s_Own.settings = {{s_Other, "45"}};
        CHECK(SmallStart(fr::Edition::Timers, s_ZeroOnly, kLoaded, s_Own).write == Write {{s_Zero, "0"}});
        CHECK(s_Own.settings.at(s_Other) == "45");
        RandomizerFiles s_Default;
        CHECK(SmallStart(fr::Edition::Timers, s_ZeroOnly, kLoaded, s_Default).write == Write {{s_Zero, "0"}});

        // A copied time above 0 leaves the Randomizer's 0 alone.
        RandomizerFiles s_Above;
        s_Above.settings = {{s_Other, "0"}};
        CHECK(SmallStart(fr::Edition::Timers, "[settings]\n" + s_Zero + " = 30\n", kLoaded, s_Above).write ==
              Write {{s_Zero, "30"}});

        // Both changed: each is copied once.
        RandomizerFiles s_Both;
        s_Both.settings = {{s_Other, "0"}};
        CHECK(SmallStart(fr::Edition::Timers, s_ZeroOnly + s_Other + " = 60\n", kLoaded, s_Both).write.size() == 2);
        CHECK(s_Both.settings == std::map<std::string, std::string> {{s_Zero, "0"}, {s_Other, "60"}});
    }
}

TEST_CASE("migration: removed from the SDK's mod list, a small mod's changed settings are copied") {
    RandomizerFiles s_Files;
    CHECK(SmallStart(fr::Edition::Backup, "[settings]\nbackup_guard_chance = 40\n", kRemoved, s_Files).write.size() ==
          1);
    CHECK(s_Files.settings.at("backup_guard_chance") == "40");
}

TEST_CASE("migration: a change made only in the Randomizer stays until that setting changes in the small mod") {
    RandomizerFiles s_Files;
    const std::string s_Ini = "[settings]\nbackup_guard_chance = 40\nbackup_guard_delay_max = 60\n";
    SmallStart(fr::Edition::Backup, s_Ini, kRemoved, s_Files);
    REQUIRE(s_Files.settings.at("backup_guard_chance") == "40");

    // The player changes both in the Randomizer's Settings tab; the small mod's file is as it was.
    s_Files.settings["backup_guard_chance"] = "70";
    s_Files.settings["backup_guard_delay_max"] = "30";
    CHECK(SmallStart(fr::Edition::Backup, s_Ini, kRemoved, s_Files).write.empty());
    CHECK(s_Files.settings.at("backup_guard_chance") == "70");

    // Then one of them changes in the small mod (on again for it), and it is off again: that one is copied, the
    // other stays the Randomizer's.
    const std::string s_Changed = "[settings]\nbackup_guard_chance = 55\nbackup_guard_delay_max = 60\n";
    SmallStart(fr::Edition::Backup, s_Changed, kLoaded, s_Files);
    SmallStart(fr::Edition::Backup, s_Changed, kRemoved, s_Files);
    CHECK(s_Files.settings.at("backup_guard_chance") == "55");
    CHECK(s_Files.settings.at("backup_guard_delay_max") == "30");
}

TEST_CASE("migration: an earlier release's copied flag seeds the snapshot, on or off, and copies nothing again") {
    for (const fr::Edition s_Small : {fr::Edition::Backup, fr::Edition::Footsteps}) {
        for (const bool s_Loaded : {kLoaded, kRemoved}) {
            CAPTURE(s_Small);
            CAPTURE(s_Loaded);
            const bool s_Backup = s_Small == fr::Edition::Backup;
            const std::string s_Key = s_Backup ? "backup_guard_chance" : "footsteps_run";
            const std::string s_Other = s_Backup ? "backup_guard_delay_max" : "footsteps_walk";
            const std::string s_Ini = "[settings]\n" + s_Key + " = " + (s_Backup ? "40" : "false") + "\n" + s_Other +
                                      " = " + (s_Backup ? "60" : "false") + "\n";

            // That release copied once, and the player has since changed one of the copied values in the Randomizer.
            RandomizerFiles s_Files;
            s_Files.migration[std::string(fr::CopiedFlagKey(s_Small))] = "true";
            s_Files.settings[s_Key] = "changed in the Randomizer";

            const fr::SmallCopyPlan s_Seed = SmallStart(s_Small, s_Ini, s_Loaded, s_Files);
            CHECK(s_Seed.write.empty());
            CHECK(s_Seed.dropFlag);
            CHECK(s_Seed.snapshotWrite.size() == 2);
            CHECK(s_Files.settings.at(s_Key) == "changed in the Randomizer");
            CHECK_FALSE(s_Files.migration.contains(std::string(fr::CopiedFlagKey(s_Small))));
            CHECK(s_Files.migration.at(fr::SmallSnapshotKey(s_Small, s_Key)) == (s_Backup ? "40" : "false"));

            // The next start, off: the flag is gone, the snapshot holds, nothing is copied.
            CHECK(SmallStart(s_Small, s_Ini, kRemoved, s_Files).write.empty());

            // A later change in the small mod, then off: copied as for any player.
            const std::string s_Changed = "[settings]\n" + s_Key + " = " + (s_Backup ? "45" : "true") + "\n";
            CHECK(SmallStart(s_Small, s_Changed, kRemoved, s_Files).write.size() == 1);
            CHECK(s_Files.settings.at(s_Key) == (s_Backup ? "45" : "true"));
        }
    }
}

TEST_CASE("migration: with the copied flag, a row that has a snapshot line is compared as usual") {
    // A seed cut short: one line written, the flag still there.
    const fr::SmallCopyPlan s_Plan =
        fr::PlanSmallCopy(fr::Edition::Footsteps, "[settings]\nfootsteps_run = false\nfootsteps_walk = false\n",
                          {{"footsteps_run", "true"}}, true, kRemoved, kRandomizerDefaults);
    using Write = std::vector<std::pair<std::string, std::string>>;
    // The row with a line changed since it was written: copied. The row without one: seeded, not copied.
    CHECK(s_Plan.write == Write {{"footsteps_run", "false"}});
    CHECK(s_Plan.snapshotWrite.size() == 2);
    CHECK(s_Plan.dropFlag);
}

TEST_CASE("migration: PlanSmallCopy reads a snapshot line that doesn't load as the default, and ignores unknown keys") {
    const fr::SmallCopyPlan s_Plan = fr::PlanSmallCopy(fr::Edition::Footsteps,
                                                       "[settings]\n"
                                                       "footsteps_run = true\n"
                                                       "footsteps_walk = false\n"
                                                       "footsteps_walk_range = very far\n"
                                                       "footsteps_future = 3\n",
                                                       {{"footsteps_run", "maybe"}, {"footsteps_walk", "sometimes"}},
                                                       false, kRemoved, kRandomizerDefaults);
    using Write = std::vector<std::pair<std::string, std::string>>;
    // footsteps_run is its default: not copied, but its line is written again; footsteps_walk is off its default.
    CHECK(s_Plan.write == Write {{"footsteps_walk", "false"}});
    CHECK(s_Plan.snapshotWrite.size() == 2);
    CHECK(s_Plan.invalid == std::vector<std::string> {"footsteps_walk_range"});
}

TEST_CASE("migration: each small mod's snapshot lines are its own and clash with no other [migration] line") {
    std::set<std::string> s_Essentials;

    for (const fr::SettingInfo* s_Info : fr::CopyableSettings())
        s_Essentials.insert(fr::SnapshotKey(s_Info->key));

    std::set<std::string> s_Lines;

    for (const fr::Edition s_Small : kSmallEditions) {
        CAPTURE(s_Small);
        const std::vector<const fr::SettingInfo*> s_Rows = fr::SmallCopyableSettings(s_Small);
        CHECK_FALSE(s_Rows.empty());

        for (const fr::SettingInfo* s_Info : s_Rows) {
            CAPTURE(s_Info->key);
            const std::string s_Key = fr::SmallSnapshotKey(s_Small, s_Info->key);
            CHECK(s_Lines.insert(s_Key).second);
            CHECK_FALSE(s_Essentials.contains(s_Key));
            CHECK(s_Key != s_Info->key);
            CHECK_FALSE(s_Key.starts_with("notice"));
            CHECK(s_Key != "footsteps_own_switch");

            for (const fr::Edition s_Any : kSmallEditions)
                CHECK(s_Key != fr::CopiedFlagKey(s_Any));
        }
    }

    // The other editions have no snapshot lines.
    CHECK(fr::SmallCopyableSettings(fr::Edition::Essentials).empty());
    CHECK(fr::SmallSnapshotKey(fr::Edition::Randomizer, "footsteps_run").empty());
}

TEST_CASE("migration: a small mod's lines go with its settings file, and a reinstall copies nothing unwanted") {
    for (const fr::Edition s_Small : {fr::Edition::Backup, fr::Edition::Footsteps}) {
        CAPTURE(s_Small);
        const bool s_Backup = s_Small == fr::Edition::Backup;
        const std::string s_Key = s_Backup ? "backup_guard_chance" : "footsteps_run";
        const std::string s_Changed = "[settings]\n" + s_Key + " = " + (s_Backup ? "40" : "false") + "\n";
        const fr::SettingInfo* s_Info = fr::FindSetting(s_Key);
        REQUIRE(s_Info);

        // Copied while off, then the player changed it back in the Randomizer.
        RandomizerFiles s_Files;
        SmallStart(s_Small, s_Changed, kRemoved, s_Files);
        s_Files.settings[s_Key] = std::string(s_Info->def);
        s_Files.migration[std::string(fr::CopiedFlagKey(s_Small))] = "true";
        s_Files.migration["notice"] = "copied_small";

        // Its DLL gone but its settings file still there: the lines stay.
        SmallStart(s_Small, s_Changed, kRemoved, s_Files);
        CHECK(s_Files.migration.contains(fr::SmallSnapshotKey(s_Small, s_Key)));

        // Its settings file gone: every line of its copies goes, nothing else.
        SmallStart(s_Small, std::nullopt, kRemoved, s_Files);
        CHECK(s_Files.migration.size() == 1);
        CHECK(s_Files.migration.contains("notice"));

        // Reinstalled with a fresh settings file, all defaults: on, so nothing is copied; turned off at its defaults,
        // still nothing.
        std::string s_Fresh = "[settings]\n";

        for (const fr::SettingInfo* s_Row : SettingsOf(s_Small).rows)
            s_Fresh += std::string(s_Row->key) + " = " + std::string(s_Row->def) + "\n";

        CHECK(SmallStart(s_Small, s_Fresh, kLoaded, s_Files).write.empty());
        CHECK(SmallStart(s_Small, s_Fresh, kRemoved, s_Files).write.empty());
        CHECK(s_Files.settings.at(s_Key) == s_Info->def);
    }
}

TEST_CASE("migration: the other small mod's lines stay at an uninstall") {
    for (const std::string& s_Line : fr::SmallCopyLines(fr::Edition::Backup)) {
        CAPTURE(s_Line);
        const std::vector<std::string> s_Other = fr::SmallCopyLines(fr::Edition::Footsteps);
        CHECK(std::find(s_Other.begin(), s_Other.end(), s_Line) == s_Other.end());
    }
}

TEST_CASE("migration: an old copied flag stays while a present row has no line that loads") {
    const std::string s_Ini = "[settings]\nfootsteps_run = false\nfootsteps_walk_range = far\n";

    // The range doesn't load and has no line: the flag stays, and nothing is copied.
    const fr::SmallCopyPlan s_Kept =
        fr::PlanSmallCopy(fr::Edition::Footsteps, s_Ini, kNoSnapshot, true, kRemoved, kRandomizerDefaults);
    CHECK(s_Kept.write.empty());
    CHECK_FALSE(s_Kept.dropFlag);
    CHECK(s_Kept.invalid == std::vector<std::string> {"footsteps_walk_range"});

    // Later the range loads: seeded, not copied, and the flag goes.
    RandomizerFiles s_Files;
    s_Files.migration[std::string(fr::CopiedFlagKey(fr::Edition::Footsteps))] = "true";
    SmallStart(fr::Edition::Footsteps, s_Ini, kLoaded, s_Files);
    CHECK(s_Files.migration.contains(std::string(fr::CopiedFlagKey(fr::Edition::Footsteps))));
    const fr::SmallCopyPlan s_Later = SmallStart(
        fr::Edition::Footsteps, "[settings]\nfootsteps_run = false\nfootsteps_walk_range = 25\n", kLoaded, s_Files);
    CHECK(s_Later.write.empty());
    CHECK(s_Later.dropFlag);
    CHECK_FALSE(s_Files.migration.contains(std::string(fr::CopiedFlagKey(fr::Edition::Footsteps))));

    // A value that doesn't load but has a line already: the flag goes.
    CHECK(fr::PlanSmallCopy(fr::Edition::Footsteps, s_Ini, {{"footsteps_walk_range", "12"}}, true, kRemoved,
                            kRandomizerDefaults)
              .dropFlag);
}

TEST_CASE("migration: Essentials' update switches are copied at the first copy only") {
    const std::string s_Ini = "[settings]\n"
                              "check_for_updates = false\n"
                              "update_channel = beta\n"
                              "auto_update = true\n"
                              "pickup_notice = false\n";
    MigrationSection s_Migration;

    // The first copy (no snapshot yet): the player moving to the Randomizer takes their update settings along.
    const fr::SettingsCopyPlan s_First = fr::PlanSettingsCopy(s_Ini, ReadSnapshot(s_Migration));
    CHECK(Written(s_First, "check_for_updates") == "false");
    CHECK(Written(s_First, "update_channel") == "beta");
    CHECK(Written(s_First, "auto_update") == "true");
    WriteSnapshot(s_Migration, s_First);

    // Later changes to them in Essentials stay Essentials' own; another change is still copied.
    const fr::SettingsCopyPlan s_Later = fr::PlanSettingsCopy("[settings]\n"
                                                              "check_for_updates = true\n"
                                                              "update_channel = stable\n"
                                                              "auto_update = false\n"
                                                              "pickup_notice = true\n",
                                                              ReadSnapshot(s_Migration));
    CHECK_FALSE(Written(s_Later, "check_for_updates"));
    CHECK_FALSE(Written(s_Later, "update_channel"));
    CHECK_FALSE(Written(s_Later, "auto_update"));
    CHECK(Written(s_Later, "pickup_notice") == "true");

    // Any snapshot line at all means a copy came before.
    CHECK_FALSE(Written(fr::PlanSettingsCopy(s_Ini, {{"fishing_script", "true"}}), "auto_update"));
}

TEST_CASE("migration: a small mod's update switches are never copied") {
    const std::string s_Ini = "[settings]\n"
                              "check_for_updates = false\n"
                              "update_channel = beta\n"
                              "auto_update = true\n"
                              "footsteps_run = false\n";

    for (const bool s_CopiedBefore : {false, true}) {
        const fr::SmallCopyPlan s_First = fr::PlanSmallCopy(fr::Edition::Footsteps, s_Ini, kNoSnapshot, s_CopiedBefore,
                                                            kRemoved, kRandomizerDefaults);

        for (const auto& [s_Key, s_Value] : s_First.write) {
            CAPTURE(s_Key);
            CHECK(s_Key == "footsteps_run");
        }

        for (const auto& [s_Key, s_Value] : s_First.snapshotWrite) {
            CAPTURE(s_Key);
            CHECK(s_Key == fr::SmallSnapshotKey(fr::Edition::Footsteps, "footsteps_run"));
        }
    }
}

TEST_CASE("migration: each small mod an earlier release copied once has a flag of its own") {
    std::set<std::string_view> s_Keys;

    for (const fr::Edition s_Small : {fr::Edition::Backup, fr::Edition::Footsteps}) {
        const std::string_view s_Key = fr::CopiedFlagKey(s_Small);
        CHECK_FALSE(s_Key.empty());
        CHECK(s_Keys.insert(s_Key).second);
        CHECK_FALSE(s_Key.starts_with("notice"));

        // Never one of Essentials' snapshot lines, which its uninstall removes.
        for (const fr::SettingInfo* s_Info : fr::CopyableSettings())
            CHECK(fr::SnapshotKey(s_Info->key) != s_Key);
    }

    // Personalized Timers never had one, so none is among the lines an uninstall removes.
    CHECK(fr::CopiedFlagKey(fr::Edition::Timers).empty());
    const std::vector<std::string> s_Lines = fr::SmallCopyLines(fr::Edition::Timers);
    CHECK(s_Lines.size() == fr::SmallCopyableSettings(fr::Edition::Timers).size());
    CHECK_FALSE(Lists(s_Lines, ""));
}

TEST_CASE("migration: the notice round-trips through [migration]") {
    const std::vector<fr::Edition> s_Both {fr::Edition::Backup, fr::Edition::Footsteps};
    const std::array s_States {
        MigrationNoticeState {},
        MigrationNoticeState {MigrationNotice::Copied, false, {}},
        MigrationNoticeState {MigrationNotice::CouldNotRead, true, {}},
        MigrationNoticeState {MigrationNotice::CopiedSmall, false, s_Both},
        MigrationNoticeState {MigrationNotice::CopiedSmall, true, {fr::Edition::Footsteps}},
        MigrationNoticeState {MigrationNotice::CopiedSmall, false, s_Both, {fr::Edition::Backup}},
        MigrationNoticeState {
            MigrationNotice::CopiedSmall, false, {fr::Edition::Footsteps, fr::Edition::Timers}, {fr::Edition::Timers}},
        MigrationNoticeState {MigrationNotice::CouldNotReadSmall, false, {fr::Edition::Backup}},
    };

    for (const MigrationNoticeState& s_State : s_States) {
        CAPTURE(static_cast<int>(s_State.notice));
        CHECK(fr::LoadedMigrationNotice(fr::MigrationNoticeKey(s_State.notice), s_State.seen,
                                        fr::NoticeModsText(s_State.mods),
                                        fr::NoticeModsText(s_State.switchedOff)) == s_State);
    }

    // Unknown text, including the notices of the rename design this replaced: none.
    for (const char* s_Text : {"", "turned_off", "rename_failed", "COPIED", "could_not_read_x"}) {
        CAPTURE(s_Text);
        CHECK(fr::ParseMigrationNotice(s_Text) == MigrationNotice::None);
    }
}

TEST_CASE("migration: a hand-edited notice_mods names only the small mods it knows, once") {
    const MigrationNoticeState s_State = fr::LoadedMigrationNotice(
        "copied_small", false, "LoudFootsteps,FreelancerEssentials, Other ,BackupInvestigations,LoudFootsteps,", "");
    CHECK(s_State.mods == std::vector<fr::Edition> {fr::Edition::Backup, fr::Edition::Footsteps});

    // A switched-off mod the notice isn't about is dropped.
    CHECK(fr::LoadedMigrationNotice("copied_small", false, "LoudFootsteps", "BackupInvestigations, LoudFootsteps")
              .switchedOff == std::vector<fr::Edition> {fr::Edition::Footsteps});

    // A small notice about no mod has nothing to say.
    CHECK(fr::LoadedMigrationNotice("copied_small", true, "Other", "") == MigrationNoticeState {});
    // An Essentials notice names no mods.
    CHECK(fr::LoadedMigrationNotice("copied", false, "LoudFootsteps", "").mods.empty());
}

TEST_CASE("migration: one start posts one notice, the most important") {
    using E = fr::Edition;
    fr::StartResults s_Results;
    s_Results.smallDone = true;
    CHECK(fr::StartNotice(s_Results) == MigrationNoticeState {});

    // Each step adds a result that outranks those before it.
    s_Results.smallCopied = {E::Backup};
    CHECK(fr::StartNotice(s_Results) == MigrationNoticeState {MigrationNotice::CopiedSmall, false, {E::Backup}});
    s_Results.smallCopied = {E::Backup, E::Footsteps};
    CHECK(fr::StartNotice(s_Results) ==
          MigrationNoticeState {MigrationNotice::CopiedSmall, false, {E::Backup, E::Footsteps}});

    s_Results.smallCopied = {E::Backup};
    s_Results.smallUnread = {E::Footsteps};
    CHECK(fr::StartNotice(s_Results) ==
          MigrationNoticeState {MigrationNotice::CouldNotReadSmall, false, {E::Footsteps}});

    for (const CopyOutcome s_Quiet : {CopyOutcome::EssentialsGone, CopyOutcome::NothingToCopy}) {
        s_Results.essentials = s_Quiet;
        CHECK(fr::StartNotice(s_Results).notice == MigrationNotice::CouldNotReadSmall);
    }

    s_Results.essentials = CopyOutcome::Copied;
    CHECK(fr::StartNotice(s_Results) == MigrationNoticeState {MigrationNotice::Copied, false, {}});
    s_Results.essentials = CopyOutcome::CouldNotRead;
    CHECK(fr::StartNotice(s_Results) == MigrationNoticeState {MigrationNotice::CouldNotRead, false, {}});
}

TEST_CASE("migration: a start's new notice replaces the stored one, seen or not") {
    fr::StartResults s_Copied;
    s_Copied.essentials = CopyOutcome::Copied;
    fr::StartResults s_Unread;
    s_Unread.smallUnread = {fr::Edition::Backup};

    for (const bool s_Seen : {false, true}) {
        CAPTURE(s_Seen);
        // Shown again, even after an earlier Got it.
        CHECK(fr::NextMigrationNotice({MigrationNotice::Copied, s_Seen, {}}, s_Copied) ==
              MigrationNoticeState {MigrationNotice::Copied, false, {}});
        CHECK(fr::NextMigrationNotice({MigrationNotice::CouldNotReadSmall, s_Seen, {fr::Edition::Backup}}, s_Unread) ==
              MigrationNoticeState {MigrationNotice::CouldNotReadSmall, false, {fr::Edition::Backup}});
    }
}

TEST_CASE("migration: a start with nothing new clears only the notices that no longer hold") {
    // The stored notice after p_Results is None (p_Cleared), or the one it was, seen or not.
    const auto s_Check = [](MigrationNotice p_Notice, const fr::StartResults& p_Results, bool p_Cleared) {
        CAPTURE(static_cast<int>(p_Notice));

        for (const bool s_Seen : {false, true}) {
            CAPTURE(s_Seen);
            MigrationNoticeState s_Stored {p_Notice, s_Seen, {}};

            if (p_Notice == MigrationNotice::CopiedSmall || p_Notice == MigrationNotice::CouldNotReadSmall)
                s_Stored.mods = {fr::Edition::Footsteps};

            CHECK(fr::NextMigrationNotice(s_Stored, p_Results) == (p_Cleared ? MigrationNoticeState {} : s_Stored));
        }
    };

    SUBCASE("Essentials uninstalled: its notices go, a small mod's stays") {
        fr::StartResults s_Gone;
        s_Gone.essentials = CopyOutcome::EssentialsGone;
        s_Check(MigrationNotice::Copied, s_Gone, true);
        s_Check(MigrationNotice::CouldNotRead, s_Gone, true);
        s_Check(MigrationNotice::CopiedSmall, s_Gone, false);
        s_Check(MigrationNotice::CouldNotReadSmall, s_Gone, false);
    }

    SUBCASE("Essentials read, nothing to copy: only its could-not-read notice goes") {
        fr::StartResults s_Read;
        s_Read.essentials = CopyOutcome::NothingToCopy;
        s_Check(MigrationNotice::Copied, s_Read, false);
        s_Check(MigrationNotice::CouldNotRead, s_Read, true);
        s_Check(MigrationNotice::CopiedSmall, s_Read, false);
        s_Check(MigrationNotice::CouldNotReadSmall, s_Read, false);
    }

    SUBCASE("the small mods checked: only their could-not-read notice goes") {
        fr::StartResults s_Done;
        s_Done.smallDone = true;
        s_Check(MigrationNotice::Copied, s_Done, false);
        s_Check(MigrationNotice::CouldNotRead, s_Done, false);
        s_Check(MigrationNotice::CopiedSmall, s_Done, false);
        s_Check(MigrationNotice::CouldNotReadSmall, s_Done, true);
    }

    SUBCASE("nothing checked: every notice stays") {
        for (const MigrationNotice s_Notice : {MigrationNotice::Copied, MigrationNotice::CouldNotRead,
                                               MigrationNotice::CopiedSmall, MigrationNotice::CouldNotReadSmall})
            s_Check(s_Notice, {}, false);
    }
}

TEST_CASE("migration: the copied notice names the small mods and the Randomizer switches that are off") {
    using E = fr::Edition;
    // The switches by their labels in the Settings tab.
    const std::string s_BackupOff = " \"" + std::string(fr::FindSetting("backup_guard")->label) +
                                    "\" is off in Freelancer Randomizer, so no backup comes in Freelancer until you "
                                    "turn it on.";
    const std::string s_FootstepsOff = " \"" + std::string(fr::FindSetting("footsteps")->label) +
                                       "\" is off in Freelancer Randomizer, so footsteps don't change in Freelancer "
                                       "until you turn it on.";
    const std::string s_OneBody = "Backup Investigations is off, so Freelancer Randomizer copied the settings you "
                                  "changed in it. Freelancer Randomizer's Settings tab has them now.";
    const std::string s_BothBody =
        "Backup Investigations and Loud Footsteps are off, so Freelancer Randomizer copied "
        "the settings you changed in them. Freelancer Randomizer's Settings tab has them now.";

    // The notice a start posts, stored and loaded again, as after a restart.
    const auto s_Text = [](std::vector<E> p_Copied, std::vector<E> p_Off) {
        fr::StartResults s_Results;
        s_Results.smallCopied = std::move(p_Copied);
        s_Results.smallOff = std::move(p_Off);
        const MigrationNoticeState s_Made = fr::StartNotice(s_Results);
        return fr::MigrationNoticeText(fr::LoadedMigrationNotice(fr::MigrationNoticeKey(s_Made.notice), s_Made.seen,
                                                                 fr::NoticeModsText(s_Made.mods),
                                                                 fr::NoticeModsText(s_Made.switchedOff)));
    };

    const fr::MigrationNoticeCopy s_On = s_Text({E::Backup}, {});
    CHECK(s_On.tone == fr::MigrationTone::Done);
    CHECK(s_On.title == "Backup Investigations settings copied");
    CHECK(s_On.body == s_OneBody);
    CHECK(s_Text({E::Backup}, {E::Backup}).body == s_OneBody + s_BackupOff);

    CHECK(s_Text({E::Backup, E::Footsteps}, {}).title == "Backup Investigations and Loud Footsteps settings copied");
    CHECK(s_Text({E::Backup, E::Footsteps}, {E::Footsteps}).body == s_BothBody + s_FootstepsOff);
    CHECK(s_Text({E::Backup, E::Footsteps}, {E::Backup, E::Footsteps}).body ==
          s_BothBody + s_BackupOff + s_FootstepsOff);

    // Personalized Timers may be on: alone and beside the others, the notice doesn't say they are off.
    const std::string s_TimersOff = " \"" + std::string(fr::FindSetting("timed_objectives")->label) +
                                    "\" is off in Freelancer Randomizer, so timed objectives keep the game's time "
                                    "limits until you turn it on.";
    const auto s_Body = [](const std::string& p_Mods) {
        return "Freelancer Randomizer copied the settings you changed in " + p_Mods +
               ". Freelancer Randomizer's Settings tab has them now.";
    };
    CHECK(s_Text({E::Timers}, {}).title == "Personalized Timers settings copied");
    CHECK(s_Text({E::Timers}, {}).body == s_Body("Personalized Timers"));
    CHECK(s_Text({E::Timers}, {E::Timers}).body == s_Body("Personalized Timers") + s_TimersOff);
    CHECK(s_Text({E::Footsteps, E::Timers}, {E::Footsteps}).body ==
          s_Body("Loud Footsteps and Personalized Timers") + s_FootstepsOff);
    const fr::MigrationNoticeCopy s_All =
        s_Text({E::Backup, E::Footsteps, E::Timers}, {E::Backup, E::Footsteps, E::Timers});
    CHECK(s_All.title == "Backup Investigations, Loud Footsteps and Personalized Timers settings copied");
    CHECK(s_All.body == s_Body("Backup Investigations, Loud Footsteps and Personalized Timers") + s_BackupOff +
                            s_FootstepsOff + s_TimersOff);
}

TEST_CASE("migration: the could-not-read notice names the small mods") {
    const std::vector<fr::Edition> s_Backup {fr::Edition::Backup};
    const std::vector<fr::Edition> s_Both {fr::Edition::Backup, fr::Edition::Footsteps};

    const fr::MigrationNoticeCopy s_Unread =
        fr::MigrationNoticeText({MigrationNotice::CouldNotReadSmall, false, s_Backup});
    CHECK(s_Unread.tone == fr::MigrationTone::Attention);
    CHECK(s_Unread.title == "Backup Investigations settings not copied");
    CHECK(s_Unread.body == "Freelancer Randomizer couldn't read the settings file of Backup Investigations. It will "
                           "try again at the next game start.");

    const fr::MigrationNoticeCopy s_UnreadBoth =
        fr::MigrationNoticeText({MigrationNotice::CouldNotReadSmall, false, s_Both});
    CHECK(s_UnreadBoth.title == "Backup Investigations and Loud Footsteps settings not copied");
    CHECK(s_UnreadBoth.body == "Freelancer Randomizer couldn't read the settings files of Backup Investigations and "
                               "Loud Footsteps. It will try again at the next game start.");
}

TEST_CASE("migration: MigrationNoticeText for Essentials' notices") {
    const fr::MigrationNoticeCopy s_Copied = fr::MigrationNoticeText({MigrationNotice::Copied});
    const fr::MigrationNoticeCopy s_CouldNotRead = fr::MigrationNoticeText({MigrationNotice::CouldNotRead});
    const fr::MigrationNoticeCopy s_None = fr::MigrationNoticeText({MigrationNotice::None});

    CHECK(s_Copied.tone == fr::MigrationTone::Done);
    CHECK(s_CouldNotRead.tone == fr::MigrationTone::Attention);
    CHECK(s_Copied.title != s_CouldNotRead.title);
    CHECK(s_Copied.body != s_CouldNotRead.body);

    for (const fr::MigrationNoticeCopy& s_Text : {s_Copied, s_CouldNotRead}) {
        CHECK_FALSE(s_Text.title.empty());
        CHECK_FALSE(s_Text.body.empty());
    }

    CHECK(s_None.title.empty());
    CHECK(s_None.body.empty());
}

TEST_CASE("migration: CopiedSettingsTiming says when the copied values are used") {
    using Write = std::vector<std::pair<std::string, std::string>>;
    const std::string_view s_NextLoad = fr::CopiedSettingsTiming(Write {{"pickup_notice", "false"}});
    const std::string_view s_AtOnce =
        fr::CopiedSettingsTiming(Write {{"check_for_updates", "false"}, {"update_channel", "beta"}});
    const std::string_view s_Both =
        fr::CopiedSettingsTiming(Write {{"pickup_notice", "false"}, {"auto_update", "true"}});

    // pickup_notice waits for the re-read; the updater's keys don't.
    CHECK(s_NextLoad.find("next scene load") != std::string_view::npos);
    CHECK(s_NextLoad.find("at once") == std::string_view::npos);
    CHECK(s_AtOnce.find("at once") != std::string_view::npos);
    CHECK(s_AtOnce.find("next scene load") == std::string_view::npos);
    CHECK(s_Both.find("at once") != std::string_view::npos);
    CHECK(s_Both.find("next scene load") != std::string_view::npos);
    // Nothing copied: nothing is used at once.
    CHECK(fr::CopiedSettingsTiming(Write {}) == s_NextLoad);
}

TEST_CASE("migration: GameStartWatch tells a normal start from a mid-session load") {
    SUBCASE("before either call, the game isn't known to be starting") {
        const fr::GameStartWatch s_Watch;
        CHECK_FALSE(s_Watch.Starting());
    }

    SUBCASE("normal start: the main menu's LoadScene comes before OnEngineInitialized, which finds it loaded") {
        fr::GameStartWatch s_Watch;
        s_Watch.OnLoadScene();
        // Decided at the LoadScene already.
        CHECK(s_Watch.Starting());
        CHECK(s_Watch.LoadSceneCameFirst());
        CHECK_FALSE(s_Watch.BothSeen());
        s_Watch.OnEngineInitialized(true);
        CHECK(s_Watch.Starting());
        CHECK(s_Watch.BothSeen());
    }

    SUBCASE("normal start: OnEngineInitialized before any LoadScene, no scene loaded") {
        fr::GameStartWatch s_Watch;
        s_Watch.OnEngineInitialized(false);
        CHECK(s_Watch.Starting());
        CHECK_FALSE(s_Watch.LoadSceneCameFirst());
        CHECK_FALSE(s_Watch.BothSeen());
        s_Watch.OnLoadScene();
        CHECK(s_Watch.Starting());
        CHECK(s_Watch.BothSeen());
        CHECK_FALSE(s_Watch.LoadSceneCameFirst());
    }

    SUBCASE("mid-session load: OnEngineInitialized right after Init finds a scene, later LoadScenes don't change it") {
        fr::GameStartWatch s_Watch;
        s_Watch.OnEngineInitialized(true);
        CHECK_FALSE(s_Watch.Starting());
        s_Watch.OnLoadScene();
        s_Watch.OnLoadScene();
        CHECK_FALSE(s_Watch.Starting());
        CHECK_FALSE(s_Watch.LoadSceneCameFirst());
    }

    SUBCASE("only the first OnEngineInitialized decides") {
        fr::GameStartWatch s_Watch;
        s_Watch.OnEngineInitialized(true);
        s_Watch.OnEngineInitialized(false);
        CHECK_FALSE(s_Watch.Starting());
    }
}
