#include "doctest.h"

#include "MissionTimes.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using fr::MissionRun;
using fr::PaceSource;
using fr::RunResult;

constexpr std::string_view kContract = "11111111-aaaa-bbbb-cccc-000000000001";
constexpr std::string_view kOther = "11111111-aaaa-bbbb-cccc-000000000002";
constexpr std::string_view kParis = "assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity";
constexpr std::string_view kParisCapitals = "assembly:/_PRO/scenes/missions/Paris/scene_peacock_mild_craps.entity";
constexpr std::string_view kParisShowdown = "assembly:/_pro/scenes/missions/paris/scene_peacock_hot_craps.entity";
constexpr std::string_view kMiami = "assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity";

std::string Event(std::string_view name, std::string_view value, std::string_view contract = kContract) {
    return R"({"Timestamp":1.000000,"Name":")" + std::string(name) + R"(","ContractSessionId":"s","ContractId":")" +
           std::string(contract) + R"(","Value":)" + std::string(value) + "}";
}

std::string Death(std::string_view name, std::string_view time, std::string_view who, bool target = true) {
    return R"({"Timestamp":)" + std::string(time) + R"(,"Name":")" + std::string(name) + R"(","ContractId":")" +
           std::string(kContract) + R"(","Value":{"RepositoryId":")" + std::string(who) +
           R"(","KillItemRepositoryId":"tool","IsTarget":)" + (target ? "true" : "false") +
           R"(,"History":[{"RepositoryId":"47"}]}})";
}

std::string Kill(std::string_view time, std::string_view who, bool target = true) {
    return Death("Kill", time, who, target);
}

// A mission being played; Send returns what the timer said about the last event.
struct Play {
    fr::RunTimer timer;
    std::string scene {kParis};

    Play() {
        timer.Fetched(kContract);
        Send(Event("ContractStart", "{}"));
    }

    std::optional<RunResult> Send(const std::string& json) { return timer.OnEvent(json, scene); }

    void Targets(int count) { Send(Event("NumberOfTargets", std::to_string(count))); }

    std::optional<RunResult> Flow(std::string_view index) {
        return Send(Event("CpdSet", R"({"Other":5.000000,"CPDGameflowIndex":)" + std::string(index) + "}"));
    }

    std::optional<RunResult> Leave() {
        Send(Event("EvergreenExitTriggered", "\"\""));
        return Flow("13.000000");
    }

    std::optional<RunResult> Win() {
        Send(Event("NoTargetsLeft", "\"\""));
        return Leave();
    }
};

bool Refused(const std::optional<RunResult>& result) {
    return result && !result->run && !result->problem.empty();
}

MissionRun Run(int first, std::vector<int> gaps, std::string_view map = kParis) {
    return {std::string(map), first, std::move(gaps)};
}

} // namespace

TEST_CASE("run timer: a win gives the first time and each gap") {
    Play play;
    play.Targets(3);
    play.Targets(1); // the game's second, smaller count
    CHECK_FALSE(play.Send(Kill("55.828327", "a")));
    play.Send(Kill("60.0", "guard", false));
    play.Send(Kill("72.727707", "b"));
    play.Send(Kill("100.04", "c"));
    const auto result = play.Win();
    REQUIRE(result);
    REQUIRE(result->run);
    CHECK(*result->run == Run(558, {169, 273}));
    CHECK(result->run->Targets() == 3);
}

TEST_CASE("run timer: one target gives no gaps, and the map is spelled the known way") {
    Play play;
    play.scene = kParisCapitals;
    play.Targets(1);
    play.Send(Kill("12.34", "a"));
    const auto result = play.Win();
    REQUIRE(result);
    REQUIRE(result->run);
    CHECK(*result->run == Run(123, {}));
}

TEST_CASE("run timer: deaths count by their own time, whatever order they are sent in, and may share one") {
    Play play;
    play.Targets(3);
    play.Send(Kill("30.0", "a"));
    play.Send(Kill("20.0", "b"));
    play.Send(Kill("30.0", "c"));
    const auto result = play.Win();
    REQUIRE(result);
    REQUIRE(result->run);
    CHECK(*result->run == Run(200, {100, 0}));
}

TEST_CASE("run timer: a target is timed at the kill, not when pacified, and once") {
    Play play;
    play.Targets(2);
    play.Send(Death("Pacify", "5.0", "a"));
    play.Send(Kill("10.0", "a"));
    play.Send(Kill("15.0", "A"));
    play.Send(Kill("20.0", "b"));
    const auto result = play.Win();
    REQUIRE(result);
    REQUIRE(result->run);
    CHECK(*result->run == Run(100, {100}));
}

TEST_CASE("run timer: a win is reported once") {
    Play play;
    play.Targets(1);
    play.Send(Kill("10.0", "a"));
    REQUIRE(play.Win());
    CHECK_FALSE(play.Flow("13"));
}

TEST_CASE("run timer: a count of zero is not the mission's") {
    Play play;
    play.Targets(0);
    CHECK_FALSE(play.timer.Targets());
    play.Targets(2);
    play.Targets(1);
    CHECK(play.timer.Targets() == 2);
}

TEST_CASE("run timer: a win whose deaths were not all timed gives a reason") {
    Play play;

    SUBCASE("a target died without a kill event") {
        play.Targets(2);
        play.Send(Kill("10.0", "a"));
    }
    SUBCASE("more kills than targets") {
        play.Targets(1);
        play.Send(Kill("10.0", "a"));
        play.Send(Kill("11.0", "b"));
    }
    SUBCASE("the target count was never sent") {
        play.Send(Kill("10.0", "a"));
    }
    SUBCASE("a kill without a usable time") {
        play.Targets(1);
        play.Send(Kill("-4.0", "a"));
        play.Send(Kill("1e300", "a"));
        play.Send(Kill("\"soon\"", "a"));
    }

    CHECK(Refused(play.Win()));
}

TEST_CASE("run timer: the game must report every target dead by the time of the win") {
    Play play;
    play.Targets(1);
    play.Send(Kill("10.0", "a"));

    SUBCASE("never reported") {
        CHECK(Refused(play.Leave()));
    }
    SUBCASE("reported after the exit") {
        play.Send(Event("EvergreenExitTriggered", "\"\""));
        play.Send(Event("NoTargetsLeft", "\"\""));
        const auto result = play.Flow("13");
        REQUIRE(result);
        REQUIRE(result->run);
        CHECK(*result->run == Run(100, {}));
    }
}

TEST_CASE("run timer: other endings record nothing") {
    Play play;
    play.Targets(1);
    play.Send(Kill("10.0", "a"));
    play.Send(Event("NoTargetsLeft", "\"\""));

    SUBCASE("a win state without the exit") {
        CHECK_FALSE(play.Flow("13"));
    }
    SUBCASE("an exit the game counts as lost") {
        play.Send(Event("EvergreenExitTriggered", "\"\""));
        CHECK_FALSE(play.Flow("12.000000"));
        CHECK_FALSE(play.Flow("15"));
        CHECK_FALSE(play.Flow("17"));
    }
    SUBCASE("a won showdown's state") {
        play.Send(Event("EvergreenExitTriggered", "\"\""));
        CHECK_FALSE(play.Flow("16"));
    }
    SUBCASE("a showdown's scene") {
        play.scene = kParisShowdown;
        CHECK(Refused(play.Leave()));
    }
    SUBCASE("a scene that is no known map") {
        play.scene = "assembly:/somewhere/else.entity";
        CHECK(Refused(play.Leave()));
    }
}

TEST_CASE("run timer: a restart starts the times and the count again") {
    Play play;
    play.Targets(2);
    play.Send(Kill("10.0", "a"));

    SUBCASE("the fetch, the failure, the clear and the start, as the game sends them") {
        play.timer.Fetched(kContract);
        play.Send(Event("ContractFailed", "\"restart\""));
        play.timer.ForgetRun();
        play.Send(Event("ContractStart", "{}"));
    }
    SUBCASE("the failure alone") {
        play.Send(Event("ContractFailed", "\"restart\""));
    }
    SUBCASE("the start alone") {
        play.Send(Event("ContractStart", "{}"));
    }
    SUBCASE("the scene clear alone") {
        play.timer.ForgetRun();
    }

    CHECK_FALSE(play.timer.Targets());
    play.Targets(2);
    play.Send(Kill("40.0", "b"));
    play.Send(Kill("50.0", "a"));
    const auto result = play.Win();
    REQUIRE(result);
    REQUIRE(result->run);
    CHECK(*result->run == Run(400, {100}));
}

TEST_CASE("run timer: a failure after the exit leaves nothing to win") {
    Play play;
    play.Targets(1);
    play.Send(Kill("10.0", "a"));
    play.Send(Event("NoTargetsLeft", "\"\""));
    play.Send(Event("EvergreenExitTriggered", "\"\""));
    play.Send(Event("ContractFailed", "\"\""));
    CHECK_FALSE(play.Flow("13"));
}

TEST_CASE("run timer: another contract's events don't count") {
    Play play;
    play.Send(Event("NumberOfTargets", "5", kOther));
    CHECK_FALSE(play.timer.Targets());
    play.Targets(1);
    play.Send(Kill("10.0", "a"));
    play.Send(Event("ContractStart", "{}", kOther));
    CHECK(play.timer.Targets() == 1);

    // The next contract was fetched: this one's win no longer counts.
    play.timer.Fetched(kOther);
    CHECK_FALSE(play.Win());
}

TEST_CASE("run timer: nothing fetched, nothing counted") {
    fr::RunTimer timer;
    timer.OnEvent(R"({"Name":"NumberOfTargets","ContractId":"","Value":2})", kParis);
    timer.OnEvent(R"({"Name":"NumberOfTargets","Value":2})", kParis);
    CHECK_FALSE(timer.Targets());
}

TEST_CASE("run timer: a kill cut short is timed right or not at all") {
    const std::string kill = Kill("10.0", "a");

    for (size_t size = 0; size < kill.size(); ++size) {
        CAPTURE(size);
        Play play;
        play.Targets(1);
        play.Send(kill.substr(0, size));
        const auto result = play.Win();
        REQUIRE(result);

        // Until it says it was a target's, there is nothing to count.
        if (size < kill.find("\"IsTarget\":true"))
            CHECK(Refused(result));
        else if (result->run)
            CHECK(*result->run == Run(100, {}));
    }
}

TEST_CASE("run timer: a win state cut before its number is no win") {
    const std::string won = Event("CpdSet", R"({"CPDGameflowIndex":13.000000})");
    Play play;
    play.Targets(1);
    play.Send(Kill("10.0", "a"));
    play.Send(Event("NoTargetsLeft", "\"\""));
    play.Send(Event("EvergreenExitTriggered", "\"\""));

    for (size_t size = 0; size < won.find("13.0") + 2; ++size)
        CHECK_FALSE(play.Send(won.substr(0, size)));

    CHECK(play.Send(won));
}

TEST_CASE("pace: medians of one map's first times and gaps") {
    const std::vector<MissionRun> history {
        Run(1000, {100, 500}),
        Run(9999, {9999}, kMiami),
        Run(3000, {}),
        Run(2000, {300}),
    };
    const fr::MapPace pace = fr::PaceFor(history, kParisCapitals);
    CHECK(pace.source == PaceSource::Wins);
    CHECK(pace.first == doctest::Approx(200.0));
    REQUIRE(pace.gap);
    CHECK(*pace.gap == doctest::Approx(30.0));
}

TEST_CASE("pace: an even number of values uses the middle two's average") {
    const std::vector<MissionRun> history {Run(9000, {40}), Run(1000, {10}), Run(2001, {20}), Run(1500, {25})};
    const fr::MapPace pace = fr::PaceFor(history, kParis);
    CHECK(pace.first == doctest::Approx(175.05));
    REQUIRE(pace.gap);
    CHECK(*pace.gap == doctest::Approx(2.25));
}

TEST_CASE("pace: what there is to go on") {
    const std::vector<MissionRun> history {Run(1000, {})};
    CHECK(fr::PaceFor(history, kParis).source == PaceSource::Wins);
    CHECK_FALSE(fr::PaceFor(history, kParis).gap);
    CHECK(fr::PaceFor(history, kMiami).source == PaceSource::NoWins);
    CHECK(fr::PaceFor({}, kParis).source == PaceSource::NoWins);
    CHECK(fr::PaceFor(history, kParisShowdown).source == PaceSource::Showdown);
    CHECK(fr::PaceFor(history, "").source == PaceSource::Unavailable);
}

TEST_CASE("pace: the usual time adds a gap for each target after the first") {
    const fr::MapPace known {PaceSource::Wins, 100.0, 20.5};
    CHECK(fr::UsualSeconds(known, 1, 60) == doctest::Approx(100.0));
    CHECK(fr::UsualSeconds(known, 3, 60) == doctest::Approx(141.0));

    const fr::MapPace noGap {PaceSource::Wins, 100.0, {}};
    CHECK(fr::UsualSeconds(noGap, 1, 60) == doctest::Approx(100.0));
    CHECK(fr::UsualSeconds(noGap, 3, 60) == doctest::Approx(220.0));
}
