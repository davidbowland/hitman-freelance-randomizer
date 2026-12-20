#include "doctest.h"

#include "Edition.h"
#include "Migration.h"
#include "SettingsTable.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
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

// The text after the body's last ". ", or the whole body when it has one sentence.
std::string LastSentence(const std::string& p_Body) {
    const size_t s_Break = p_Body.rfind(". ");
    return s_Break == std::string::npos ? p_Body : p_Body.substr(s_Break + 2);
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
                                                             "log_loadout = no\n"
                                                             "[essentials]\n"
                                                             "last_active = 2026-12-20T18:04:05Z\n");

    CHECK(s_Plan.write.size() == 4);
    CHECK(Written(s_Plan, "pickup_notice") == "false");
    CHECK(Written(s_Plan, "npc_item_labels_range") == "35");
    // Written as Essentials had it, not normalized.
    CHECK(Written(s_Plan, "update_channel") == "Beta");
    CHECK(Written(s_Plan, "log_loadout") == "no");
    // `enabled` is each edition's own.
    CHECK_FALSE(Written(s_Plan, "enabled").has_value());
    CHECK(s_Plan.unknown.empty());
    CHECK(s_Plan.invalid.empty());
    CHECK(s_Plan.lastActive == "2026-12-20T18:04:05Z");
}

TEST_CASE("migration: PlanSettingsCopy copies each changed QOL key once") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "safehouse_coin = true\n"
                                                             "fishing_script = false\n"
                                                             "safehouse_coin = false\n");

    CHECK(s_Plan.write.size() == 2);
    CHECK(Written(s_Plan, "safehouse_coin") == "false");
    CHECK(Written(s_Plan, "fishing_script") == "false");
}

TEST_CASE("migration: PlanSettingsCopy leaves out values equal to the row's default") {
    // Essentials writes a default for every key it reads, so a default isn't the player's choice: copying it would
    // overwrite a value the player set in the Randomizer.
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\n"
                                                             "pickup_notice = true\n"
                                                             "safehouse_coin = True\n"
                                                             "fishing_script = 1\n"
                                                             "npc_item_labels_range = 20.0\n"
                                                             "update_channel = Stable\n"
                                                             "auto_update = no\n"
                                                             "npc_item_labels_keys = off\n"
                                                             "[essentials]\n"
                                                             "last_active = 2026-12-20T18:04:05Z\n");

    // Defaults, as written and spelled otherwise ("True", "1", "20.0", "Stable"): not copied, and not invalid.
    for (const char* s_Key : {"pickup_notice", "safehouse_coin", "fishing_script", "npc_item_labels_range",
                              "update_channel", "auto_update"}) {
        CAPTURE(s_Key);
        CHECK_FALSE(Written(s_Plan, s_Key).has_value());
        CHECK_FALSE(Lists(s_Plan.invalid, s_Key));
    }

    // The one the player changed (default true).
    CHECK(s_Plan.write.size() == 1);
    CHECK(Written(s_Plan, "npc_item_labels_keys") == "off");
    CHECK(s_Plan.invalid.empty());
    CHECK(s_Plan.lastActive == "2026-12-20T18:04:05Z");
}

TEST_CASE("migration: PlanSettingsCopy copies a value just off the default") {
    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy("[settings]\nnpc_item_labels_range = 25\n");

    CHECK(Written(s_Plan, "npc_item_labels_range") == "25");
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

TEST_CASE("migration: PlanSettingsCopy reads an empty last_active as absent") {
    for (const char* s_Ini : {"[essentials]\nlast_active =\n", "[essentials]\nlast_active =   \r\n"}) {
        CAPTURE(s_Ini);
        const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy(s_Ini);

        CHECK_FALSE(s_Plan.lastActive.has_value());
        CHECK_FALSE(fr::ShouldCopySettings(s_Plan.lastActive, std::nullopt));
    }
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

TEST_CASE("migration: NoticeAtStart clears only notices no migration will answer") {
    struct Row {
        MigrationNotice current;
        bool migrationFollows;
        MigrationNotice expected;
    };

    constexpr std::array kRows {
        // No migration this session (Essentials gone, or the Randomizer off beside a running Essentials): a failed
        // rename or read has nothing left to ask; "turned off" waits to be seen.
        Row {MigrationNotice::None, false, MigrationNotice::None},
        Row {MigrationNotice::TurnedOff, false, MigrationNotice::TurnedOff},
        Row {MigrationNotice::RenameFailed, false, MigrationNotice::None},
        Row {MigrationNotice::CouldNotRead, false, MigrationNotice::None},
        // A migration follows: kept for its attempt to overwrite.
        Row {MigrationNotice::None, true, MigrationNotice::None},
        Row {MigrationNotice::TurnedOff, true, MigrationNotice::TurnedOff},
        Row {MigrationNotice::RenameFailed, true, MigrationNotice::RenameFailed},
        Row {MigrationNotice::CouldNotRead, true, MigrationNotice::CouldNotRead},
    };

    for (const Row& s_Row : kRows) {
        CAPTURE(static_cast<int>(s_Row.current));
        CAPTURE(s_Row.migrationFollows);
        CHECK(fr::NoticeAtStart(s_Row.current, s_Row.migrationFollows) == s_Row.expected);
    }
}

TEST_CASE("migration: MigrationNoticeText per notice") {
    using fr::MigrationTone;

    SUBCASE("turned off: done; says the settings were copied only when they were; the uninstall steps") {
        const fr::MigrationNoticeCopy s_Copied = fr::MigrationNoticeText(MigrationNotice::TurnedOff, false, true);
        const fr::MigrationNoticeCopy s_NotCopied = fr::MigrationNoticeText(MigrationNotice::TurnedOff, false, false);

        for (const fr::MigrationNoticeCopy& s_Text : {s_Copied, s_NotCopied})
            CHECK(s_Text.tone == MigrationTone::Done);

        // Copied or not, the same title and the same uninstall steps at the end.
        CHECK(s_Copied.title == s_NotCopied.title);
        CHECK(LastSentence(s_Copied.body) == LastSentence(s_NotCopied.body));
        CHECK(LastSentence(s_Copied.body).find("uninstall") != std::string::npos);

        CHECK(s_Copied.body.find("copied your Essentials settings and turned Freelancer Essentials off") !=
              std::string::npos);
        CHECK(s_NotCopied.body.starts_with(
            "Freelancer Randomizer has every Freelancer Essentials feature, so it turned Freelancer Essentials off."));
        CHECK(s_NotCopied.body.find("copied") == std::string::npos);
    }

    SUBCASE("rename failed: paused; says the settings were copied only when they were") {
        const fr::MigrationNoticeCopy s_Copied = fr::MigrationNoticeText(MigrationNotice::RenameFailed, false, true);
        const fr::MigrationNoticeCopy s_NotCopied =
            fr::MigrationNoticeText(MigrationNotice::RenameFailed, false, false);
        CHECK(s_Copied.tone == MigrationTone::Paused);
        CHECK(s_Copied.title == s_NotCopied.title);
        CHECK(s_Copied.title != fr::MigrationNoticeText(MigrationNotice::TurnedOff, false, true).title);
        CHECK(s_Copied.body.starts_with("Freelancer Randomizer copied your Essentials settings, but it couldn't"));
        CHECK(s_NotCopied.body.starts_with("Freelancer Randomizer couldn't turn Freelancer Essentials off."));
        CHECK(s_NotCopied.body.find("copied") == std::string::npos);
        // Both end with how to remove it by hand.
        CHECK(LastSentence(s_Copied.body) == LastSentence(s_NotCopied.body));
        CHECK(LastSentence(s_Copied.body).find("delete FreelancerEssentials.dll") != std::string::npos);
    }

    SUBCASE("could not read: paused; a retry at the next start") {
        const fr::MigrationNoticeCopy s_Text = fr::MigrationNoticeText(MigrationNotice::CouldNotRead, false, false);
        CHECK(s_Text.tone == MigrationTone::Paused);
        CHECK(s_Text.body.find("try again at the next game start") != std::string::npos);
    }

    SUBCASE("none: no words") {
        const fr::MigrationNoticeCopy s_Text = fr::MigrationNoticeText(MigrationNotice::None, false, false);
        CHECK(s_Text.body.empty());
    }

    SUBCASE("unknown keys: one sentence after the notice's own, except when the settings couldn't be read") {
        const std::string s_Sentence = " Some settings from a newer Freelancer Essentials weren't copied. Update "
                                       "Freelancer Randomizer to get them.";

        for (const MigrationNotice s_Notice : {MigrationNotice::TurnedOff, MigrationNotice::RenameFailed}) {
            CAPTURE(static_cast<int>(s_Notice));
            const fr::MigrationNoticeCopy s_Without = fr::MigrationNoticeText(s_Notice, false, true);
            const fr::MigrationNoticeCopy s_With = fr::MigrationNoticeText(s_Notice, true, true);
            CHECK(s_With.body == s_Without.body + s_Sentence);
            CHECK(s_With.title == s_Without.title);
            CHECK(s_With.tone == s_Without.tone);
        }

        CHECK(fr::MigrationNoticeText(MigrationNotice::CouldNotRead, true, false).body ==
              fr::MigrationNoticeText(MigrationNotice::CouldNotRead, false, false).body);
    }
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
