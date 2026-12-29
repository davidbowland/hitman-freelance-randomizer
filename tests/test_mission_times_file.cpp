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
const std::string kHeader = "freelancer-times 1\n";

} // namespace

TEST_CASE("mission times file: one line per win, read back the same") {
    const std::vector<MissionRun> runs {{kParis, 558, {169, 0}}, {kMiami, 1234, {}}, {kParis, 0, {7}}};
    const std::string text = fr::FormatMissionTimes(runs);
    CHECK(text == kHeader + kParis + "|3|558|169,0\n" + kMiami + "|1|1234|\n" + kParis + "|2|0|7\n");

    const fr::MissionTimes read = fr::ParseMissionTimes(text);
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.runs == runs);
    CHECK(read.badLines == 0);
}

TEST_CASE("mission times file: a history without wins") {
    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes({}));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.runs.empty());
    CHECK(fr::ParseMissionTimes("freelancer-times 1").read == MissionTimesRead::Ok);
}

TEST_CASE("mission times file: bad lines are skipped, and only those") {
    const std::string good = kParis + "|2|100|50\n";

    for (const std::string& bad : std::vector<std::string> {
             "garbage",
             "||||",
             kParis,
             kParis + "|2|100",
             kParis + "|2|100|50|9",
             kParis + "|2|100|",
             kParis + "|1|100|50",
             kParis + "|3|100|50",
             kParis + "|3|100|50,",
             kParis + "|3|100|,50",
             kParis + "|0|100|",
             kParis + "|-1|100|",
             kParis + "|2|-100|50",
             kParis + "|2|100|-50",
             kParis + "|2|nan|50",
             kParis + "|2|100|inf",
             kParis + "|2|10.5|50",
             kParis + "|2|1e3|50",
             kParis + "|2|0x10|50",
             kParis + "|2| 100|50",
             kParis + "|2|99999999999999999999999|50",
             kParis + "|2|100|2147483647",
             kParis + "|2147483648|100|50",
             kParis + "|1000000|100|50",
             "assembly:/not/a/map.entity|2|100|50",
             "|2|100|50",
             std::string("\0\x01\xFF|2|100|50", 12),
         }) {
        CAPTURE(bad);
        const fr::MissionTimes read = fr::ParseMissionTimes(kHeader + good + bad + "\n" + good);
        CHECK(read.read == MissionTimesRead::Ok);
        CHECK(read.badLines == 1);
        CHECK(read.runs == std::vector<MissionRun> {{kParis, 100, {50}}, {kParis, 100, {50}}});
    }
}

TEST_CASE("mission times file: Windows line ends, blank lines, a byte order mark and no last line end") {
    const fr::MissionTimes read = fr::ParseMissionTimes("\xEF\xBB\xBF"
                                                        "freelancer-times 1\r\n\r\n" +
                                                        kParis + "|2|100|50\r\n" + kMiami + "|1|7|");
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.badLines == 0);
    CHECK(read.runs == std::vector<MissionRun> {{kParis, 100, {50}}, {kMiami, 7, {}}});
}

TEST_CASE("mission times file: a map in other capitals counts as the same map") {
    const fr::MissionTimes read =
        fr::ParseMissionTimes(kHeader + "ASSEMBLY:/_PRO/Scenes/Missions/PARIS/scene_peacock_mild_craps.entity|1|5|\n");
    REQUIRE(read.runs.size() == 1);
    CHECK(read.runs.front().map == kParis);
}

TEST_CASE("mission times file: a newer version, a bad header and a file too big are told apart") {
    const std::string line = kParis + "|1|100|\n";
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

    std::string big = kHeader + line;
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
    std::string text = kHeader + kMiami + "|1|1|\n";

    for (int i = 1; i <= 25; ++i)
        text += kParis + "|1|" + std::to_string(i) + "|\n";

    std::vector<MissionRun> runs = fr::ParseMissionTimes(text).runs;
    REQUIRE(runs.size() == 21);
    CHECK(runs[0].map == kMiami);
    CHECK(runs[1].first == 6);
    CHECK(runs[20].first == 25);

    fr::AddRun(runs, {kParis, 26, {}});
    REQUIRE(runs.size() == 21);
    CHECK(runs[0].map == kMiami);
    CHECK(runs[1].first == 7);
    CHECK(runs[20].first == 26);

    fr::AddRun(runs, {kMiami, 2, {}});
    CHECK(runs.size() == 22);
}

TEST_CASE("mission times file: the fullest history still fits") {
    std::vector<MissionRun> runs;
    const std::vector<int> gaps(static_cast<size_t>(fr::kMaxRunTargets) - 1, fr::kMaxRunTenths);

    for (const fr::FreelancerMap& map : fr::FreelancerMaps()) {
        for (size_t i = 0; i < fr::kRunsKeptPerMap; ++i)
            fr::AddRun(runs, {std::string(map.scene), fr::kMaxRunTenths, gaps});
    }

    const fr::MissionTimes read = fr::ParseMissionTimes(fr::FormatMissionTimes(runs));
    CHECK(read.read == MissionTimesRead::Ok);
    CHECK(read.runs == runs);
}
