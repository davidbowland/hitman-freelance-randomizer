#include "doctest.h"

#include "Edition.h"
#include "Migration.h"
#include "SettingsTable.h"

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

namespace {

using fr::CopyOutcome;
using fr::MigrationNotice;

const fr::EssentialsSnapshot kNoSnapshot;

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
fr::EssentialsSnapshot ReadSnapshot(const MigrationSection& p_Migration) {
    fr::EssentialsSnapshot s_Snapshot;

    for (const fr::SettingInfo* s_Info : fr::CopyableSettings()) {
        if (const auto s_It = p_Migration.find(fr::SnapshotKey(s_Info->key)); s_It != p_Migration.end())
            s_Snapshot.emplace(std::string(s_Info->key), s_It->second);
    }

    return s_Snapshot;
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

TEST_CASE("migration: CopyableSettings is Essentials' table without enabled and the QOL log rows") {
    const std::vector<const fr::SettingInfo*> s_Rows = fr::CopyableSettings();
    const auto s_Table = fr::SettingsTableFor(fr::Edition::Essentials);

    for (const fr::SettingInfo* s_Info : s_Table) {
        CAPTURE(s_Info->key);
        const bool s_Left = s_Info->key == "enabled" || fr::FeatureOfSetting(*s_Info) == fr::FeatureGroup::QolLogs;
        CHECK((std::find(s_Rows.begin(), s_Rows.end(), s_Info) == s_Rows.end()) == s_Left);
    }

    for (const fr::SettingInfo* s_Info : s_Rows) {
        CAPTURE(s_Info->key);
        CHECK(std::find(s_Table.begin(), s_Table.end(), s_Info) != s_Table.end());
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
    const fr::EssentialsSnapshot s_Snapshot {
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
    const fr::EssentialsSnapshot s_Snapshot {{"pickup_notice", "maybe"}, {"npc_item_labels_range", "far"}};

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
    const fr::SettingInfo* s_Int = fr::FindSettingIn(fr::Edition::Randomizer, "lockpick_nails");
    const fr::SettingInfo* s_Number = fr::FindSettingIn(fr::Edition::Essentials, "npc_item_labels_range");
    const fr::SettingInfo* s_Bool = fr::FindSettingIn(fr::Edition::Essentials, "pickup_notice");
    const fr::SettingInfo* s_Choice = fr::FindSettingIn(fr::Edition::Essentials, "update_channel");
    REQUIRE(s_Int != nullptr);
    REQUIRE(s_Number != nullptr);
    REQUIRE(s_Bool != nullptr);
    REQUIRE(s_Choice != nullptr);
    REQUIRE(s_Int->type == fr::SettingType::Int);
    REQUIRE(s_Number->type == fr::SettingType::Number);

    // An Int row loads with ParseSettingInt: a whole number outside 32 bits doesn't load, though a Number row takes
    // it.
    CHECK(fr::SettingValueLoads(*s_Int, "7"));
    CHECK(fr::SettingValueLoads(*s_Int, "7.0"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Int, "1e10"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Int, "many"));
    CHECK(fr::SettingValueLoads(*s_Number, "1e10"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Number, "far"));

    CHECK(fr::SettingValueLoads(*s_Bool, "Off"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Bool, "maybe"));
    CHECK(fr::SettingValueLoads(*s_Choice, "BETA"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Choice, "nightly"));

    // A Choice loads against the Randomizer's choices, the copy's destination, though Essentials offers fewer.
    const fr::SettingInfo* s_Grant = fr::FindSettingIn(fr::Edition::Randomizer, "lockpick_grant");
    REQUIRE(s_Grant != nullptr);
    REQUIRE(fr::SettingChoiceIndex(fr::Edition::Essentials, *s_Grant, "slow_lockpick") == -1);
    CHECK(fr::SettingValueLoads(*s_Grant, "slow_lockpick"));
    CHECK(fr::SettingValueLoads(*s_Grant, "nails"));
    CHECK_FALSE(fr::SettingValueLoads(*s_Grant, "both"));
}

TEST_CASE("migration: every Essentials row has a type the copy loads") {
    // SettingValueLoads turns down every List value, so the copy depends on Essentials having no List row.
    for (const fr::SettingInfo* s_Info : fr::SettingsTableFor(fr::Edition::Essentials)) {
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
    const fr::EssentialsSnapshot s_Snapshot {{"pickup_notice", "false"}};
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

TEST_CASE("migration: the notice round-trips through [migration]") {
    constexpr std::array kNotices {MigrationNotice::None, MigrationNotice::Copied, MigrationNotice::CouldNotRead};

    for (const MigrationNotice s_Notice : kNotices) {
        CAPTURE(static_cast<int>(s_Notice));
        CHECK(fr::ParseMigrationNotice(fr::MigrationNoticeKey(s_Notice)) == s_Notice);
    }

    // Each stored text is its own, and only None stores nothing.
    for (size_t s_A = 0; s_A < kNotices.size(); ++s_A) {
        CHECK(fr::MigrationNoticeKey(kNotices[s_A]).empty() == (kNotices[s_A] == MigrationNotice::None));

        for (size_t s_B = s_A + 1; s_B < kNotices.size(); ++s_B)
            CHECK(fr::MigrationNoticeKey(kNotices[s_A]) != fr::MigrationNoticeKey(kNotices[s_B]));
    }

    // Unknown text, including the notices of the rename design this replaced: none.
    for (const char* s_Text : {"", "turned_off", "rename_failed", "COPIED", "could_not_read_x"}) {
        CAPTURE(s_Text);
        CHECK(fr::ParseMigrationNotice(s_Text) == MigrationNotice::None);
    }
}

TEST_CASE("migration: NextMigrationNotice for every notice, seen or not, and outcome") {
    constexpr std::array kNotices {MigrationNotice::None, MigrationNotice::Copied, MigrationNotice::CouldNotRead};
    constexpr std::array kOutcomes {CopyOutcome::EssentialsGone, CopyOutcome::CouldNotRead, CopyOutcome::NothingToCopy,
                                    CopyOutcome::Copied};

    for (const MigrationNotice s_Notice : kNotices) {
        for (const bool s_Seen : {false, true}) {
            for (const CopyOutcome s_Outcome : kOutcomes) {
                CAPTURE(static_cast<int>(s_Notice));
                CAPTURE(s_Seen);
                CAPTURE(static_cast<int>(s_Outcome));
                const fr::MigrationNoticeState s_Next = fr::NextMigrationNotice({s_Notice, s_Seen}, s_Outcome);

                switch (s_Outcome) {
                    case CopyOutcome::EssentialsGone:
                        // Uninstalled: the notice state goes.
                        CHECK(s_Next.notice == MigrationNotice::None);
                        CHECK_FALSE(s_Next.seen);
                        break;
                    case CopyOutcome::CouldNotRead:
                        CHECK(s_Next.notice == MigrationNotice::CouldNotRead);
                        CHECK_FALSE(s_Next.seen);
                        break;
                    case CopyOutcome::NothingToCopy:
                        if (s_Notice == MigrationNotice::CouldNotRead) {
                            // Read at last: nothing left to say.
                            CHECK(s_Next.notice == MigrationNotice::None);
                            CHECK_FALSE(s_Next.seen);
                        }
                        else {
                            CHECK(s_Next.notice == s_Notice);
                            CHECK(s_Next.seen == s_Seen);
                        }
                        break;
                    case CopyOutcome::Copied:
                        // Shows again, even after an earlier Got it.
                        CHECK(s_Next.notice == MigrationNotice::Copied);
                        CHECK_FALSE(s_Next.seen);
                        break;
                }
            }
        }
    }
}

TEST_CASE("migration: MigrationNoticeText per notice") {
    const fr::MigrationNoticeCopy s_Copied = fr::MigrationNoticeText(MigrationNotice::Copied);
    const fr::MigrationNoticeCopy s_CouldNotRead = fr::MigrationNoticeText(MigrationNotice::CouldNotRead);
    const fr::MigrationNoticeCopy s_None = fr::MigrationNoticeText(MigrationNotice::None);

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
        // Decided at the LoadScene: the copy may start there.
        CHECK(s_Watch.Starting());
        CHECK(s_Watch.LoadSceneCameFirst());
        s_Watch.OnEngineInitialized(true);
        CHECK(s_Watch.Starting());
    }

    SUBCASE("normal start: OnEngineInitialized before any LoadScene, no scene loaded") {
        fr::GameStartWatch s_Watch;
        s_Watch.OnEngineInitialized(false);
        CHECK(s_Watch.Starting());
        CHECK_FALSE(s_Watch.LoadSceneCameFirst());
        s_Watch.OnLoadScene();
        CHECK(s_Watch.Starting());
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
