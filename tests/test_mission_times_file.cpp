#include "doctest.h"

#include "MissionTimesFile.h"

#include "FreelancerMaps.h"
#include "SceneKinds.h"
#include "TimedLimits.h"

#include <string>
#include <string_view>
#include <vector>

namespace {

using fr::MissionRun;
using fr::MissionTimesRead;

const std::string kParis = "assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity";
const std::string kMiami = "assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity";
const std::string kNewMap = "assembly:/_pro/scenes/missions/new/scene_new_mild_map.entity"; // a newer mod's
const std::string kVersion = "freelancer-times 1\n";
const std::string kHeader = kVersion + "map|objective|times\n";

using Runs = std::vector<MissionRun>;

Runs RunsIn(const std::string& text) {
    return fr::RunsOf(fr::ParseMissionTimes(text));
}

fr::MissionTimes Times(const Runs& runs) {
    fr::MissionTimes times;

    for (const MissionRun& run : runs)
        fr::AddRun(times.runs, {run});

    return times;
}

} // namespace

TEST_CASE("mission times file: one line per win, read back the same") {
    const Runs runs {{kParis, 119, {558, 169, 0}}, {kMiami, 117, {1234}}, {kParis, 126, {0, 7}}};
    const std::string text = fr::FormatMissionTimes(Times(runs));
    CHECK(text == kHeader + kParis + "|119|558,169,0\n" + kMiami + "|117|1234\n" + kParis + "|126|0,7\n");

    const fr::MissionTimes read = fr::ParseMissionTimes(text);
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(fr::RunsOf(read) == runs);
    CHECK(read.badLines == 0);
}

TEST_CASE("mission times file: a history without wins reads back empty, and one without the columns' line is refused") {
    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes({}));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.runs.empty());
    // Without the columns' line, it isn't a whole history, though no win is lost with it.
    CHECK(fr::ParseMissionTimes("freelancer-times 1").read == MissionTimesRead::BadHeader);
}

TEST_CASE("mission times file: bad lines are skipped, and only those") {
    const std::string good = kParis + "|117|100,50\n";
    const auto times = [](size_t count) {
        std::string text = "1";

        for (size_t i = 1; i < count; ++i)
            text += ",1";

        return text;
    };

    for (const std::string& bad : std::vector<std::string> {
             "garbage",
             "||",
             kParis,
             kParis + "|117",
             kParis + "|117|",
             kParis + "||100",
             kParis + "|117|100|9",
             kParis + "|117|100,50,",
             kParis + "|117|,50",
             kParis + "|117|100,,50",
             kParis + "|117|-100",
             kParis + "|117|100,-50",
             kParis + "|117|nan",
             kParis + "|117|100,inf",
             kParis + "|117|10.5",
             kParis + "|117|1e3",
             kParis + "|117|0x10",
             kParis + "|117| 100",
             kParis + "|117|99999999999999999999999",
             kParis + "|117|2147483647",
             kParis + "|117|" + std::to_string(fr::kMaxRunTenths + 1),
             kParis + "|117|" + times(fr::kMaxRunTimes + 1),
             kParis + "|119|" + times(size_t {fr::kMaxRunTargets} + 1),
             kParis + "|0|100",
             kParis + "|-117|100",
             kParis + "|10000|100",
             kParis + "|117.0|100",
             kParis + "|Get Disguises|100",
             "not a map|117|100",
             "|117|100",
             std::string("\0\x01\xFF|117|100", 11),
         }) {
        CAPTURE(bad);
        const fr::MissionTimes read = fr::ParseMissionTimes(kHeader + good + bad + "\n" + good);
        CHECK(read.read == MissionTimesRead::Ok);
        CHECK(read.badLines == 1);
        CHECK(fr::RunsOf(read) == Runs {{kParis, 117, {100, 50}}, {kParis, 117, {100, 50}}});
    }
}

TEST_CASE("mission times file: a run may have as many times as its objective allows") {
    const Runs runs {{kParis, 117, std::vector<int>(fr::kMaxRunTimes, 5)},
                     {kParis, 119, std::vector<int>(size_t {fr::kMaxRunTargets}, 5)},
                     {kParis, 9999, std::vector<int>(fr::kMaxRunTimes, fr::kMaxRunTenths)}};
    CHECK(RunsIn(fr::FormatMissionTimes(Times(runs))) == runs);
}

TEST_CASE("mission times file: Windows line ends, blank lines, a byte order mark and no last line end") {
    const fr::MissionTimes read = fr::ParseMissionTimes("\xEF\xBB\xBF"
                                                        "freelancer-times 1\r\n\r\nmap|objective|times\r\n\r\n" +
                                                        kParis + "|119|100,50\r\n" + kMiami + "|118|7");
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.badLines == 0);
    CHECK(fr::RunsOf(read) == Runs {{kParis, 119, {100, 50}}, {kMiami, 118, {7}}});
}

TEST_CASE("mission times file: a map in other capitals counts as the same map") {
    const fr::MissionTimes read =
        fr::ParseMissionTimes(kHeader + "ASSEMBLY:/_PRO/Scenes/Missions/PARIS/scene_peacock_mild_craps.entity|119|5\n");
    REQUIRE(read.runs.size() == 1);
    CHECK(read.runs.front().run.map == kParis);
}

TEST_CASE("mission times file: a newer version, a bad header and a file too big are told apart") {
    const std::string line = "map|objective|times\n" + kParis + "|119|100\n";
    const auto outcome = [&](const std::string& header) {
        const fr::MissionTimes read = fr::ParseMissionTimes(header + "\n" + line);
        CHECK(read.runs.empty());
        return read.read;
    };
    CHECK(outcome("freelancer-times 2") == MissionTimesRead::Newer);
    CHECK(outcome("freelancer-times 99999999999999999999999999") == MissionTimesRead::Newer);

    for (const char* const header :
         {"", "freelancer-times", "freelancer-times ", "freelancer-times 0", "freelancer-times -2",
          "freelancer-times 1x", "Freelancer-times 1", "[settings]"}) {
        CAPTURE(header);
        CHECK(outcome(header) == MissionTimesRead::BadHeader);
    }

    CHECK(fr::ParseMissionTimes("").read == MissionTimesRead::BadHeader);

    std::string big = kVersion + line;
    big.resize(fr::kMaxMissionTimesBytes, '\n');
    CHECK(fr::ParseMissionTimes(big).read == MissionTimesRead::Ok);
    big += '\n';
    CHECK(fr::ParseMissionTimes(big).read == MissionTimesRead::TooBig);
    CHECK(fr::ParseMissionTimes(big).runs.empty());

    // The caller moves a file that is too big aside, but must leave a newer version's alone.
    std::string bigNewer = "freelancer-times 2\n" + line;
    bigNewer.resize(fr::kMaxMissionTimesBytes + 1, '\n');
    CHECK(fr::ParseMissionTimes(bigNewer).read == MissionTimesRead::Newer);
}

TEST_CASE("mission times file: each map and objective keeps its newest 20") {
    std::string text = kHeader + kMiami + "|117|1\n" + kParis + "|119|1\n";

    for (int i = 1; i <= 25; ++i)
        text += kParis + "|117|" + std::to_string(i) + "\n";

    fr::MissionTimes times = fr::ParseMissionTimes(text);
    const auto check = [&](size_t count, int oldest, int newest) {
        const Runs runs = fr::RunsOf(times);
        REQUIRE(runs.size() == count);
        CHECK(runs[0] == MissionRun {kMiami, 117, {1}});
        CHECK(runs[1] == MissionRun {kParis, 119, {1}});
        CHECK(runs[2] == MissionRun {kParis, 117, {oldest}});
        CHECK(runs[21] == MissionRun {kParis, 117, {newest}});
    };
    check(22, 6, 25);
    fr::AddRun(times.runs, {{kParis, 117, {26}}});
    check(22, 7, 26);
    fr::AddRun(times.runs, {{kMiami, 117, {2}}});
    fr::AddRun(times.runs, {{kParis, 119, {2}}});
    check(24, 7, 26);
}

TEST_CASE("mission times file: columns are found by name, in any order") {
    const Runs expected {{kParis, 119, {100, 50, 60}}, {kMiami, 118, {7}}};
    CHECK(RunsIn(kVersion + "times|map|objective\n100,50,60|" + kParis + "|119\n7|" + kMiami + "|118\n") == expected);
    CHECK(RunsIn(kVersion + "objective|mood|times|map\n119|calm|100,50,60|" + kParis + "\n118||7|" + kMiami + "\n") ==
          expected);
}

TEST_CASE("mission times file: a needed column missing or a column named twice makes it no history") {
    for (const char* const names : {"map|objective", "objective|times", "map|times", "Map|objective|times",
                                    "map|objective|times|objective", "map|objective|times|mood|mood"}) {
        CAPTURE(names);
        const fr::MissionTimes read = fr::ParseMissionTimes(kVersion + names + "\n" + kParis + "|119|50\n");
        CHECK(read.read == MissionTimesRead::BadHeader);
        CHECK(read.runs.empty());
    }

    // The wins right after the version: nothing names their values.
    CHECK(fr::ParseMissionTimes(kVersion + kParis + "|119|50\n").read == MissionTimesRead::BadHeader);
}

TEST_CASE("mission times file: unknown columns are written back with their own wins") {
    std::string text = kVersion + "mood|map|objective|times|date\n";

    for (size_t i = 0; i < fr::kRunsKept; ++i)
        text +=
            "m" + std::to_string(i) + "|" + kParis + "|119|" + std::to_string(i) + ",5|d" + std::to_string(i) + "\n";

    fr::MissionTimes times = fr::ParseMissionTimes(text);
    CHECK(times.badLines == 0);
    fr::AddRun(times.runs, {{kParis, 119, {999}}}); // the oldest goes
    fr::AddRun(times.runs, {{kMiami, 119, {7}}});

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(times));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.otherColumns == std::vector<std::string> {"mood", "date"});
    REQUIRE(read.runs.size() == fr::kRunsKept + 1);
    CHECK(read.runs.front() == fr::FileRun {{kParis, 119, {1, 5}}, {"m1", "d1"}});
    CHECK(read.runs[18] == fr::FileRun {{kParis, 119, {19, 5}}, {"m19", "d19"}});
    CHECK(read.runs[19] == fr::FileRun {{kParis, 119, {999}}, {"", ""}});
    CHECK(read.runs[20] == fr::FileRun {{kMiami, 119, {7}}, {"", ""}});
}

TEST_CASE("mission times file: a short line counts when it has what is needed, a long one doesn't") {
    const fr::MissionTimes read =
        fr::ParseMissionTimes(kVersion + "map|objective|times|mood|date\n" + kParis + "|119|100,50|calm\n" + kMiami +
                              "|118|7\n" + kParis + "|119\n" + kParis + "|119|100,50|calm|today|more\n");
    CHECK(read.badLines == 2);
    CHECK(read.runs ==
          std::vector<fr::FileRun> {{{kParis, 119, {100, 50}}, {"calm", ""}}, {{kMiami, 118, {7}}, {"", ""}}});
}

TEST_CASE("mission times file: unknown columns that would make the file too big are left out") {
    fr::MissionTimes times = Times({{kParis, 119, {100, 50}}, {kMiami, 118, {7}}});
    times.otherColumns = {"mood"};
    times.runs[0].others = {std::string(fr::kMaxMissionTimesBytes, 'x')};

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(times));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.otherColumns.empty());
    CHECK(fr::RunsOf(read) == fr::RunsOf(times));
}

TEST_CASE("mission times file: wins this version has no pace for are kept, and none comes from them") {
    struct Unknown {
        std::string map;
        int objective;
    };

    for (const Unknown& unknown : {Unknown {kNewMap, 119}, Unknown {kParis, 1118}}) {
        CAPTURE(unknown.map);
        std::string text = kVersion + "map|objective|times|mood\n" + kParis + "|119|100,50|\n";

        for (size_t i = 0; i <= fr::kRunsKept; ++i)
            text += unknown.map + "|" + std::to_string(unknown.objective) + "|" + std::to_string(i) + ",5|m" +
                    std::to_string(i) + "\n";

        fr::MissionTimes times = fr::ParseMissionTimes(text);
        CHECK(times.badLines == 0);
        fr::AddRun(times.runs, {{kParis, 119, {300}}});

        const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(times));
        CHECK(read.badLines == 0);
        REQUIRE(read.runs.size() == fr::kRunsKept + 2); // the unknown one's newest 20, and both of Time Trial on Paris
        CHECK(read.runs[1] == fr::FileRun {{unknown.map, unknown.objective, {1, 5}}, {"m1"}});

        const Runs runs = fr::RunsOf(read);
        CHECK(fr::PaceFor(runs, kParis, 119).first == 20.0);
        CHECK(fr::PaceFor(runs, kNewMap, 119).source == fr::PaceSource::Unavailable);
    }
}

TEST_CASE("mission times file: wins this version has no pace for are left out when the file would be too big") {
    std::string text = kHeader + kParis + "|119|100,50\n";
    std::string waits = "1";

    for (size_t i = 1; i < fr::kMaxRunTimes; ++i)
        waits += ",864000";

    for (int i = 0; text.size() < fr::kMaxMissionTimesBytes - 1200; ++i) {
        text += "assembly:/map" + std::to_string(i) + ".entity|119|1\n";
        text += kParis + "|" + std::to_string(1000 + i) + "|" + waits + "\n";
    }

    fr::MissionTimes times = fr::ParseMissionTimes(text);
    REQUIRE(times.read == MissionTimesRead::Ok);
    REQUIRE(times.badLines == 0);
    REQUIRE(times.runs.size() > 1000);
    const std::vector<int> most(fr::kMaxRunTimes, fr::kMaxRunTenths);

    for (int i = 0; i < 5; ++i)
        fr::AddRun(times.runs, {{kMiami, 117, most}});

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(times));
    CHECK(read.read == MissionTimesRead::Ok);
    Runs expected {{kParis, 119, {100, 50}}};
    expected.insert(expected.end(), 5, {kMiami, 117, most});
    CHECK(fr::RunsOf(read) == expected);
}

TEST_CASE("mission times file: the fullest history still fits") {
    fr::MissionTimes times;
    times.otherColumns = {"mood"}; // the first thing left out of a file that is too big

    for (const fr::FreelancerMap& map : fr::FreelancerMaps()) {
        for (const fr::TimedObjective& objective : fr::TimedObjectiveList()) {
            if (fr::IsShowdownScene(map.scene) != (objective.number == 126))
                continue;

            const size_t most = objective.perTarget ? size_t {fr::kMaxRunTargets} : fr::kMaxRunTimes;

            for (size_t i = 0; i < fr::kRunsKept; ++i)
                fr::AddRun(
                    times.runs,
                    {{std::string(map.scene), objective.number, std::vector<int>(most, fr::kMaxRunTenths)}, {""}});
        }
    }

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(times));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.otherColumns == times.otherColumns);
    CHECK(read.runs == times.runs);
}
