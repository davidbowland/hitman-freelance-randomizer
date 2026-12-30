#include "doctest.h"

#include "MissionTimesFile.h"

#include "FreelancerMaps.h"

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
const std::string kHeader = kVersion + "map|first|gaps\n";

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
    const Runs runs {{kParis, 558, {169, 0}}, {kMiami, 1234, {}}, {kParis, 0, {7}}};
    const std::string text = fr::FormatMissionTimes(Times(runs));
    CHECK(text == kHeader + kParis + "|558|169,0\n" + kMiami + "|1234|\n" + kParis + "|0|7\n");

    const fr::MissionTimes read = fr::ParseMissionTimes(text);
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(fr::RunsOf(read) == runs);
    CHECK(read.badLines == 0);
}

TEST_CASE("mission times file: a history without wins") {
    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes({}));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.runs.empty());
    // Without the columns' line, it isn't a whole history, though no win is lost with it.
    CHECK(fr::ParseMissionTimes("freelancer-times 1").read == MissionTimesRead::BadHeader);
}

TEST_CASE("mission times file: bad lines are skipped, and only those") {
    const std::string good = kParis + "|100|50\n";
    std::string tooManyGaps;

    for (int i = 1; i < fr::kMaxRunTargets; ++i)
        tooManyGaps += ",1";

    for (const std::string& bad : std::vector<std::string> {
             "garbage",
             "||",
             kParis,
             kParis + "|100",
             kParis + "|100|50|9",
             kParis + "|100|50,",
             kParis + "|100|,50",
             kParis + "||50",
             kParis + "|-100|50",
             kParis + "|100|-50",
             kParis + "|nan|50",
             kParis + "|100|inf",
             kParis + "|10.5|50",
             kParis + "|1e3|50",
             kParis + "|0x10|50",
             kParis + "| 100|50",
             kParis + "|99999999999999999999999|50",
             kParis + "|100|2147483647",
             kParis + "|100|1" + tooManyGaps,
             "not a map|100|50",
             "|100|50",
             std::string("\0\x01\xFF|100|50", 10),
         }) {
        CAPTURE(bad);
        const fr::MissionTimes read = fr::ParseMissionTimes(kHeader + good + bad + "\n" + good);
        CHECK(read.read == MissionTimesRead::Ok);
        CHECK(read.badLines == 1);
        CHECK(fr::RunsOf(read) == Runs {{kParis, 100, {50}}, {kParis, 100, {50}}});
    }
}

TEST_CASE("mission times file: Windows line ends, blank lines, a byte order mark and no last line end") {
    const fr::MissionTimes read = fr::ParseMissionTimes("\xEF\xBB\xBF"
                                                        "freelancer-times 1\r\n\r\nmap|first|gaps\r\n\r\n" +
                                                        kParis + "|100|50\r\n" + kMiami + "|7|");
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.badLines == 0);
    CHECK(fr::RunsOf(read) == Runs {{kParis, 100, {50}}, {kMiami, 7, {}}});
}

TEST_CASE("mission times file: a map in other capitals counts as the same map") {
    const fr::MissionTimes read =
        fr::ParseMissionTimes(kHeader + "ASSEMBLY:/_PRO/Scenes/Missions/PARIS/scene_peacock_mild_craps.entity|5|\n");
    REQUIRE(read.runs.size() == 1);
    CHECK(read.runs.front().run.map == kParis);
}

TEST_CASE("mission times file: a newer version, a bad header and a file too big are told apart") {
    const std::string line = "map|first|gaps\n" + kParis + "|100|\n";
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

TEST_CASE("mission times file: each map keeps its newest 20") {
    std::string text = kHeader + kMiami + "|1|\n";

    for (int i = 1; i <= 25; ++i)
        text += kParis + "|" + std::to_string(i) + "|\n";

    fr::MissionTimes times = fr::ParseMissionTimes(text);
    Runs runs = fr::RunsOf(times);
    REQUIRE(runs.size() == 21);
    CHECK(runs[0].map == kMiami);
    CHECK(runs[1].first == 6);
    CHECK(runs[20].first == 25);

    fr::AddRun(times.runs, {{kParis, 26, {}}});
    runs = fr::RunsOf(times);
    REQUIRE(runs.size() == 21);
    CHECK(runs[0].map == kMiami);
    CHECK(runs[1].first == 7);
    CHECK(runs[20].first == 26);

    fr::AddRun(times.runs, {{kMiami, 2, {}}});
    CHECK(times.runs.size() == 22);
}

TEST_CASE("mission times file: columns are found by name, in any order") {
    const Runs expected {{kParis, 100, {50, 60}}, {kMiami, 7, {}}};
    CHECK(RunsIn(kVersion + "gaps|map|first\n50,60|" + kParis + "|100\n|" + kMiami + "|7\n") == expected);
    CHECK(RunsIn(kVersion + "first|mood|gaps|map\n100|calm|50,60|" + kParis + "\n7|||" + kMiami + "\n") == expected);
}

TEST_CASE("mission times file: a needed column missing or a column named twice makes it no history") {
    for (const char* const names : {"map|first", "first|gaps", "map|gaps", "Map|first|gaps", "map|first|gaps|first",
                                    "map|first|gaps|mood|mood"}) {
        CAPTURE(names);
        const fr::MissionTimes read = fr::ParseMissionTimes(kVersion + names + "\n" + kParis + "|100|50\n");
        CHECK(read.read == MissionTimesRead::BadHeader);
        CHECK(read.runs.empty());
    }

    // The wins right after the version: nothing names their values.
    CHECK(fr::ParseMissionTimes(kVersion + kParis + "|100|50\n").read == MissionTimesRead::BadHeader);
}

TEST_CASE("mission times file: unknown columns are written back with their own wins") {
    std::string text = kVersion + "mood|map|first|gaps|date\n";

    for (size_t i = 0; i < fr::kRunsKeptPerMap; ++i)
        text += "m" + std::to_string(i) + "|" + kParis + "|" + std::to_string(i) + "|5|d" + std::to_string(i) + "\n";

    fr::MissionTimes times = fr::ParseMissionTimes(text);
    CHECK(times.badLines == 0);
    fr::AddRun(times.runs, {{kParis, 999, {}}}); // the oldest goes
    fr::AddRun(times.runs, {{kMiami, 7, {}}});

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(times));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.otherColumns == std::vector<std::string> {"mood", "date"});
    REQUIRE(read.runs.size() == fr::kRunsKeptPerMap + 1);
    CHECK(read.runs.front() == fr::FileRun {{kParis, 1, {5}}, {"m1", "d1"}});
    CHECK(read.runs[18] == fr::FileRun {{kParis, 19, {5}}, {"m19", "d19"}});
    CHECK(read.runs[19] == fr::FileRun {{kParis, 999, {}}, {"", ""}});
    CHECK(read.runs[20] == fr::FileRun {{kMiami, 7, {}}, {"", ""}});
}

TEST_CASE("mission times file: a short line counts when it has what is needed, a long one doesn't") {
    const fr::MissionTimes read =
        fr::ParseMissionTimes(kVersion + "map|first|gaps|mood|date\n" + kParis + "|100|50|calm\n" + kMiami + "|7|\n" +
                              kParis + "|100\n" + kParis + "|100|50|calm|today|more\n");
    CHECK(read.badLines == 2);
    CHECK(read.runs == std::vector<fr::FileRun> {{{kParis, 100, {50}}, {"calm", ""}}, {{kMiami, 7, {}}, {"", ""}}});
}

TEST_CASE("mission times file: unknown columns that would make the file too big are left out") {
    fr::MissionTimes times = Times({{kParis, 100, {50}}, {kMiami, 7, {}}});
    times.otherColumns = {"mood"};
    times.runs[0].others = {std::string(fr::kMaxMissionTimesBytes, 'x')};

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(times));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.otherColumns.empty());
    CHECK(fr::RunsOf(read) == fr::RunsOf(times));
}

TEST_CASE("mission times file: wins on a map this version doesn't know are kept, and no pace comes from them") {
    std::string text = kVersion + "map|first|gaps|mood\n" + kParis + "|100|50|\n";

    for (size_t i = 0; i <= fr::kRunsKeptPerMap; ++i)
        text += kNewMap + "|" + std::to_string(i) + "|5|m" + std::to_string(i) + "\n";

    fr::MissionTimes times = fr::ParseMissionTimes(text);
    CHECK(times.badLines == 0);
    fr::AddRun(times.runs, {{kParis, 300, {}}});

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(times));
    CHECK(read.badLines == 0);
    REQUIRE(read.runs.size() == fr::kRunsKeptPerMap + 2); // the map's newest 20, and both on Paris
    CHECK(read.runs[1] == fr::FileRun {{kNewMap, 1, {5}}, {"m1"}});

    const Runs runs = fr::RunsOf(read);
    CHECK(fr::PaceFor(runs, kParis).first == 20.0);
    CHECK(fr::PaceFor(runs, kNewMap).source == fr::PaceSource::Unavailable);
}

TEST_CASE("mission times file: wins on unknown maps that would make the file too big are left out") {
    std::string text = kHeader + kParis + "|100|50\n";

    for (int i = 0; text.size() < fr::kMaxMissionTimesBytes - 100; ++i)
        text += "assembly:/map" + std::to_string(i) + ".entity|1|\n";

    fr::MissionTimes times = fr::ParseMissionTimes(text);
    REQUIRE(times.read == MissionTimesRead::Ok);
    REQUIRE(times.runs.size() > 1000);
    fr::AddRun(times.runs, {{kMiami, 7, std::vector<int>(20, fr::kMaxRunTenths)}});

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(times));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(fr::RunsOf(read) == Runs {{kParis, 100, {50}}, {kMiami, 7, std::vector<int>(20, fr::kMaxRunTenths)}});
}

TEST_CASE("mission times file: the fullest history still fits") {
    Runs runs;
    const std::vector<int> gaps(static_cast<size_t>(fr::kMaxRunTargets) - 1, fr::kMaxRunTenths);

    for (const fr::FreelancerMap& map : fr::FreelancerMaps()) {
        for (size_t i = 0; i < fr::kRunsKeptPerMap; ++i)
            runs.push_back({std::string(map.scene), fr::kMaxRunTenths, gaps});
    }

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(Times(runs)));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(fr::RunsOf(read) == runs);
}
