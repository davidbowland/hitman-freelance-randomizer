#include "doctest.h"

#include "BugReport.h"
#include "Edition.h"
#include "support/ModSettingsTestUtil.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using fr::ReportRange;

// A log line as the mod writes it: "[2026-12-18 21:00:00.000] text".
std::string L(std::string_view p_Stamp, std::string_view p_Text) {
    return "[" + std::string(p_Stamp) + "] " + std::string(p_Text) + "\n";
}

fr::LocalTime T(std::string_view p_Stamp) {
    return fr::LogLineTime("[" + std::string(p_Stamp) + "] x").value();
}

std::string StartLine(std::string_view p_Stamp, std::string_view p_Map) {
    return L(p_Stamp, fr::MissionStartLine(p_Map));
}

std::string EndLine(std::string_view p_Stamp) {
    return L(p_Stamp, fr::MissionEndLine());
}

bool Has(std::string_view p_Text, std::string_view p_Part) {
    return p_Text.find(p_Part) != std::string_view::npos;
}

constexpr std::string_view kVersionLine = "FreelancerRandomizer 1.4.2 loaded (SDK 4.2.1)";

// A launch with an early config block, a reload's block, and two missions: Mumbai (ended) and Miami (running).
std::string CurrentLog() {
    return L("2026-12-18 19:02:00.000", kVersionLine) + L("2026-12-18 19:02:00.100", "config: old block a") +
           L("2026-12-18 19:02:00.150", "config: old block b") + L("2026-12-18 20:40:00.000", "safehouse visit") +
           L("2026-12-18 20:52:00.000", "config: new block a") + L("2026-12-18 20:52:00.010", "settings: warning") +
           L("2026-12-18 20:52:00.020", "config: new block b") + StartLine("2026-12-18 20:52:30.000", "Mumbai") +
           L("2026-12-18 21:00:00.000", "mumbai event") + EndLine("2026-12-18 21:24:00.000") +
           L("2026-12-18 21:25:00.000", "between missions") + StartLine("2026-12-18 21:31:00.000", "Miami") +
           L("2026-12-18 21:34:59.999", "before the window") + L("2026-12-18 21:35:00.000", "at the window") +
           "  continuation of the line above\n" + L("2026-12-18 21:44:00.000", "miami event");
}

// A previous launch with one finished mission, on the day before.
std::string PreviousLog() {
    return L("2026-12-17 13:00:00.000", "FreelancerRandomizer 1.4.1 loaded (SDK 4.2.1)") +
           L("2026-12-17 13:00:00.100", "config: previous launch") + L("2026-12-17 14:00:00.000", "menu") +
           StartLine("2026-12-17 15:00:00.000", "Sapienza") + L("2026-12-17 15:30:00.000", "sapienza event") +
           EndLine("2026-12-17 16:00:00.000") + L("2026-12-17 16:12:00.000", "quit");
}

const fr::LocalTime kNow = T("2026-12-18 21:45:00.000");

std::vector<std::string_view> Lines(std::string_view p_Text) {
    std::vector<std::string_view> s_Lines;
    size_t s_At = 0;

    while (s_At < p_Text.size()) {
        const size_t s_End = p_Text.find('\n', s_At);
        s_Lines.push_back(p_Text.substr(s_At, s_End - s_At));

        if (s_End == std::string_view::npos)
            break;

        s_At = s_End + 1;
    }

    return s_Lines;
}

fr::ReportContext Context() {
    fr::ReportContext s_Context;
    s_Context.modSettings = &fr::BuiltSettings();
    s_Context.modVersion = "1.4.2";
    s_Context.sdkVersion = "4.2.1";
    s_Context.platform = "Linux (Proton, Wine 9.0)";
    s_Context.map = "Miami";
    s_Context.freelancerMission = true;
    s_Context.localTime = T("2026-12-18 21:45:12.000");
    s_Context.utcOffsetMinutes = -5 * 60;
    s_Context.settings = {{"enabled", "true"}, {"dials", "false"}, {"not_a_table_key", "secret"}};
    s_Context.otherMods = {"Editor", "FreeCam"};
    return s_Context;
}

} // namespace

// --- Log lines ---

TEST_CASE("bug report: a log line's stamp is read as its local time") {
    const auto s_Time = fr::LogLineTime("[2026-12-18 21:35:07.250] text");
    REQUIRE(s_Time);
    CHECK(*s_Time - T("2026-12-18 21:35:07.000") == std::chrono::milliseconds {250});
    CHECK(*s_Time > T("2026-12-18 21:35:07.000"));
    CHECK(fr::LogLineText("[2026-12-18 21:35:07.250] text") == "text");
}

TEST_CASE("bug report: a line without a valid stamp has no time") {
    CHECK_FALSE(fr::LogLineTime("  continuation"));
    CHECK_FALSE(fr::LogLineTime("[2026-13-18 21:35:07.250] bad month"));
    CHECK_FALSE(fr::LogLineTime("[2026-02-30 21:35:07.250] no such day"));
    CHECK_FALSE(fr::LogLineTime("[2026-12-18 24:00:00.000] bad hour"));
    CHECK_FALSE(fr::LogLineTime("[2026-12-18 21:35:07] no millis"));
    CHECK_FALSE(fr::LogLineTime(""));
    CHECK(fr::LogLineText("  continuation") == "  continuation");
}

TEST_CASE("bug report: mission markers are recognized as written") {
    const std::string s_Start = L("2026-12-18 21:31:00.000", fr::MissionStartLine("Miami"));
    const std::string s_Line = s_Start.substr(0, s_Start.size() - 1);
    CHECK(fr::ParseMissionStart(s_Line) == std::optional<std::string>("Miami"));
    CHECK(fr::ParseMissionStart(fr::MissionStartLine("Isle of Sgàil")) == std::optional<std::string>("Isle of Sgàil"));
    CHECK(fr::IsMissionEnd("[2026-12-18 21:58:00.000] " + fr::MissionEndLine()));

    CHECK_FALSE(fr::IsMissionEnd(s_Line));
    CHECK_FALSE(fr::ParseMissionStart("[2026-12-18 21:58:00.000] " + fr::MissionEndLine()));
    CHECK_FALSE(fr::ParseMissionStart("[2026-12-18 21:31:00.000] loaded bricks: mission start"));
    CHECK_FALSE(fr::IsMissionEnd("[2026-12-18 21:31:00.000] the mission ended"));
}

// --- Ranges ---

TEST_CASE("bug report: with no mission and no previous log, the mission and previous launch ranges say why") {
    const std::string s_Current = L("2026-12-18 21:00:00.000", kVersionLine) + L("2026-12-18 21:10:00.000", "menu");
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});

    CHECK(fr::Availability(ReportRange::Last10Min, s_Logs).available);
    CHECK(fr::Availability(ReportRange::LastHour, s_Logs).available);
    CHECK(fr::Availability(ReportRange::ThisLaunch, s_Logs).available);

    const auto s_This = fr::Availability(ReportRange::ThisMission, s_Logs);
    const auto s_Previous = fr::Availability(ReportRange::PreviousMission, s_Logs);
    const auto s_Launch = fr::Availability(ReportRange::PreviousLaunch, s_Logs);
    CHECK_FALSE(s_This.available);
    CHECK(s_This.reason == "Unavailable: play a mission first");
    CHECK_FALSE(s_Previous.available);
    CHECK(s_Previous.reason == "Unavailable: play a mission first");
    CHECK_FALSE(s_Launch.available);
    CHECK(s_Launch.reason == "Unavailable: the mod has no logs from an earlier launch");

    CHECK(fr::DefaultRange(s_Logs) == ReportRange::Last10Min);
    CHECK(fr::Span(ReportRange::ThisMission, s_Logs, kNow).empty());
    CHECK(fr::SliceLog(ReportRange::PreviousLaunch, s_Logs, kNow).empty());
}

TEST_CASE("bug report: with one mission logged, previous mission says only one mission was logged") {
    const std::string s_Current = L("2026-12-18 21:00:00.000", kVersionLine) +
                                  StartLine("2026-12-18 21:31:00.000", "Miami") + L("2026-12-18 21:40:00.000", "x");
    // A previous log without missions does not help.
    const std::string s_Previous = L("2026-12-17 13:00:00.000", kVersionLine);
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});

    CHECK(fr::Availability(ReportRange::ThisMission, s_Logs).available);
    const auto s_Availability = fr::Availability(ReportRange::PreviousMission, s_Logs);
    CHECK_FALSE(s_Availability.available);
    CHECK(s_Availability.reason == "Unavailable: the mod has logged only one mission");
    CHECK(fr::Availability(ReportRange::PreviousLaunch, s_Logs).available);
    CHECK(fr::DefaultRange(s_Logs) == ReportRange::ThisMission);
}

TEST_CASE("bug report: an empty previous log counts as none") {
    const std::string s_Current = L("2026-12-18 21:00:00.000", kVersionLine);
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::string_view()});
    CHECK_FALSE(fr::Availability(ReportRange::PreviousLaunch, s_Logs).available);
    CHECK(fr::ZipEntries(Context(), "", ReportRange::ThisLaunch, s_Logs, kNow, "").size() == 2);
}

TEST_CASE("bug report: every range is available with two missions and a previous log") {
    const std::string s_Current = CurrentLog();
    const std::string s_Previous = PreviousLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});

    for (const ReportRange s_Range : fr::kReportRanges) {
        CAPTURE(fr::Label(s_Range));
        CHECK(fr::Availability(s_Range, s_Logs).available);
        CHECK_FALSE(fr::Span(s_Range, s_Logs, kNow).empty());
    }
}

TEST_CASE("bug report: spans show each range's times") {
    const std::string s_Current = CurrentLog();
    const std::string s_Previous = PreviousLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});

    CHECK(fr::Span(ReportRange::Last10Min, s_Logs, kNow) == "9:35 PM \xE2\x80\x93 now");
    CHECK(fr::Span(ReportRange::LastHour, s_Logs, kNow) == "8:45 PM \xE2\x80\x93 now");
    CHECK(fr::Span(ReportRange::ThisMission, s_Logs, kNow) == "9:31 PM \xE2\x80\x93 now (14 min)");
    CHECK(fr::Span(ReportRange::PreviousMission, s_Logs, kNow) == "8:52 PM \xE2\x80\x93 9:24 PM");
    CHECK(fr::Span(ReportRange::ThisLaunch, s_Logs, kNow) == "7:02 PM \xE2\x80\x93 now");
    CHECK(fr::Span(ReportRange::PreviousLaunch, s_Logs, kNow) == "Dec 17, 1:00 PM \xE2\x80\x93 4:12 PM");
}

TEST_CASE("bug report: a finished mission's span ends at its end marker") {
    const std::string s_Current = L("2026-12-18 21:00:00.000", kVersionLine) +
                                  StartLine("2026-12-18 21:31:00.000", "Miami") + EndLine("2026-12-18 21:58:00.000") +
                                  L("2026-12-18 22:05:00.000", "safehouse");
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    CHECK(fr::Span(ReportRange::ThisMission, s_Logs, T("2026-12-18 22:10:00.000")) == "9:31 PM \xE2\x80\x93 9:58 PM");
}

TEST_CASE("bug report: a span reads midnight and noon as 12") {
    const std::string s_Current = L("2026-12-18 00:05:00.000", kVersionLine);
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    CHECK(fr::Span(ReportRange::ThisLaunch, s_Logs, T("2026-12-18 12:30:00.000")) == "12:05 AM \xE2\x80\x93 now");
    CHECK(fr::Span(ReportRange::Last10Min, s_Logs, T("2026-12-18 12:30:00.000")) == "12:20 PM \xE2\x80\x93 now");
    // The window started the day before.
    CHECK(fr::Span(ReportRange::LastHour, s_Logs, T("2026-12-18 00:30:00.000")) == "Dec 17, 11:30 PM \xE2\x80\x93 now");
}

// --- Slices ---

TEST_CASE("bug report: last 10 minutes holds the window's lines and the session header, nothing else") {
    const std::string s_Current = CurrentLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    const std::string s_Slice = fr::SliceLog(ReportRange::Last10Min, s_Logs, kNow);

    CHECK(Lines(s_Slice) == std::vector<std::string_view> {
                                "[2026-12-18 19:02:00.000] FreelancerRandomizer 1.4.2 loaded (SDK 4.2.1)",
                                "[2026-12-18 20:52:00.000] config: new block a",
                                "[2026-12-18 20:52:00.020] config: new block b",
                                "[2026-12-18 21:35:00.000] at the window",
                                "  continuation of the line above",
                                "[2026-12-18 21:44:00.000] miami event",
                            });
}

TEST_CASE("bug report: last hour starts an hour before now") {
    const std::string s_Current = CurrentLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    const std::string s_Slice = fr::SliceLog(ReportRange::LastHour, s_Logs, kNow);
    const auto s_Lines = Lines(s_Slice);

    REQUIRE(s_Lines.size() >= 3);
    CHECK(s_Lines[0] == "[2026-12-18 19:02:00.000] FreelancerRandomizer 1.4.2 loaded (SDK 4.2.1)");
    // The newest config block is inside the window, so the old one is not added.
    CHECK_FALSE(Has(s_Slice, "old block"));
    CHECK_FALSE(Has(s_Slice, "safehouse visit"));
    CHECK(s_Lines[1] == "[2026-12-18 20:52:00.000] config: new block a");
    CHECK(Has(s_Slice, "settings: warning"));
    CHECK(Has(s_Slice, "mumbai event"));
    CHECK(Has(s_Slice, "miami event"));
}

TEST_CASE("bug report: a window with no lines still has the session header") {
    const std::string s_Current = CurrentLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    const std::string s_Slice = fr::SliceLog(ReportRange::Last10Min, s_Logs, T("2026-12-19 03:00:00.000"));
    CHECK(Lines(s_Slice) == std::vector<std::string_view> {
                                "[2026-12-18 19:02:00.000] FreelancerRandomizer 1.4.2 loaded (SDK 4.2.1)",
                                "[2026-12-18 20:52:00.000] config: new block a",
                                "[2026-12-18 20:52:00.020] config: new block b",
                            });
}

TEST_CASE("bug report: the launch ranges use the whole log") {
    const std::string s_Current = CurrentLog();
    const std::string s_Previous = PreviousLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});
    CHECK(fr::SliceLog(ReportRange::ThisLaunch, s_Logs, kNow) == s_Current);
    CHECK(fr::SliceLog(ReportRange::PreviousLaunch, s_Logs, kNow) == s_Previous);
}

TEST_CASE("bug report: a log with Windows line ends is sliced into lines") {
    const std::string s_Current = "[2026-12-18 21:00:00.000] v\r\n[2026-12-18 21:44:00.000] late\r\n";
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    CHECK(fr::SliceLog(ReportRange::Last10Min, s_Logs, kNow) ==
          "[2026-12-18 21:00:00.000] v\n[2026-12-18 21:44:00.000] late\n");
}

TEST_CASE("bug report: this mission runs from its start marker to the end of the log while it is running") {
    const std::string s_Current = CurrentLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    const std::string s_Slice = fr::SliceLog(ReportRange::ThisMission, s_Logs, kNow);
    const auto s_Lines = Lines(s_Slice);

    REQUIRE(s_Lines.size() == 8);
    CHECK(s_Lines[0] == "[2026-12-18 19:02:00.000] FreelancerRandomizer 1.4.2 loaded (SDK 4.2.1)");
    CHECK(s_Lines[1] == "[2026-12-18 20:52:00.000] config: new block a");
    CHECK(s_Lines[2] == "[2026-12-18 20:52:00.020] config: new block b");
    CHECK(s_Lines[3] == "[2026-12-18 21:31:00.000] mission marker: start Miami");
    CHECK(s_Lines[7] == "[2026-12-18 21:44:00.000] miami event");
    CHECK_FALSE(Has(s_Slice, "mumbai event"));
    CHECK_FALSE(Has(s_Slice, "between missions"));
}

TEST_CASE("bug report: a mission ends at its end marker") {
    const std::string s_Current = CurrentLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    const std::string s_Slice = fr::SliceLog(ReportRange::PreviousMission, s_Logs, kNow);

    CHECK(Lines(s_Slice) == std::vector<std::string_view> {
                                "[2026-12-18 19:02:00.000] FreelancerRandomizer 1.4.2 loaded (SDK 4.2.1)",
                                "[2026-12-18 20:52:00.000] config: new block a",
                                "[2026-12-18 20:52:00.020] config: new block b",
                                "[2026-12-18 20:52:30.000] mission marker: start Mumbai",
                                "[2026-12-18 21:00:00.000] mumbai event",
                                "[2026-12-18 21:24:00.000] mission marker: end",
                            });
}

TEST_CASE("bug report: with one mission this launch, previous mission is the previous log's newest") {
    const std::string s_Current = L("2026-12-18 21:00:00.000", kVersionLine) +
                                  StartLine("2026-12-18 21:31:00.000", "Miami") + L("2026-12-18 21:40:00.000", "x");
    const std::string s_Previous =
        PreviousLog() + StartLine("2026-12-17 16:20:00.000", "Berlin") + L("2026-12-17 16:25:00.000", "berlin event");
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});
    const std::string s_Slice = fr::SliceLog(ReportRange::PreviousMission, s_Logs, kNow);

    // The game closed during Berlin: it runs to the end of that log, under that log's header.
    CHECK(Lines(s_Slice) == std::vector<std::string_view> {
                                "[2026-12-17 13:00:00.000] FreelancerRandomizer 1.4.1 loaded (SDK 4.2.1)",
                                "[2026-12-17 13:00:00.100] config: previous launch",
                                "[2026-12-17 16:20:00.000] mission marker: start Berlin",
                                "[2026-12-17 16:25:00.000] berlin event",
                            });
    CHECK(fr::Span(ReportRange::PreviousMission, s_Logs, kNow) == "Dec 17, 4:20 PM \xE2\x80\x93 4:25 PM");
}

TEST_CASE("bug report: a start marker with no end before the next one ends that mission") {
    const std::string s_Current = L("2026-12-18 21:00:00.000", kVersionLine) +
                                  StartLine("2026-12-18 21:10:00.000", "Paris") + L("2026-12-18 21:11:00.000", "p") +
                                  StartLine("2026-12-18 21:20:00.000", "Dubai") + L("2026-12-18 21:21:00.000", "d");
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    const std::string s_Previous = fr::SliceLog(ReportRange::PreviousMission, s_Logs, kNow);
    const std::string s_This = fr::SliceLog(ReportRange::ThisMission, s_Logs, kNow);

    CHECK(Has(s_Previous, "start Paris"));
    CHECK(Has(s_Previous, "] p\n"));
    CHECK_FALSE(Has(s_Previous, "Dubai"));
    CHECK(Has(s_This, "start Dubai"));
    CHECK_FALSE(Has(s_This, "Paris"));
}

TEST_CASE("bug report: previous mission is the newest mission before this mission, in either log") {
    const std::string s_None = L("2026-12-18 21:00:00.000", kVersionLine) + L("2026-12-18 21:10:00.000", "menu");
    const std::string s_One = L("2026-12-18 21:00:00.000", kVersionLine) +
                              StartLine("2026-12-18 21:31:00.000", "Miami") + L("2026-12-18 21:40:00.000", "miami");
    const std::string s_Two = L("2026-12-18 21:00:00.000", kVersionLine) +
                              StartLine("2026-12-18 21:10:00.000", "Paris") + EndLine("2026-12-18 21:20:00.000") +
                              StartLine("2026-12-18 21:31:00.000", "Miami") + L("2026-12-18 21:40:00.000", "miami");
    const std::string s_PrevNone = L("2026-12-17 13:00:00.000", "old version") + L("2026-12-17 13:05:00.000", "menu");
    const std::string s_PrevOne = L("2026-12-17 13:00:00.000", "old version") +
                                  L("2026-12-17 13:00:00.100", "config: previous launch") +
                                  StartLine("2026-12-17 15:00:00.000", "Sapienza") +
                                  L("2026-12-17 15:30:00.000", "sapienza") + EndLine("2026-12-17 16:00:00.000");

    SUBCASE("no mission in either log") {
        for (const std::optional<std::string_view> s_Previous :
             {std::optional<std::string_view>(), std::optional<std::string_view>(s_PrevNone)}) {
            const fr::ParsedLogs s_Logs = fr::Parse({s_None, s_Previous});
            CHECK(fr::Availability(ReportRange::ThisMission, s_Logs).reason == "Unavailable: play a mission first");
            CHECK(fr::Availability(ReportRange::PreviousMission, s_Logs).reason == "Unavailable: play a mission first");
            CHECK(fr::DefaultRange(s_Logs) == ReportRange::Last10Min);
            CHECK(fr::Span(ReportRange::PreviousMission, s_Logs, kNow).empty());
            CHECK(fr::SliceLog(ReportRange::PreviousMission, s_Logs, kNow).empty());
        }
    }

    SUBCASE("none this launch: previous mission is the previous log's newest") {
        const fr::ParsedLogs s_Logs = fr::Parse({s_None, s_PrevOne});
        const auto s_This = fr::Availability(ReportRange::ThisMission, s_Logs);
        CHECK_FALSE(s_This.available);
        CHECK(s_This.reason == "Unavailable: play a mission first");
        CHECK(fr::Availability(ReportRange::PreviousMission, s_Logs).available);
        CHECK(fr::DefaultRange(s_Logs) == ReportRange::Last10Min);
        CHECK(fr::Span(ReportRange::PreviousMission, s_Logs, kNow) == "Dec 17, 3:00 PM \xE2\x80\x93 4:00 PM");
        CHECK(Lines(fr::SliceLog(ReportRange::PreviousMission, s_Logs, kNow)) ==
              std::vector<std::string_view> {
                  "[2026-12-17 13:00:00.000] old version",
                  "[2026-12-17 13:00:00.100] config: previous launch",
                  "[2026-12-17 15:00:00.000] mission marker: start Sapienza",
                  "[2026-12-17 15:30:00.000] sapienza",
                  "[2026-12-17 16:00:00.000] mission marker: end",
              });
    }

    SUBCASE("one this launch and none before it: only one mission") {
        for (const std::optional<std::string_view> s_Previous :
             {std::optional<std::string_view>(), std::optional<std::string_view>(s_PrevNone)}) {
            const fr::ParsedLogs s_Logs = fr::Parse({s_One, s_Previous});
            CHECK(fr::Availability(ReportRange::ThisMission, s_Logs).available);
            CHECK(fr::Availability(ReportRange::PreviousMission, s_Logs).reason ==
                  "Unavailable: the mod has logged only one mission");
            CHECK(fr::DefaultRange(s_Logs) == ReportRange::ThisMission);
            CHECK(fr::Span(ReportRange::PreviousMission, s_Logs, kNow).empty());
        }
    }

    SUBCASE("one this launch and one before it: the previous log's") {
        const fr::ParsedLogs s_Logs = fr::Parse({s_One, s_PrevOne});
        CHECK(fr::Availability(ReportRange::PreviousMission, s_Logs).available);
        CHECK(fr::DefaultRange(s_Logs) == ReportRange::ThisMission);
        CHECK(fr::Span(ReportRange::PreviousMission, s_Logs, kNow) == "Dec 17, 3:00 PM \xE2\x80\x93 4:00 PM");
        CHECK(Has(fr::SliceLog(ReportRange::PreviousMission, s_Logs, kNow), "start Sapienza"));
        CHECK(fr::Span(ReportRange::ThisMission, s_Logs, kNow) == "9:31 PM \xE2\x80\x93 now (14 min)");
    }

    SUBCASE("two this launch: the second-newest, whatever the previous log holds") {
        for (const std::optional<std::string_view> s_Previous :
             {std::optional<std::string_view>(), std::optional<std::string_view>(s_PrevNone),
              std::optional<std::string_view>(s_PrevOne)}) {
            const fr::ParsedLogs s_Logs = fr::Parse({s_Two, s_Previous});
            CHECK(fr::DefaultRange(s_Logs) == ReportRange::ThisMission);
            CHECK(fr::Span(ReportRange::PreviousMission, s_Logs, kNow) == "9:10 PM \xE2\x80\x93 9:20 PM");
            const std::string s_Slice = fr::SliceLog(ReportRange::PreviousMission, s_Logs, kNow);
            CHECK(Has(s_Slice, "start Paris"));
            CHECK_FALSE(Has(s_Slice, "Sapienza"));
            CHECK_FALSE(Has(s_Slice, "Miami"));
        }
    }
}

TEST_CASE("bug report: a mission running for under a minute shows no minutes") {
    const std::string s_Current =
        L("2026-12-18 21:00:00.000", kVersionLine) + StartLine("2026-12-18 21:44:30.000", "Miami");
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    CHECK(fr::Span(ReportRange::ThisMission, s_Logs, kNow) == "9:44 PM \xE2\x80\x93 now");
    CHECK(fr::Span(ReportRange::ThisMission, s_Logs, T("2026-12-18 21:45:30.000")) ==
          "9:44 PM \xE2\x80\x93 now (1 min)");
}

TEST_CASE("bug report: parsing the logs finds their lines, stamps, config lines and missions") {
    const std::string s_Current = CurrentLog();
    const std::string s_Previous = PreviousLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});

    // The parse found the lines, the stamps, the config lines and both missions.
    CHECK(s_Logs.current.lines.size() == 16);
    CHECK(s_Logs.current.stamped.size() == 15);
    CHECK(s_Logs.current.configLines == std::vector<size_t> {1, 2, 4, 6});
    REQUIRE(s_Logs.current.missions.size() == 2);
    CHECK(s_Logs.current.missions[0].ended);
    CHECK_FALSE(s_Logs.current.missions[1].ended);
    REQUIRE(s_Logs.previous);
    CHECK(s_Logs.previous->missions.size() == 1);

    // The parsed logs give the same spans as the raw logs.
    CHECK(fr::Span(ReportRange::Last10Min, s_Logs, kNow) == "9:35 PM \xE2\x80\x93 now");
    CHECK(fr::Span(ReportRange::ThisMission, s_Logs, kNow) == "9:31 PM \xE2\x80\x93 now (14 min)");
    CHECK(fr::Span(ReportRange::PreviousMission, s_Logs, kNow) == "8:52 PM \xE2\x80\x93 9:24 PM");
    CHECK(fr::Span(ReportRange::ThisLaunch, s_Logs, kNow) == "7:02 PM \xE2\x80\x93 now");
    CHECK(fr::Span(ReportRange::PreviousLaunch, s_Logs, kNow) == "Dec 17, 1:00 PM \xE2\x80\x93 4:12 PM");
    CHECK(fr::DefaultRange(s_Logs) == ReportRange::ThisMission);
    CHECK(fr::SliceLog(ReportRange::ThisLaunch, s_Logs, kNow) == s_Current);

    // An empty previous log parses as none.
    CHECK_FALSE(fr::Parse({s_Current, std::string_view()}).previous);
}

TEST_CASE("bug report: a summary of the logs gives the same ranges as the logs") {
    const std::string s_Current = CurrentLog();
    const std::string s_Previous = PreviousLog();
    const std::string s_OneMission =
        L("2026-12-18 21:00:00.000", kVersionLine) + StartLine("2026-12-18 21:10:00.000", "Miami");
    const std::string s_Unstamped = "no stamp here\n";
    const fr::ReportLogs s_Cases[] = {
        {s_Current, s_Previous},    {s_Current, std::nullopt},   {s_OneMission, std::nullopt},
        {s_OneMission, s_Previous}, {s_Unstamped, std::nullopt}, {"", std::nullopt},
    };

    for (const fr::ReportLogs& s_Raw : s_Cases) {
        const fr::ParsedLogs s_Logs = fr::Parse(s_Raw);
        const fr::ReportLogSummary s_Summary = fr::Summarize(s_Logs);
        CHECK(s_Summary.defaultRange == fr::DefaultRange(s_Logs));

        for (const ReportRange s_Range : fr::kReportRanges) {
            CAPTURE(fr::Label(s_Range));
            CHECK(fr::Availability(s_Range, s_Summary).available == fr::Availability(s_Range, s_Logs).available);
            CHECK(fr::Availability(s_Range, s_Summary).reason == fr::Availability(s_Range, s_Logs).reason);
            CHECK(fr::Span(s_Range, s_Summary, kNow) == fr::Span(s_Range, s_Logs, kNow));
        }
    }

    // The summary's spans follow "now" with no log text.
    const fr::ReportLogSummary s_Summary = fr::Summarize(fr::Parse({s_Current, s_Previous}));
    CHECK(fr::Span(ReportRange::ThisMission, s_Summary, T("2026-12-18 21:51:00.000")) ==
          "9:31 PM \xE2\x80\x93 now (20 min)");
    CHECK(fr::Span(ReportRange::Last10Min, s_Summary, T("2026-12-18 21:51:00.000")) == "9:41 PM \xE2\x80\x93 now");
    CHECK(fr::Span(ReportRange::PreviousMission, s_Summary, kNow) == "8:52 PM \xE2\x80\x93 9:24 PM");
    CHECK(fr::Span(ReportRange::PreviousLaunch, s_Summary, kNow) == "Dec 17, 1:00 PM \xE2\x80\x93 4:12 PM");
    // A log with no stamped line: this launch runs from now.
    CHECK(fr::Span(ReportRange::ThisLaunch, fr::Summarize(fr::Parse({s_Unstamped, std::nullopt})), kNow) ==
          "9:45 PM \xE2\x80\x93 now");
}

TEST_CASE("bug report: the player's pick stays while the logs can build it, else the default takes over") {
    const std::string s_Current = CurrentLog();
    const std::string s_Previous = PreviousLog();
    const std::string s_NoMission = L("2026-12-18 21:00:00.000", kVersionLine);
    const fr::ReportLogSummary s_All = fr::Summarize(fr::Parse({s_Current, s_Previous}));
    const fr::ReportLogSummary s_Bare = fr::Summarize(fr::Parse({s_NoMission, std::nullopt}));

    // No pick: the default, which is This mission with a mission logged, else Last 10 minutes.
    fr::RangeChoice s_Choice = fr::ReconcileRange(ReportRange::LastHour, false, s_All);
    CHECK(s_Choice.range == ReportRange::ThisMission);
    CHECK_FALSE(s_Choice.picked);
    s_Choice = fr::ReconcileRange(ReportRange::ThisMission, false, s_Bare);
    CHECK(s_Choice.range == ReportRange::Last10Min);
    CHECK_FALSE(s_Choice.picked);

    // A pick the logs build stays picked.
    s_Choice = fr::ReconcileRange(ReportRange::PreviousLaunch, true, s_All);
    CHECK(s_Choice.range == ReportRange::PreviousLaunch);
    CHECK(s_Choice.picked);
    s_Choice = fr::ReconcileRange(ReportRange::LastHour, true, s_Bare);
    CHECK(s_Choice.range == ReportRange::LastHour);
    CHECK(s_Choice.picked);

    // A pick the new logs can't build gives way to the default and is forgotten.
    s_Choice = fr::ReconcileRange(ReportRange::PreviousLaunch, true, s_Bare);
    CHECK(s_Choice.range == ReportRange::Last10Min);
    CHECK_FALSE(s_Choice.picked);
}

TEST_CASE("bug report: only complete log lines are kept") {
    CHECK(fr::CompleteLines("one\ntwo\nthre") == "one\ntwo\n");
    CHECK(fr::CompleteLines("one\ntwo\n") == "one\ntwo\n");
    CHECK(fr::CompleteLines("one\r\npart") == "one\r\n");
    CHECK(fr::CompleteLines("no line end yet").empty());
    CHECK(fr::CompleteLines("").empty());
}

TEST_CASE("bug report: this launch's log is .new.log only when it is no older than .log") {
    using Names = fr::ReportLogNames;
    const auto s_Is = [](const Names& p_Names, std::string_view p_Current, std::string_view p_Previous) {
        return p_Names.current == p_Current && p_Names.previous == p_Previous;
    };

    // The usual launch: .log, and the launch before's renamed to .prev.log.
    CHECK(s_Is(fr::ChooseLogNames("FreelancerRandomizer", 100, std::nullopt), "FreelancerRandomizer.log",
               "FreelancerRandomizer.prev.log"));
    CHECK(s_Is(fr::ChooseLogNames("FreelancerRandomizer", std::nullopt, std::nullopt), "FreelancerRandomizer.log",
               "FreelancerRandomizer.prev.log"));
    // The rename failed: this launch writes .new.log, and .log is the launch before's.
    CHECK(s_Is(fr::ChooseLogNames("FreelancerRandomizer", 100, 200), "FreelancerRandomizer.new.log",
               "FreelancerRandomizer.log"));
    CHECK(s_Is(fr::ChooseLogNames("FreelancerRandomizer", 100, 100), "FreelancerRandomizer.new.log",
               "FreelancerRandomizer.log"));
    CHECK(s_Is(fr::ChooseLogNames("FreelancerRandomizer", std::nullopt, 200), "FreelancerRandomizer.new.log",
               "FreelancerRandomizer.log"));
    // A .new.log older than .log is left from an earlier launch.
    CHECK(s_Is(fr::ChooseLogNames("FreelancerRandomizer", 300, 200), "FreelancerRandomizer.log",
               "FreelancerRandomizer.prev.log"));
}

TEST_CASE("bug report: the log names follow the given base") {
    const auto s_Is = [](const fr::ReportLogNames& p_Names, std::string_view p_Current, std::string_view p_Previous) {
        return p_Names.current == p_Current && p_Names.previous == p_Previous;
    };

    CHECK(s_Is(fr::ChooseLogNames("FreelancerEssentials", 100, std::nullopt), "FreelancerEssentials.log",
               "FreelancerEssentials.prev.log"));
    CHECK(s_Is(fr::ChooseLogNames("FreelancerEssentials", 100, 200), "FreelancerEssentials.new.log",
               "FreelancerEssentials.log"));
}

TEST_CASE("bug report: where the player is reads as the map's name") {
    // Scene paths as the variant table lists them (Variants.cpp), any case.
    CHECK(fr::WhereText("assembly:/_pro/scenes/missions/mumbai/scene_mongoose_mild_ludo.entity", true,
                        fr::MissionKind::Freelancer) == "Mumbai: Freelancer mission (mild)");
    CHECK(fr::WhereText("assembly:/_pro/scenes/missions/mumbai/scene_mongoose_hot_ludo.entity", true,
                        fr::MissionKind::Freelancer) == "Mumbai: Freelancer mission (hot)");
    CHECK(fr::WhereText("assembly:/_PRO/Scenes/Missions/CoastalTown/scene_costaltown_mild_bingo.entity", true,
                        fr::MissionKind::Freelancer) == "Sapienza: Freelancer mission (mild)");
    CHECK(fr::WhereText("assembly:/_pro/scenes/missions/skunk/scene_skunk_hot_solitaire.entity", true,
                        fr::MissionKind::Freelancer) == "Whittleton Creek: Freelancer mission (hot)");
    CHECK(fr::WhereText("assembly:/_pro/scenes/missions/theark/scene_magpie_mild_whist.entity", false,
                        fr::MissionKind::None) == "Isle of Sgail (mild)");

    // The safehouse and the main menu.
    CHECK(fr::WhereText("assembly:/_pro/scenes/missions/snug/scene_vanilla.entity", false, fr::MissionKind::None) ==
          "Safehouse");
    CHECK(fr::WhereText("assembly:/_PRO/Scenes/Missions/SNUG/scene_snug_vanilla.entity", false,
                        fr::MissionKind::None) == "Safehouse");
    CHECK(fr::WhereText("assembly:/_pro/scenes/frontend/mainmenu.entity", false, fr::MissionKind::None) == "Main menu");

    // Any other scene: its path.
    CHECK(fr::WhereText("assembly:/_pro/scenes/missions/mumbai/scene_mumbai.entity", false, fr::MissionKind::None) ==
          "assembly:/_pro/scenes/missions/mumbai/scene_mumbai.entity");
    CHECK(fr::WhereText("assembly:/_pro/scenes/missions/x/scene_new.entity", true, fr::MissionKind::Freelancer) ==
          "assembly:/_pro/scenes/missions/x/scene_new.entity (Freelancer mission)");
    CHECK(fr::WhereText("", true, fr::MissionKind::Freelancer).empty());

    // report.txt and the form carry it.
    fr::ReportContext s_Context = Context();
    s_Context.map = fr::WhereText("assembly:/_pro/scenes/missions/mumbai/scene_mongoose_mild_ludo.entity", true,
                                  fr::MissionKind::Freelancer);
    CHECK(Has(fr::ReportText(s_Context, "x", ReportRange::Last10Min, ""), "Map: Mumbai: Freelancer mission (mild)\n"));
    CHECK(fr::FormFieldsFor(s_Context, "x", ReportRange::Last10Min, "").where == "Mumbai: Freelancer mission (mild)");
}

TEST_CASE("bug report: a campaign or escalation scene reads as its mission folder") {
    const auto s_Where = [](std::string_view p_Type, std::string_view p_Scene) {
        return fr::WhereText(p_Scene, fr::IsFreelancerMission(p_Type, p_Scene), fr::MissionKindOf(p_Type, p_Scene));
    };
    const std::string s_Paris = "assembly:/_pro/scenes/missions/paris/_scene_paris.entity";
    CHECK(s_Where("mission", s_Paris) == "paris");
    CHECK(s_Where("escalation", "assembly:/_PRO/Scenes/Missions/CoastalTown/_scene_mamba.entity") == "CoastalTown");
    // A folder in the mission's folder.
    CHECK(s_Where("mission", "assembly:/_pro/scenes/missions/golden/mission_gecko/scene_gecko_basic.entity") ==
          "golden");
    // In no mission folder, or of another type: the path.
    CHECK(s_Where("mission", "assembly:/_pro/scenes/missions/scene_new.entity") ==
          "assembly:/_pro/scenes/missions/scene_new.entity");
    CHECK(s_Where("mission", "assembly:/_pro/scenes/other/scene_new.entity") ==
          "assembly:/_pro/scenes/other/scene_new.entity");
    CHECK(s_Where("elusive", s_Paris) == s_Paris);
    // The menu and the safehouse keep their names whatever the type.
    CHECK(s_Where("mission", "assembly:/_pro/scenes/frontend/mainmenu.entity") == "Main menu");

    // report.txt keeps the whole path beside the name.
    fr::ReportContext s_Context = Context();
    s_Context.edition = fr::Edition::Backup;
    s_Context.modSettings = &fr::test::SettingsOf(fr::Edition::Backup);
    s_Context.missionKind = fr::MissionKind::Campaign;
    s_Context.scene = s_Paris;
    s_Context.map = s_Where("mission", s_Paris);
    CHECK(Has(fr::ReportText(s_Context, "x", ReportRange::Last10Min, ""), "Map: paris\nScene: " + s_Paris + "\n"));

    // A Freelancer mission's report has no such line.
    s_Context.missionKind = fr::MissionKind::Freelancer;
    CHECK_FALSE(Has(fr::ReportText(s_Context, "x", ReportRange::Last10Min, ""), "Scene:"));
}

// --- Redaction ---

TEST_CASE("bug report: user names in home folder paths become <user>") {
    CHECK(fr::Redact("loaded C:\\Users\\Alice\\AppData\\x.dll ok", "") ==
          "loaded C:\\Users\\<user>\\AppData\\x.dll ok");
    CHECK(fr::Redact("d:/users/Bob Smith/Games", "") == "d:/users/<user>/Games");
    CHECK(fr::Redact("path \\\\?\\E:\\USERS\\carol\\file", "") == "path \\\\?\\E:\\USERS\\<user>\\file");
    CHECK(fr::Redact("Z:\\home\\deck\\.steam\\steamapps", "") == "Z:\\home\\<user>\\.steam\\steamapps");
    CHECK(fr::Redact("at /home/deck/.local/share", "") == "at /home/<user>/.local/share");
    CHECK(fr::Redact("{\"path\":\"C:\\\\Users\\\\dave\\\\Saved\"}", "") ==
          "{\"path\":\"C:\\\\Users\\\\<user>\\\\Saved\"}");
    CHECK(fr::Redact("in C:\\Users\\erin", "") == "in C:\\Users\\<user>");
    // " (" ends a name, so a note after the path survives; a name with a space is still redacted whole.
    CHECK(fr::Redact("C:\\Users\\erin (error 5)", "") == "C:\\Users\\<user> (error 5)");
    CHECK(fr::Redact("C:\\Users\\John Smith\\x", "") == "C:\\Users\\<user>\\x");
    CHECK(fr::Redact("C:\\Users\\John Smith (error 5)", "") == "C:\\Users\\<user> (error 5)");
    // Fedora Atomic and Bazzite keep homes under /var/home; Proton's form on any drive, either slash, any case.
    CHECK(fr::Redact("at /var/home/kim/.local/share", "") == "at /var/home/<user>/.local/share");
    CHECK(fr::Redact("Z:\\var\\home\\lee\\x", "") == "Z:\\var\\home\\<user>\\x");
    CHECK(fr::Redact("y:/VAR/Home/max/x", "") == "y:/VAR/Home/<user>/x");
    CHECK(fr::Redact("Z:\\var/home\\\\ned\\x", "") == "Z:\\var/home\\\\<user>\\x");
}

TEST_CASE("bug report: user names in removable drive paths become <user>") {
    // The Deck's SD card and other drives mount under /run/media/<name> or /media/<name>.
    CHECK(fr::Redact("at /run/media/deck/SD/steamapps", "") == "at /run/media/<user>/SD/steamapps");
    CHECK(fr::Redact("at /media/Frank Lee/Games", "") == "at /media/<user>/Games");
    // Proton's forms, any drive letter, either slash, any case, runs of slashes.
    CHECK(fr::Redact("Z:\\run\\media\\deck\\x", "") == "Z:\\run\\media\\<user>\\x");
    CHECK(fr::Redact("y:/RUN/Media/gina/x", "") == "y:/RUN/Media/<user>/x");
    CHECK(fr::Redact("Z:\\Media\\hank\\x", "") == "Z:\\Media\\<user>\\x");
    CHECK(fr::Redact("path \\\\?\\Z:\\run\\media\\ivy\\x", "") == "path \\\\?\\Z:\\run\\media\\<user>\\x");
    CHECK(fr::Redact("{\"p\":\"Z:\\\\run\\\\media\\\\jo\\\\x\"}", "") ==
          "{\"p\":\"Z:\\\\run\\\\media\\\\<user>\\\\x\"}");
}

TEST_CASE("bug report: an apostrophe in a home folder's name is part of the name") {
    const std::string s_Out = fr::Redact("read C:\\Users\\Dan O'Neil\\x.ini", "");
    CHECK(s_Out == "read C:\\Users\\<user>\\x.ini");
    CHECK_FALSE(Has(s_Out, "Neil"));
    CHECK_FALSE(Has(fr::Redact("at /home/o'brien/x", ""), "brien"));
}

TEST_CASE("bug report: paths that are not home folders are kept") {
    const std::string s_Text = "Retail\\home\\x, C:\\Games\\Users\\y, /opt/home/z, C:\\UsersX\\w, ab:\\Users\\v, "
                               "/opt/media/u, /srv/run/media/t, /run/mediax/s, /run/x/media";
    CHECK(fr::Redact(s_Text, "") == s_Text);
}

TEST_CASE("bug report: the Windows user name is redacted as a whole word") {
    CHECK(fr::Redact("hello Alice, alice's ALICE", "alice") == "hello <user>, <user>'s <user>");
    CHECK(fr::Redact("Malice and alicex stay", "alice") == "Malice and alicex stay");
    // Shorter than 4 characters: too likely to be part of ordinary text.
    CHECK(fr::Redact("ab cd ab", "ab") == "ab cd ab");
    CHECK(fr::Redact("the bob and Bob", "bob") == "the bob and Bob");
    CHECK(fr::Redact("the eric and Eric", "eric") == "the <user> and <user>");
    CHECK(fr::Redact("F:\\Users\\steamuser\\x and steamuser", "steamuser") == "F:\\Users\\<user>\\x and <user>");
    // After a JSON escape such as \n or \t.
    CHECK(fr::Redact("\"x \\nbobby y\\tBobby\"", "bobby") == "\"x \\n<user> y\\t<user>\"");
    CHECK(fr::Redact("anbobby", "bobby") == "anbobby");
}

TEST_CASE("bug report: account id values in JSON become <redacted>") {
    CHECK(fr::Redact("{\"UserId\":\"0b3e-guid\",\"x\":1}", "") == "{\"UserId\":\"<redacted>\",\"x\":1}");
    CHECK(fr::Redact("{\"userid\" :  \"abc\"}", "") == "{\"userid\" :  \"<redacted>\"}");
    CHECK(fr::Redact("{\"OwnerProfileId\":\"p1\",\"PlayerId\": \"p2\",\"steamAccountID\":\"p3\"}", "") ==
          "{\"OwnerProfileId\":\"<redacted>\",\"PlayerId\": \"<redacted>\",\"steamAccountID\":\"<redacted>\"}");
    // JSON inside a JSON string.
    CHECK(fr::Redact("\"{\\\"UserId\\\":\\\"guid\\\"}\"", "") == "\"{\\\"UserId\\\":\\\"<redacted>\\\"}\"");
    // Not a string value, or not a whole key suffix: kept.
    CHECK(fr::Redact("{\"UserId\":42,\"UserIdx\":\"keep\"}", "") == "{\"UserId\":42,\"UserIdx\":\"keep\"}");
}

TEST_CASE("bug report: an account id value ends at its own closing quote, on its own line") {
    // An escaped backslash at the value's end doesn't escape the closing quote.
    CHECK(fr::Redact("{\"UserId\":\"a\\\\\",\"x\":\"keep\"}", "") == "{\"UserId\":\"<redacted>\",\"x\":\"keep\"}");
    // An escaped quote inside the value does.
    CHECK(fr::Redact("{\"UserId\":\"a\\\"b\",\"x\":1}", "") == "{\"UserId\":\"<redacted>\",\"x\":1}");
    // Inside a JSON string, with a doubled backslash at the value's end.
    CHECK(fr::Redact("\"{\\\"UserId\\\":\\\"g\\\\\\\"}\"", "") == "\"{\\\"UserId\\\":\\\"<redacted>\\\"}\"");

    // A value not closed on its line is kept, and the lines after it are untouched.
    const std::string s_Log = "first \"UserId\":\"open\nsecond \"quoted\" line\r\nthird \"PlayerId\":\"p\"\n";
    CHECK(fr::Redact(s_Log, "") ==
          "first \"UserId\":\"open\nsecond \"quoted\" line\r\nthird \"PlayerId\":\"<redacted>\"\n");
    // A backslash at the line's end doesn't carry the value onto the next line.
    CHECK(fr::Redact("\"UserId\":\"a\\\n\"b\"", "") == "\"UserId\":\"a\\\n\"b\"");
}

TEST_CASE("bug report: redaction keeps the rest of each line") {
    const std::string s_Log =
        L("2026-12-18 21:00:00.000", "event {\"UserId\":\"g\",\"Seed\":12345} item=Lethal Pills") +
        L("2026-12-18 21:00:01.000", "read C:\\Users\\Alice\\x.ini");
    CHECK(fr::Redact(s_Log, "") ==
          L("2026-12-18 21:00:00.000", "event {\"UserId\":\"<redacted>\",\"Seed\":12345} item=Lethal Pills") +
              L("2026-12-18 21:00:01.000", "read C:\\Users\\<user>\\x.ini"));
}

// --- report.txt ---

TEST_CASE("bug report: report text says no description was given when it is empty") {
    const std::string s_Text = fr::ReportText(Context(), "  \n\t ", ReportRange::Last10Min, "9:35 PM - now");
    CHECK(Has(s_Text, "What happened:\n(no description given)\n"));
}

TEST_CASE("bug report: report text carries the context") {
    const std::string s_Text =
        fr::ReportText(Context(), "  The target never spawned.\n", ReportRange::ThisMission, "9:31 PM - now (14 min)");

    CHECK(Has(s_Text, "What happened:\nThe target never spawned.\n"));
    CHECK(Has(s_Text, "Freelancer Randomizer: 1.4.2\n"));
    CHECK(Has(s_Text, "ZHMModSDK: 4.2.1\n"));
    CHECK(Has(s_Text, "Platform: Linux (Proton, Wine 9.0)\n"));
    CHECK(Has(s_Text, "Map: Miami\n"));
    CHECK(Has(s_Text, "Freelancer mission: yes\n"));
    CHECK(Has(s_Text, "Local time: 2026-12-18 21:45:12 UTC-05:00\n"));
    CHECK(Has(s_Text, "Range: This mission, 9:31 PM - now (14 min)\n"));
    CHECK(Has(s_Text, "  enabled = true\n"));
    CHECK(Has(s_Text, "  dials = false\n"));
    CHECK(Has(s_Text, "Other mods: Editor, FreeCam\n"));
}

TEST_CASE("bug report: report text lists only settings the mod has a row for") {
    const std::string s_Text = fr::ReportText(Context(), "x", ReportRange::Last10Min, "");
    CHECK_FALSE(Has(s_Text, "not_a_table_key"));
    CHECK_FALSE(Has(s_Text, "secret"));

    fr::ReportContext s_Context = Context();
    s_Context.settings = {{"only_unknown", "1"}};
    s_Context.otherMods.clear();
    s_Context.map.clear();
    s_Context.freelancerMission = false;
    const std::string s_Bare = fr::ReportText(s_Context, "x", ReportRange::Last10Min, "");
    CHECK(Has(s_Bare, "Settings:\n  (none read)\n"));
    CHECK(Has(s_Bare, "Other mods: (none)\n"));
    CHECK(Has(s_Bare, "Map: (unknown)\n"));
    CHECK(Has(s_Bare, "Freelancer mission: no\n"));
}

TEST_CASE("bug report: a report with no settings description lists no settings") {
    fr::ReportContext s_Context = Context();
    s_Context.modSettings = nullptr;
    CHECK(Has(fr::ReportText(s_Context, "x", ReportRange::Last10Min, ""), "Settings:\n  (none read)\n"));
}

TEST_CASE("bug report: report text heads with the context's edition and lists that edition's settings") {
    fr::ReportContext s_Context = Context();
    s_Context.edition = fr::Edition::Essentials;
    s_Context.modSettings = &fr::test::SettingsOf(fr::Edition::Essentials);
    s_Context.settings = {{"enabled", "true"}, {"pickup_notice", "false"}, {"dials", "true"}};
    const std::string s_Text = fr::ReportText(s_Context, "x", ReportRange::Last10Min, "");
    const std::string s_Name(fr::EditionOf(fr::Edition::Essentials).displayName);

    CHECK(s_Text.starts_with(s_Name + " bug report\n"));
    CHECK(Has(s_Text, "\n\n" + s_Name + ": 1.4.2\nZHMModSDK: 4.2.1\n"));
    CHECK(Has(s_Text, "  enabled = true\n"));
    CHECK(Has(s_Text, "  pickup_notice = false\n"));
    // A randomizer key isn't one of Essentials' settings.
    CHECK_FALSE(Has(s_Text, "dials"));
    CHECK_FALSE(Has(s_Text, std::string(fr::EditionOf(fr::Edition::Randomizer).displayName)));

    // The same values from the Randomizer list its key too.
    s_Context.edition = fr::Edition::Randomizer;
    s_Context.modSettings = &fr::test::SettingsOf(fr::Edition::Randomizer);
    const std::string s_Randomizer = fr::ReportText(s_Context, "x", ReportRange::Last10Min, "");
    CHECK(s_Randomizer.starts_with(std::string(fr::EditionOf(fr::Edition::Randomizer).displayName) + " bug report\n"));
    CHECK(Has(s_Randomizer, "  dials = true\n"));
    CHECK(Has(s_Randomizer, "  pickup_notice = false\n"));
}

TEST_CASE("bug report: report text names the mission kind in the editions that work outside Freelancer only") {
    for (const fr::Edition s_Edition : {fr::Edition::Backup, fr::Edition::Footsteps}) {
        fr::ReportContext s_Context = Context();
        s_Context.edition = s_Edition;
        s_Context.modSettings = &fr::test::SettingsOf(s_Edition);
        s_Context.freelancerMission = false;

        s_Context.missionKind =
            fr::MissionKindOf("mission", "assembly:/_pro/scenes/missions/paris/_scene_paris.entity");
        const std::string s_Campaign = fr::ReportText(s_Context, "x", ReportRange::Last10Min, "");
        CHECK(Has(s_Campaign, "\nMission kind: campaign\n"));
        CHECK_FALSE(Has(s_Campaign, "Freelancer mission:"));

        s_Context.missionKind =
            fr::MissionKindOf("escalation", "assembly:/_pro/scenes/missions/paris/_scene_paris.entity");
        CHECK(Has(fr::ReportText(s_Context, "x", ReportRange::Last10Min, ""), "\nMission kind: escalation\n"));

        s_Context.missionKind =
            fr::MissionKindOf("evergreen", "assembly:/_pro/scenes/missions/mumbai/scene_mongoose_mild_ludo.entity");
        CHECK(Has(fr::ReportText(s_Context, "x", ReportRange::Last10Min, ""), "\nMission kind: Freelancer\n"));

        s_Context.missionKind =
            fr::MissionKindOf("elusive", "assembly:/_pro/scenes/missions/paris/_scene_paris.entity");
        CHECK(Has(fr::ReportText(s_Context, "x", ReportRange::Last10Min, ""), "\nMission kind: none\n"));
    }

    for (const fr::Edition s_Edition : {fr::Edition::Randomizer, fr::Edition::Essentials, fr::Edition::Timers}) {
        CAPTURE(s_Edition);
        fr::ReportContext s_Context = Context();
        s_Context.edition = s_Edition;
        s_Context.modSettings = &fr::test::SettingsOf(s_Edition);
        s_Context.missionKind = fr::MissionKind::Freelancer;
        const std::string s_Text = fr::ReportText(s_Context, "x", ReportRange::Last10Min, "");
        CHECK(Has(s_Text, "\nFreelancer mission: yes\n"));
        CHECK_FALSE(Has(s_Text, "Mission kind"));
        s_Context.freelancerMission = false;
        CHECK(Has(fr::ReportText(s_Context, "x", ReportRange::Last10Min, ""), "\nFreelancer mission: no\n"));
    }
}

TEST_CASE("bug report: a small edition's report lists its own settings") {
    fr::ReportContext s_Context = Context();
    s_Context.edition = fr::Edition::Backup;
    s_Context.modSettings = &fr::test::SettingsOf(fr::Edition::Backup);
    s_Context.settings = {{"where_campaign", "true"}, {"backup_guard_chance", "40"}, {"footsteps_walk", "true"}};
    const std::string s_Text = fr::ReportText(s_Context, "x", ReportRange::Last10Min, "");
    CHECK(s_Text.starts_with("Backup Investigations bug report\n"));
    CHECK(Has(s_Text, "  where_campaign = true\n"));
    CHECK(Has(s_Text, "  backup_guard_chance = 40\n"));
    CHECK_FALSE(Has(s_Text, "footsteps_walk"));

    // timed_objectives and timed_random are the Randomizer's alone.
    s_Context.edition = fr::Edition::Timers;
    s_Context.modSettings = &fr::test::SettingsOf(fr::Edition::Timers);
    s_Context.settings = {{"timed_pace_percent", "80"}, {"timed_objectives", "false"}, {"timed_random", "true"}};
    const std::string s_Timers = fr::ReportText(s_Context, "x", ReportRange::Last10Min, "");
    CHECK(s_Timers.starts_with("Personalized Timers bug report\n"));
    CHECK(Has(s_Timers, "  timed_pace_percent = 80\n"));
    CHECK_FALSE(Has(s_Timers, "timed_objectives"));
    CHECK_FALSE(Has(s_Timers, "timed_random"));
}

TEST_CASE("bug report: UTC offsets are written with their sign") {
    CHECK(fr::UtcOffsetText(-300) == "UTC-05:00");
    CHECK(fr::UtcOffsetText(330) == "UTC+05:30");
    CHECK(fr::UtcOffsetText(0) == "UTC+00:00");
    CHECK(fr::UtcOffsetText(-570) == "UTC-09:30");
}

TEST_CASE("bug report: enabled mods are mods.ini's sections without the SDK and this mod") {
    const std::string s_Ini = "[sdk]\nnoui = false\n\n[ FreeCam ]\n[freelancerrandomizer]\r\n; [Commented]\n"
                              "[Editor]\nkey = [not a section\n[SDK]\n[DebugMod]";
    CHECK(fr::EnabledMods(s_Ini, "FreelancerRandomizer") == std::vector<std::string> {"FreeCam", "Editor", "DebugMod"});
    CHECK(fr::EnabledMods("", "FreelancerRandomizer").empty());
}

TEST_CASE("bug report: enabled mods skip the given own mod and keep the other editions") {
    const std::string s_Ini =
        "[sdk]\n[FreelancerRandomizer]\n[ FREELANCERESSENTIALS ]\n[FreeCam]\n[freelanceressentials]\n";
    CHECK(fr::EnabledMods(s_Ini, "FreelancerEssentials") ==
          std::vector<std::string> {"FreelancerRandomizer", "FreeCam"});
    CHECK(fr::EnabledMods(s_Ini, "FreelancerRandomizer") ==
          std::vector<std::string> {"FREELANCERESSENTIALS", "FreeCam", "freelanceressentials"});
}

// --- The GitHub bug form ---

TEST_CASE("bug report: the form link prefills the fields, percent-encoded") {
    fr::GitHubFormFields s_Fields;
    s_Fields.whatHappened = "Target & guard: 100% stuck?";
    s_Fields.when = "This mission";
    s_Fields.where = "Isle of Sg\xC3\xA0il";
    s_Fields.version = "1.4.2";
    s_Fields.otherMods = "";
    const std::string s_Url = fr::GitHubFormUrl(s_Fields);

    CHECK(s_Url == "https://github.com/davidbowland/hitman-freelance-randomizer/issues/new?template=bug_report.yml"
                   "&what-happened=Target%20%26%20guard%3A%20100%25%20stuck%3F&when=This%20mission"
                   "&where=Isle%20of%20Sg%C3%A0il&version=1.4.2");
}

TEST_CASE("bug report: form fields come from the report") {
    const fr::GitHubFormFields s_Fields =
        fr::FormFieldsFor(Context(), "  It crashed.  ", ReportRange::ThisMission, "9:31 PM - now (14 min)");
    CHECK(s_Fields.whatHappened == "It crashed.");
    CHECK(s_Fields.when == "This mission, 9:31 PM - now (14 min); report made Dec 18, 2026, 9:45 PM (UTC-05:00)");
    CHECK(s_Fields.where == "Miami");

    fr::ReportContext s_Unknown = Context();
    s_Unknown.map.clear();
    CHECK(fr::FormFieldsFor(s_Unknown, "", ReportRange::ThisMission, "").where == "(unknown)");
    CHECK(s_Fields.version == "1.4.2");
    CHECK(s_Fields.otherMods == "Editor, FreeCam");
}

TEST_CASE("bug report: the form fields and link carry the edition") {
    fr::ReportContext s_Context = Context();
    s_Context.edition = fr::Edition::Essentials;
    s_Context.modSettings = &fr::test::SettingsOf(fr::Edition::Essentials);
    const fr::GitHubFormFields s_Fields = fr::FormFieldsFor(s_Context, "It crashed.", ReportRange::LastHour, "");
    CHECK(s_Fields.edition == fr::EditionOf(fr::Edition::Essentials).displayName);

    fr::GitHubFormFields s_Link;
    s_Link.edition = "Freelancer Essentials";
    s_Link.version = "1.4.2";
    CHECK(fr::GitHubFormUrl(s_Link) ==
          "https://github.com/davidbowland/hitman-freelance-randomizer/issues/new?template=bug_report.yml"
          "&edition=Freelancer%20Essentials&version=1.4.2");

    // The edition stays in a link too long for the description.
    s_Link.whatHappened = std::string(3000, ' ');
    const std::string s_Long = fr::GitHubFormUrl(s_Link);
    CHECK_FALSE(Has(s_Long, "what-happened"));
    CHECK(Has(s_Long, "&edition=Freelancer%20Essentials"));
}

TEST_CASE("bug report: a description too long for the link is left out of it") {
    fr::GitHubFormFields s_Fields;
    s_Fields.whatHappened = std::string(3000, ' '); // 9,000 characters encoded
    s_Fields.when = "Last hour";
    s_Fields.version = "1.4.2";
    s_Fields.otherMods = "FreeCam";
    const std::string s_Url = fr::GitHubFormUrl(s_Fields);

    CHECK(s_Url.size() <= fr::kMaxFormUrlChars);
    CHECK_FALSE(Has(s_Url, "what-happened"));
    CHECK(Has(s_Url, "&when=Last%20hour"));
    CHECK(Has(s_Url, "&other-mods=FreeCam"));

    // Short enough for the link: kept.
    s_Fields.whatHappened = std::string(1000, 'a');
    CHECK(Has(fr::GitHubFormUrl(s_Fields), "what-happened=aaaa"));

    // A link a browser handler could cut near 2,083 characters is never made.
    s_Fields.whatHappened = std::string(2500, 'a');
    const std::string s_Long = fr::GitHubFormUrl(s_Fields);
    CHECK(s_Long.size() < 2083);
    CHECK_FALSE(Has(s_Long, "what-happened"));
}

TEST_CASE("bug report: other mods are cut short when the link is still too long") {
    fr::GitHubFormFields s_Fields;
    s_Fields.whatHappened = "short";
    s_Fields.version = "1.4.2";
    for (int s_Index = 0; s_Index < 2000; ++s_Index)
        s_Fields.otherMods += "\xC3\xA9"; // é, 6 characters encoded

    const std::string s_Url = fr::GitHubFormUrl(s_Fields);
    CHECK(s_Url.size() <= fr::kMaxFormUrlChars);
    CHECK(s_Url.size() > fr::kMaxFormUrlChars - 6);
    CHECK_FALSE(Has(s_Url, "what-happened"));
    // Cut between characters, never inside one.
    CHECK(s_Url.ends_with("%C3%A9"));
    for (const char s_Char : s_Url)
        CHECK(static_cast<unsigned char>(s_Char) < 0x80);
}

// --- The zip ---

TEST_CASE("bug report: the zip is named for its local time, with a number when the name is taken") {
    const fr::LocalTime s_Time = T("2026-12-08 09:05:07.900");
    CHECK(fr::BundleFileName("FreelancerRandomizer", s_Time, [](const std::string&) { return false; }) ==
          std::optional<std::string>("FreelancerRandomizer-bug-20261208-090507.zip"));

    const std::set<std::string> s_Taken = {"FreelancerRandomizer-bug-20261208-090507.zip",
                                           "FreelancerRandomizer-bug-20261208-090507-2.zip"};
    CHECK(fr::BundleFileName("FreelancerRandomizer", s_Time, [&](const std::string& p_Name) {
              return s_Taken.contains(p_Name);
          }) == std::optional<std::string>("FreelancerRandomizer-bug-20261208-090507-3.zip"));

    CHECK_FALSE(fr::BundleFileName("FreelancerRandomizer", s_Time, [](const std::string&) { return true; }));
}

TEST_CASE("bug report: the zip name starts with the given base") {
    const fr::LocalTime s_Time = T("2026-12-08 09:05:07.900");
    CHECK(fr::BundleFileName("FreelancerEssentials", s_Time, [](const std::string&) { return false; }) ==
          std::optional<std::string>("FreelancerEssentials-bug-20261208-090507.zip"));
}

TEST_CASE("bug report: the zip holds the report and the range's log lines, redacted, and no other log") {
    const std::string s_Current =
        CurrentLog() + L("2026-12-18 21:44:30.000", "save C:\\Users\\Alice\\x {\"UserId\":\"g\"}");
    const std::string s_Previous = PreviousLog() + L("2026-12-17 16:13:00.000", "/home/deck/y alice");
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});
    fr::ReportContext s_Context = Context();
    s_Context.platform = "Windows (C:\\Users\\Alice (error 5))";
    const std::string s_Description = "Alice saw it in C:\\Users\\Alice";
    const auto s_Entries = fr::ZipEntries(s_Context, s_Description, ReportRange::ThisMission, s_Logs, kNow, "Alice");

    REQUIRE(s_Entries.size() == 2);
    CHECK(s_Entries[0].first == "report.txt");
    CHECK(s_Entries[1].first == "log.txt");

    // The description as the player wrote it, the same as the form link's.
    const std::string s_Span = fr::Span(ReportRange::ThisMission, s_Logs, kNow);
    const fr::GitHubFormFields s_Fields = fr::FormFieldsFor(s_Context, s_Description, ReportRange::ThisMission, s_Span);
    CHECK(Has(s_Entries[0].second, "What happened:\n" + s_Fields.whatHappened + "\n"));
    CHECK(Has(s_Entries[0].second, "What happened:\nAlice saw it in C:\\Users\\Alice\n"));
    CHECK(Has(s_Entries[0].second, "Platform: Windows (C:\\Users\\<user> (error 5))\n"));
    CHECK(Has(s_Entries[0].second, "Range: This mission, 9:31 PM \xE2\x80\x93 now (14 min)"));
    CHECK(Lines(s_Entries[1].second).front() == "=== This mission, 9:31 PM \xE2\x80\x93 now (14 min) ===");
    CHECK(Has(s_Entries[1].second, "miami event"));
    CHECK(Has(s_Entries[1].second, "save C:\\Users\\<user>\\x {\"UserId\":\"<redacted>\"}"));
    // Neither the earlier mission nor the previous launch.
    CHECK_FALSE(Has(s_Entries[1].second, "mumbai event"));
    CHECK_FALSE(Has(s_Entries[1].second, "sapienza event"));

    for (const auto& [s_Name, s_Bytes] : s_Entries) {
        CAPTURE(s_Name);
        CHECK_FALSE(Has(s_Bytes, s_Name == "report.txt" ? "Windows (C:\\Users\\Alice" : "Alice"));
        CHECK_FALSE(Has(s_Bytes, "\"g\""));
    }
}

TEST_CASE("bug report: previous game launch's zip holds only the previous log, redacted") {
    const std::string s_Current = CurrentLog();
    const std::string s_Previous = PreviousLog() + L("2026-12-17 16:13:00.000", "/home/deck/y alice");
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});
    const auto s_Entries = fr::ZipEntries(Context(), "", ReportRange::PreviousLaunch, s_Logs, kNow, "alice");

    REQUIRE(s_Entries.size() == 2);
    CHECK(s_Entries[1].first == "log.txt");
    CHECK(Lines(s_Entries[1].second).front() ==
          "=== Previous game launch, " + fr::Span(ReportRange::PreviousLaunch, s_Logs, kNow) + " ===");
    CHECK(Has(s_Entries[1].second, "sapienza event"));
    CHECK(Has(s_Entries[1].second, "/home/<user>/y <user>"));
    CHECK_FALSE(Has(s_Entries[1].second, "miami event"));
    CHECK_FALSE(Has(s_Entries[1].second, "deck"));
}

TEST_CASE("bug report: a window range with no previous log holds this launch's lines") {
    const std::string s_Current = CurrentLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, std::nullopt});
    const auto s_Entries = fr::ZipEntries(Context(), "", ReportRange::Last10Min, s_Logs, kNow, "");

    REQUIRE(s_Entries.size() == 2);
    CHECK(Has(s_Entries[0].second, "(no description given)"));
    CHECK(s_Entries[1].second ==
          "=== Last 10 minutes, 9:35 PM \xE2\x80\x93 now ===\n" + fr::SliceLog(ReportRange::Last10Min, s_Logs, kNow));
}

TEST_CASE("bug report: a window that crosses a restart takes the previous launch's lines, then this launch's") {
    // The game restarted at 9:41 PM; the window opens at 9:35 PM.
    const std::string s_Previous = L("2026-12-18 19:00:00.000", "FreelancerRandomizer 1.4.2 loaded (SDK 4.2.1)") +
                                   L("2026-12-18 19:00:00.100", "config: before") +
                                   L("2026-12-18 21:30:00.000", "too early") +
                                   L("2026-12-18 21:39:00.000", "just before the crash");
    const std::string s_Current = L("2026-12-18 21:41:00.000", kVersionLine) +
                                  L("2026-12-18 21:41:00.100", "config: after") +
                                  L("2026-12-18 21:44:00.000", "after the restart");
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});
    const auto s_Entries = fr::ZipEntries(Context(), "", ReportRange::Last10Min, s_Logs, kNow, "");

    REQUIRE(s_Entries.size() == 2);
    CHECK(Lines(s_Entries[1].second) == std::vector<std::string_view> {
                                            "=== Last 10 minutes, 9:35 PM \xE2\x80\x93 now ===",
                                            "[2026-12-18 19:00:00.000] FreelancerRandomizer 1.4.2 loaded (SDK 4.2.1)",
                                            "[2026-12-18 19:00:00.100] config: before",
                                            "[2026-12-18 21:39:00.000] just before the crash",
                                            "[2026-12-18 21:41:00.000] FreelancerRandomizer 1.4.2 loaded (SDK 4.2.1)",
                                            "[2026-12-18 21:41:00.100] config: after",
                                            "[2026-12-18 21:44:00.000] after the restart",
                                        });
}

TEST_CASE("bug report: a window with nothing from the previous launch leaves its header out") {
    const std::string s_Current = CurrentLog();
    const std::string s_Previous = PreviousLog();
    const fr::ParsedLogs s_Logs = fr::Parse({s_Current, s_Previous});
    const std::string s_Slice = fr::SliceLog(ReportRange::LastHour, s_Logs, kNow);
    CHECK_FALSE(Has(s_Slice, "1.4.1"));
    CHECK_FALSE(Has(s_Slice, "config: previous launch"));
    CHECK(s_Slice == fr::SliceLog(ReportRange::LastHour, fr::Parse({s_Current, std::nullopt}), kNow));
}

// --- The Create button ---

TEST_CASE("bug report: a second create while one is running does nothing") {
    fr::BundleState s_State;
    CHECK_FALSE(fr::Busy(s_State));
    CHECK(fr::BeginBundle(s_State, 10.0));
    CHECK(fr::Busy(s_State));
    // The Deck's doubled click.
    CHECK_FALSE(fr::BeginBundle(s_State, 10.01));
    CHECK(s_State.kind == fr::BundleKind::Creating);
    CHECK(s_State.startedAt == 10.0);

    fr::FinishBundle(s_State, "C:\\mods\\bug-reports\\a.zip");
    CHECK_FALSE(fr::Busy(s_State));
    CHECK(s_State.kind == fr::BundleKind::Created);
    CHECK(s_State.path == "C:\\mods\\bug-reports\\a.zip");
}

TEST_CASE("bug report: finishing or failing does nothing unless a zip is being made") {
    fr::BundleState s_State;
    fr::FinishBundle(s_State, "x.zip");
    CHECK(s_State.kind == fr::BundleKind::Idle);
    CHECK(s_State.path.empty());
    fr::FailBundle(s_State, fr::ReportError::Write, 'C');
    CHECK(s_State.kind == fr::BundleKind::Idle);

    // A created file stays shown when a late failure comes in.
    REQUIRE(fr::BeginBundle(s_State, 1.0));
    fr::FinishBundle(s_State, "a.zip");
    fr::FailBundle(s_State, fr::ReportError::Write, 'C');
    CHECK(s_State.kind == fr::BundleKind::Created);
    CHECK(s_State.path == "a.zip");
}

TEST_CASE("bug report: a failure keeps its error and drive, and a new create clears them") {
    fr::BundleState s_State;
    REQUIRE(fr::BeginBundle(s_State, 1.0));
    fr::FailBundle(s_State, fr::ReportError::DiskFull, 'D');
    CHECK(s_State.kind == fr::BundleKind::Failed);
    CHECK(s_State.error == fr::ReportError::DiskFull);
    CHECK(s_State.drive == 'D');
    CHECK_FALSE(s_State.createdBefore);

    REQUIRE(fr::BeginBundle(s_State, 2.0));
    CHECK(s_State.kind == fr::BundleKind::Creating);
    CHECK(s_State.error == fr::ReportError::Unknown);
    CHECK(s_State.startedAt == 2.0);
    CHECK(s_State.done == 0);
    CHECK(s_State.total == 0);
}

TEST_CASE("bug report: creating again says the earlier file is kept") {
    fr::BundleState s_State;
    REQUIRE(fr::BeginBundle(s_State, 1.0));
    fr::FinishBundle(s_State, "a.zip");
    CHECK_FALSE(s_State.createdBefore);

    REQUIRE(fr::BeginBundle(s_State, 2.0));
    CHECK(s_State.path.empty());
    fr::FinishBundle(s_State, "b.zip");
    CHECK(s_State.createdBefore);
    CHECK(s_State.path == "b.zip");

    // A failure in between still remembers the earlier file.
    REQUIRE(fr::BeginBundle(s_State, 3.0));
    fr::FailBundle(s_State, fr::ReportError::DiskFull, 'D');
    CHECK(s_State.createdBefore);
    REQUIRE(fr::BeginBundle(s_State, 4.0));
    fr::FinishBundle(s_State, "c.zip");
    CHECK(s_State.createdBefore);
}

TEST_CASE("bug report: progress shows only after a second") {
    fr::BundleState s_State;
    CHECK(fr::ProgressText(s_State, 9.0).empty());
    REQUIRE(fr::BeginBundle(s_State, 5.0));

    // Before the file count is set, the logs are being read.
    CHECK(fr::ProgressText(s_State, 5.5).empty());
    CHECK(fr::ProgressText(s_State, 6.0) == "Reading the logs\xE2\x80\xA6");

    s_State.done = 2;
    s_State.total = 4;

    CHECK(fr::ProgressText(s_State, 5.5).empty());
    CHECK(fr::ProgressText(s_State, 5.99).empty());
    CHECK(fr::ProgressText(s_State, 6.0) == "Adding files to the zip: 2 of 4");
    s_State.done = 3;
    CHECK(fr::ProgressText(s_State, 7.0) == "Adding files to the zip: 3 of 4");

    fr::FinishBundle(s_State, "a.zip");
    CHECK(fr::ProgressText(s_State, 9.0).empty());
}

TEST_CASE("bug report: a full disk names its drive, upper-cased, or the disk when no drive is known") {
    const auto s_Full = fr::FailureText(fr::ReportError::DiskFull, 'd');
    CHECK(s_Full.reason == "The disk is full.");
    CHECK(s_Full.helper == "Free up space on drive D:, then try again. No partial file was left behind.");

    CHECK(fr::FailureText(fr::ReportError::DiskFull, '\0').helper ==
          "Free up space on the disk, then try again. No partial file was left behind.");
}

TEST_CASE("bug report: a failed write and a failed rename give the same reason") {
    const auto s_Write = fr::FailureText(fr::ReportError::Write, 'C');
    const auto s_Rename = fr::FailureText(fr::ReportError::Rename, 'C');
    CHECK(s_Write.reason == s_Rename.reason);
    CHECK(s_Write.helper == s_Rename.helper);
}

// --- What goes in the file ---

TEST_CASE("bug report: the contents line names the chosen range") {
    const std::pair<fr::ReportRange, std::string_view> s_Cases[] = {
        {fr::ReportRange::Last10Min, "the last 10 minutes"},
        {fr::ReportRange::LastHour, "the last hour"},
        {fr::ReportRange::ThisMission, "this mission"},
        {fr::ReportRange::PreviousMission, "the previous mission"},
        {fr::ReportRange::ThisLaunch, "this game launch"},
        {fr::ReportRange::PreviousLaunch, "the previous game launch"},
    };
    std::set<std::string> s_Seen;

    for (const fr::ReportRange s_Range : fr::kReportRanges) {
        CAPTURE(fr::Label(s_Range));
        const auto s_Case = std::find_if(std::begin(s_Cases), std::end(s_Cases),
                                         [&](const auto& p_Case) { return p_Case.first == s_Range; });
        REQUIRE(s_Case != std::end(s_Cases));

        const std::string s_Text =
            fr::ContentsText(fr::Edition::Randomizer, s_Range, "1.2.3", "4.5.6", "Mumbai (mild)");
        CHECK(s_Text == "A zip with the mod's log from " + std::string(s_Case->second) +
                            " and a summary: your description, Freelancer Randomizer 1.2.3, ZHMModSDK 4.5.6, the "
                            "date and time, your settings, your other mods, and where you are (Mumbai (mild)).");
        s_Seen.insert(s_Text);
    }

    CHECK(s_Seen.size() == std::size(fr::kReportRanges));
}

TEST_CASE("bug report: the contents line says unknown for a missing version, SDK, or place") {
    const std::string s_Text = fr::ContentsText(fr::Edition::Randomizer, fr::ReportRange::LastHour, "", "", "");
    CHECK(s_Text.find("Freelancer Randomizer unknown, ZHMModSDK unknown,") != std::string::npos);
    CHECK(s_Text.find("where you are (unknown).") != std::string::npos);
}

TEST_CASE("bug report: the contents line names the edition") {
    const std::string s_Text = fr::ContentsText(fr::Edition::Essentials, fr::ReportRange::LastHour, "1.2.3", "", "");
    const std::string s_Name(fr::EditionOf(fr::Edition::Essentials).displayName);
    CHECK(s_Text.find("your description, " + s_Name + " 1.2.3, ZHMModSDK") != std::string::npos);
    CHECK(s_Text.find(std::string(fr::EditionOf(fr::Edition::Randomizer).displayName)) == std::string::npos);
}
