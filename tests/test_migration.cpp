#include "doctest.h"

#include "Migration.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>

namespace {

using fr::MigrationNotice;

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

bool Lists(const std::vector<std::string>& p_Keys, const std::string& p_Key) {
    return std::find(p_Keys.begin(), p_Keys.end(), p_Key) != p_Keys.end();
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

TEST_CASE("migration: PlanSettingsCopy copies Essentials' QOL values") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "enabled = false\n"
                                                             "pickup_notice = false\n"
                                                             "npc_item_labels_range = 35\n"
                                                             "update_channel = Beta\n"
                                                             "log_loadout = yes\n"
                                                             "[essentials]\n"
                                                             "last_active = 2026-12-20T18:04:05Z\n");

    CHECK(s_Plan.write.size() == 4);
    CHECK(Written(s_Plan, "pickup_notice") == "false");
    CHECK(Written(s_Plan, "npc_item_labels_range") == "35");
    // Written as Essentials had it, not normalized.
    CHECK(Written(s_Plan, "update_channel") == "Beta");
    CHECK(Written(s_Plan, "log_loadout") == "yes");
    // `enabled` is each edition's own.
    CHECK_FALSE(Written(s_Plan, "enabled").has_value());
    CHECK(s_Plan.unknown.empty());
    CHECK(s_Plan.invalid.empty());
    CHECK(s_Plan.lastActive == "2026-12-20T18:04:05Z");
}

TEST_CASE("migration: PlanSettingsCopy copies each changed QOL key once") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "safehouse_coin = false\n"
                                                             "fishing_script = false\n"
                                                             "safehouse_coin = true\n");

    CHECK(s_Plan.write.size() == 2);
    CHECK(Written(s_Plan, "safehouse_coin") == "true");
    CHECK(Written(s_Plan, "fishing_script") == "false");
}

TEST_CASE("migration: PlanSettingsCopy reports keys from a newer Essentials") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "pickup_notice = false\n"
                                                             "future_feature = true\n");

    CHECK(Written(s_Plan, "pickup_notice") == "false");
    CHECK_FALSE(Written(s_Plan, "future_feature").has_value());
    CHECK(s_Plan.unknown == std::vector<std::string> {"future_feature"});
    CHECK(s_Plan.invalid.empty());
}

TEST_CASE("migration: PlanSettingsCopy leaves Randomizer-only keys alone") {
    // A Randomizer key in Essentials' file (edited by hand) is known, but not Essentials' to copy.
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\nrandom_loadout = false\n");

    CHECK(s_Plan.write.empty());
    CHECK(s_Plan.unknown.empty());
    CHECK(s_Plan.invalid.empty());
}

TEST_CASE("migration: PlanSettingsCopy skips values the row can't parse") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "pickup_notice = maybe\n"
                                                             "update_channel = nightly\n"
                                                             "npc_item_labels_range = far\n"
                                                             "safehouse_coin =\n"
                                                             "fishing_script = off\n");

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

TEST_CASE("migration: PlanSettingsCopy reads only [settings] and [essentials]") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("pickup_notice = false\n"
                                                             "[updates]\n"
                                                             "last_version = 1.5.0\n"
                                                             "check_for_updates = false\n"
                                                             "[other]\n"
                                                             "safehouse_coin = false\n"
                                                             "last_active = 2026-01-01T00:00:00Z\n"
                                                             "[settings]\n");

    CHECK(s_Plan.write.empty());
    CHECK(s_Plan.unknown.empty());
    CHECK(s_Plan.invalid.empty());
    CHECK_FALSE(s_Plan.lastActive.has_value());
}

TEST_CASE("migration: PlanSettingsCopy of an empty [settings] plans nothing") {
    for (const char* s_Ini : {"", "[settings]\n", "[settings]\n; nothing here\n\n"}) {
        CAPTURE(s_Ini);
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy(s_Ini);

        CHECK(s_Plan.write.empty());
        CHECK(s_Plan.unknown.empty());
        CHECK(s_Plan.invalid.empty());
        CHECK_FALSE(s_Plan.lastActive.has_value());
    }
}

TEST_CASE("migration: ShouldCopySettings copies only settings used since the last copy") {
    const std::optional<std::string> s_None;
    const std::optional<std::string> s_First = "2026-12-20T18:04:05Z";
    const std::optional<std::string> s_Later = "2026-12-21T09:00:00Z";

    // Essentials never ran active: nothing to copy, whatever was copied before.
    CHECK_FALSE(fr::ShouldCopySettings(s_None, s_None));
    CHECK_FALSE(fr::ShouldCopySettings(s_None, s_First));
    // Already copied from this session.
    CHECK_FALSE(fr::ShouldCopySettings(s_First, s_First));
    // Never copied, or used again since.
    CHECK(fr::ShouldCopySettings(s_First, s_None));
    CHECK(fr::ShouldCopySettings(s_Later, s_First));
}

TEST_CASE("migration: the notice round-trips through [migration]") {
    constexpr std::array kNotices {MigrationNotice::None, MigrationNotice::TurnedOff, MigrationNotice::RenameFailed,
                                   MigrationNotice::CouldNotRead};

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

    for (const char* s_Text : {"", "turned off", "TURNED_OFF", "renamed", "could_not_read_x"}) {
        CAPTURE(s_Text);
        CHECK(fr::ParseMigrationNotice(s_Text) == MigrationNotice::None);
    }
}
