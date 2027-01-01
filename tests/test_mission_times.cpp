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

std::string EventAt(std::string_view time, std::string_view name, std::string_view value,
                    std::string_view contract = kContract) {
    return R"({"Timestamp":)" + std::string(time) + R"(,"Name":")" + std::string(name) +
           R"(","ContractSessionId":"s","ContractId":")" + std::string(contract) + R"(","Value":)" +
           std::string(value) + "}";
}

std::string Event(std::string_view name, std::string_view value, std::string_view contract = kContract) {
    return EventAt("1.000000", name, value, contract);
}

std::string VictimEvent(std::string_view name, std::string_view time, std::string_view who, bool target = true) {
    return R"({"Timestamp":)" + std::string(time) + R"(,"Name":")" + std::string(name) + R"(","ContractId":")" +
           std::string(kContract) + R"(","Value":{"RepositoryId":")" + std::string(who) +
           R"(","KillItemRepositoryId":"tool","IsTarget":)" + (target ? "true" : "false") +
           R"(,"History":[{"RepositoryId":"47"}]}})";
}

std::string Kill(std::string_view time, std::string_view who, bool target = true) {
    return VictimEvent("Kill", time, who, target);
}

std::string Disguise(std::string_view time, std::string_view outfit) {
    return EventAt(time, "Disguise", "\"" + std::string(outfit) + "\"");
}

std::string Setpiece(std::string_view time, std::string_view type) {
    return EventAt(
        time, "setpieces",
        R"({"RepositoryId":"r","name_metricvalue":"NotAvailable","setpieceHelper_metricvalue":"Enter_Crate",)"
        R"("setpieceType_metricvalue":")" +
            std::string(type) + R"(","toolUsed_metricvalue":"NA"})");
}

std::string Unnoticed(std::string_view time) {
    return EventAt(time, "Unnoticed_Pacified", R"({"RepositoryId":"guard","IsTarget":false})");
}

std::string Suspect(std::string_view who) {
    return EventAt("0.000000", "AddSuspectGlow", R"({"Event_ContactID":")" + std::string(who) + "\"}");
}

std::string Activation(std::string_view name, std::string_view time = "0.000000", bool dummy = false) {
    return EventAt(time, name,
                   std::string(R"({"SafehouseDummy":)") + (dummy ? "true" : "false") + R"(,"Payout":"4150"})");
}

constexpr std::string_view kDisguising = "Activate_Timed_Disguising";
constexpr std::string_view kHiding = "Activate_Timed_Hiding";
constexpr std::string_view kTrial = "Activate_Timed_NumberOfTargets";
constexpr std::string_view kTakedown = "Activate_Timed_SilientTakedown";
constexpr std::string_view kPacifying = "Activate_Hot_Timed_Pacifying_Suspect";

// A mission being played with the objective of this activation event (none: empty); Send returns what the timer said
// about the last event.
struct Play {
    fr::RunTimer timer;
    std::string scene {kParis};

    explicit Play(std::string_view activation = kTrial) {
        timer.Fetched(kContract);
        Send(Event("ContractStart", "{}"));

        if (!activation.empty())
            Send(Activation(activation));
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

    // A reset objective's win, whose last target died at this time.
    std::optional<RunResult> WinAt(std::string_view time) {
        Send(EventAt(time, "NoTargetsLeft", "\"\""));
        return Leave();
    }

    std::optional<RunResult> WinShowdown() {
        Send(Event("EvergreenExitTriggered", "\"\""));
        return Flow("16.000000");
    }
};

bool Refused(const std::optional<RunResult>& result) {
    return result && !result->run && !result->problem.empty();
}

MissionRun Run(std::vector<int> times, std::string_view map = kParis, int objective = 119) {
    return {std::string(map), objective, std::move(times)};
}

// A win's times; the test fails when it wasn't one to save.
std::vector<int> TimesOf(const std::optional<RunResult>& result) {
    REQUIRE(result);
    CAPTURE(result->problem);
    REQUIRE(result->run);
    return result->run->times;
}

} // namespace

TEST_CASE("run timer: Time Trial gives the first death's time, then each gap") {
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
    CHECK(*result->run == Run({558, 169, 273}));
}

TEST_CASE("run timer: one target gives one time, and the map is spelled the known way") {
    Play play;
    play.scene = kParisCapitals;
    play.Targets(1);
    play.Send(Kill("12.34", "a"));
    const auto result = play.Win();
    REQUIRE(result);
    REQUIRE(result->run);
    CHECK(*result->run == Run({123}));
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
    CHECK(*result->run == Run({200, 100, 0}));
}

TEST_CASE("run timer: a target is timed at the kill, not when pacified, and once") {
    Play play;
    play.Targets(2);
    play.Send(VictimEvent("Pacify", "5.0", "a"));
    play.Send(Kill("10.0", "a"));
    play.Send(Kill("15.0", "A"));
    play.Send(Kill("20.0", "b"));
    const auto result = play.Win();
    REQUIRE(result);
    REQUIRE(result->run);
    CHECK(*result->run == Run({100, 100}));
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

TEST_CASE("run timer: the mission's objective is the one activated in it, until the run is cleared") {
    Play play {""};
    CHECK_FALSE(play.timer.Objective());
    // The safehouse's, sent when the objective is taken there.
    play.Send(Activation(kHiding, "0.000000", true));
    CHECK_FALSE(play.timer.Objective());

    struct Named {
        std::string_view event;
        int objective;
    };
    const std::vector<Named> all {
        {kDisguising, 117}, {kHiding, 118}, {kTrial, 119}, {kTakedown, 120}, {kPacifying, 126}};

    for (const auto& [event, objective] : all) {
        CAPTURE(event);
        const auto start = [&] {
            play.Send(Activation(event));
            CHECK(play.timer.Objective() == objective);
        };

        play.timer.Fetched(kContract);
        CHECK_FALSE(play.timer.Objective());
        start();
        play.Send(Event("ContractStart", "{}"));
        CHECK_FALSE(play.timer.Objective());
        start();
        play.Send(Event("ContractFailed", "{}"));
        CHECK_FALSE(play.timer.Objective());
        start();
        // A scene clear, or a pause.
        play.timer.ForgetRun();
        CHECK_FALSE(play.timer.Objective());
        start();
    }

    // Another contract's activation isn't this mission's.
    play.timer.Fetched(kOther);
    play.Send(Activation(kTrial));
    CHECK_FALSE(play.timer.Objective());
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
        CHECK(*result->run == Run({100}));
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
    SUBCASE("a won showdown's state in a normal mission") {
        play.Send(Event("EvergreenExitTriggered", "\"\""));
        CHECK_FALSE(play.Flow("16"));
    }
    SUBCASE("a won mission's state in a showdown") {
        play.scene = kParisShowdown;
        CHECK_FALSE(play.Leave());
    }
    SUBCASE("a showdown") {
        play.scene = kParisShowdown;
        CHECK(Refused(play.WinShowdown()));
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
    play.Send(Activation(kTrial));
    play.Targets(2);
    play.Send(Kill("40.0", "b"));
    play.Send(Kill("50.0", "a"));
    const auto result = play.Win();
    REQUIRE(result);
    REQUIRE(result->run);
    CHECK(*result->run == Run({400, 100}));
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
            CHECK(*result->run == Run({100}));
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

TEST_CASE("run timer: a win without a timed objective gives that as the reason") {
    Play play("");
    play.Targets(1);
    play.Send(Kill("10.0", "a"));

    SUBCASE("none was activated") {}
    SUBCASE("only the safehouse's was") {
        play.Send(Activation(kTrial, "0.0", true));
    }

    const auto result = play.Win();
    REQUIRE(Refused(result));
    CHECK(result->problem == "no timed objective");
}

TEST_CASE("run timer: Get Disguises' waits end at each disguise not worn since the start") {
    Play play("");
    play.Send(Disguise("0.0", "waiter")); // before the start: new again after it
    play.Send(Activation(kDisguising, "2.0"));
    play.Send(Disguise("12.0", "waiter"));
    play.Send(Disguise("20.0", "guard"));
    play.Send(Disguise("30.0", "waiter"));
    play.Send(Disguise("35.0", "GUARD"));
    play.Send(EventAt("36.0", "Disguise", "{}"));
    play.Send(Setpiece("37.0", "Enter_Closet"));
    play.Send(Unnoticed("38.0"));
    play.Send(Disguise("40.04", "chef"));
    const auto result = play.WinAt("100.0");
    CHECK(TimesOf(result) == std::vector {100, 80, 200, 600});
    CHECK(result->run->objective == 117);
    CHECK(result->run->map == kParis);
}

TEST_CASE("run timer: Hide and Seek's waits end at closets and crates only") {
    Play play(kHiding);
    play.Send(Setpiece("10.0", "Enter_Closet"));
    play.Send(Setpiece("15.0", "HIPS_Enter"));
    play.Send(Setpiece("16.0", "DefaultActivators"));
    play.Send(Setpiece("17.0", "Enter_Closet_Other"));
    play.Send(Disguise("18.0", "guard"));
    play.Send(Setpiece("20.0", "Exit_Closet"));
    play.Send(Setpiece("50.0", "Enter_Crate"));
    play.Send(Setpiece("50.0", "Exit_Crate"));
    const auto result = play.WinAt("61.0");
    CHECK(TimesOf(result) == std::vector {100, 100, 300, 0, 110});
    CHECK(result->run->objective == 118);
}

TEST_CASE("run timer: Silent Takedown's waits end at unnoticed knockouts only") {
    Play play(kTakedown);
    play.Send(Unnoticed("10.0"));
    play.Send(VictimEvent("Pacify", "20.0", "guard", false));
    play.Send(Kill("25.0", "a"));
    play.Send(Unnoticed("30.0"));
    const auto result = play.WinAt("60.0");
    CHECK(TimesOf(result) == std::vector {100, 200, 300});
    CHECK(result->run->objective == 120);
}

TEST_CASE("run timer: Pacify Suspects' waits end at pacified suspects, and the first target's death ends it") {
    Play play("");
    play.scene = kParisShowdown;
    play.Send(Suspect("ann"));
    play.Send(Activation(kPacifying));
    play.Send(Suspect("bob"));
    play.Send(VictimEvent("Pacify", "10.0", "ANN", false));
    play.Send(VictimEvent("Pacify", "15.0", "guard", false));
    play.Send(Kill("16.0", "guard", false));
    play.Send(Unnoticed("17.0"));
    play.Send(VictimEvent("Pacify", "30.0", "bob", false));
    play.Send(VictimEvent("Pacify", "45.0", "ann", false)); // again
    play.Send(Kill("65.0", "target"));
    play.Send(Kill("90.0", "another"));
    play.Send(EventAt("91.0", "NoTargetsLeft", "\"\""));

    SUBCASE("a won showdown") {
        const auto result = play.WinShowdown();
        CHECK(TimesOf(result) == std::vector {100, 200, 150, 200});
        CHECK(result->run->objective == 126);
        CHECK(result->run->map == kParisShowdown);
    }
    SUBCASE("a won mission's state is no win there") {
        CHECK_FALSE(play.Leave());
    }
}

TEST_CASE("run timer: the other objectives aren't saved in showdowns") {
    for (const std::string_view activation : {kDisguising, kHiding, kTrial, kTakedown}) {
        CAPTURE(activation);
        Play play(activation);
        play.scene = kParisShowdown;
        play.Targets(1);
        play.Send(Kill("10.0", "a"));
        play.Send(EventAt("11.0", "NoTargetsLeft", "\"\""));
        CHECK(Refused(play.WinShowdown()));
    }
}

TEST_CASE("run timer: the first activation is the mission's, unless it was the safehouse's") {
    Play play("");
    play.Send(Activation(kDisguising, "1.0", true));
    play.Send(Unnoticed("5.0")); // nothing has started yet
    play.Send(Activation(kTakedown, "7.0"));
    play.Send(Activation(kTakedown, "20.0"));
    play.Send(Activation(kHiding, "21.0"));
    play.Send(Unnoticed("27.0"));
    const auto result = play.WinAt("30.0");
    CHECK(TimesOf(result) == std::vector {200, 30});
    CHECK(result->run->objective == 120);
}

TEST_CASE("run timer: resets count by their own time, and not after the objective's end") {
    Play play(kTakedown);
    play.Send(Unnoticed("30.0"));
    play.Send(Unnoticed("10.0"));
    play.Send(Unnoticed("55.0"));
    play.Send(EventAt("50.0", "NoTargetsLeft", "\"\""));
    play.Send(Unnoticed("50.0"));
    play.Send(Unnoticed("60.0"));
    CHECK(TimesOf(play.WinAt("70.0")) == std::vector {100, 200, 200, 0});
}

TEST_CASE("run timer: a reset objective without a reset has one wait") {
    Play play(kHiding);
    CHECK(TimesOf(play.WinAt("61.0")) == std::vector {610});
}

TEST_CASE("run timer: a reset objective whose waits can't be known gives a reason") {
    Play play(kTakedown);
    play.Send(Unnoticed("10.0"));

    SUBCASE("a reset without a time") {
        play.Send(EventAt("null", "Unnoticed_Pacified", "{}"));
        CHECK(Refused(play.WinAt("30.0")));
    }
    SUBCASE("a reset with an impossible time") {
        play.Send(Unnoticed("1e300"));
        CHECK(Refused(play.WinAt("30.0")));
    }
    SUBCASE("an end without a time, though a later one has it") {
        play.Send(EventAt("-1.0", "NoTargetsLeft", "\"\""));
        CHECK(Refused(play.WinAt("30.0")));
    }
    SUBCASE("no end") {
        CHECK(Refused(play.Leave()));
    }
    SUBCASE("a start without a time") {
        play.Send(Event("ContractStart", "{}"));
        play.Send(Activation(kTakedown, "null"));
        CHECK(Refused(play.WinAt("30.0")));
    }
    SUBCASE("a reset before the start") {
        play.Send(Event("ContractStart", "{}"));
        play.Send(Activation(kTakedown, "20.0"));
        play.Send(Unnoticed("10.0"));
        CHECK(Refused(play.WinAt("30.0")));
    }
    SUBCASE("more resets than are kept") {
        for (int i = 0; i < 5000; ++i)
            play.Send(Unnoticed("20.0"));

        CHECK(Refused(play.WinAt("30.0")));
    }
}

TEST_CASE("run timer: a restart starts a reset objective again, worn disguises included") {
    Play play(kDisguising);
    play.Send(Disguise("10.0", "guard"));
    play.Send(EventAt("null", "Disguise", "\"chef\"")); // spoils the run

    SUBCASE("the failure") {
        play.Send(Event("ContractFailed", "\"restart\""));
    }
    SUBCASE("the start") {
        play.Send(Event("ContractStart", "{}"));
    }
    SUBCASE("the fetch") {
        play.timer.Fetched(kContract);
    }
    SUBCASE("the scene clear") {
        play.timer.ForgetRun();
    }

    play.Send(Activation(kDisguising));
    play.Send(Disguise("20.0", "guard"));
    CHECK(TimesOf(play.WinAt("30.0")) == std::vector {200, 100});
}

TEST_CASE("run timer: a reset cut short is timed right or doesn't count") {
    const std::string disguise = Disguise("10.0", "guard");

    for (size_t size = 0; size <= disguise.size(); ++size) {
        CAPTURE(size);
        Play play(kDisguising);
        play.Send(disguise.substr(0, size));
        const bool readable = size >= disguise.find("guard\"") + 6;
        CHECK(TimesOf(play.WinAt("30.0")) == (readable ? std::vector {100, 200} : std::vector {300}));
    }
}

TEST_CASE("counted waits: all of them while the countdown never ran out") {
    const MissionRun run = Run({900, 1500, 0, 1499}, kParis, 117);
    CHECK(fr::CountWaits(run, 150).run == run); // exactly the limit is in time
}

TEST_CASE("counted waits: when the countdown ran out, those up to that wait, at its real length") {
    CHECK(fr::CountWaits(Run({900, 1501, 100, 5000}, kParis, 117), 150).run == Run({900, 1501}, kParis, 117));
    CHECK(fr::CountWaits(Run({3000, 100}, kParis, 126), 150).run == Run({3000}, kParis, 126));
}

TEST_CASE("counted waits: a countdown that ran out in the last wait means the player gave up") {
    for (const std::vector<int>& waits : {std::vector {900, 1501}, std::vector {1501}}) {
        const RunResult result = fr::CountWaits(Run(waits, kParis, 118), 150);
        CHECK_FALSE(result.run);
        CHECK(result.problem == "the countdown ran out and the objective wasn't done again");
    }
}

TEST_CASE("counted waits: Time Trial's times count whatever its limit was") {
    const MissionRun run = Run({9000, 100, 8000});
    CHECK(fr::CountWaits(run, 15).run == run);
}

TEST_CASE("counted waits: the 64 longest are kept, in their order") {
    // 96 waits, of which every third one is short.
    std::vector<int> waits;
    std::vector<int> longest;

    for (int i = 0; i < 96; ++i) {
        waits.push_back(i % 3 == 0 ? i : 1000 + i);

        if (i % 3 != 0)
            longest.push_back(1000 + i);
    }

    REQUIRE(longest.size() == 64);
    CHECK(fr::CountWaits(Run(waits, kParis, 120), 150).run == Run(longest, kParis, 120));

    // The one that ran out is the last that counts, then the cap applies.
    waits.push_back(2000);
    waits.push_back(1400);
    longest.erase(longest.begin()); // 1001 is now the shortest
    longest.push_back(2000);
    CHECK(fr::CountWaits(Run(waits, kParis, 120), 150).run == Run(longest, kParis, 120));
}

TEST_CASE("pace: Time Trial's medians of one map's first times and gaps") {
    const std::vector<MissionRun> history {
        Run({1000, 100, 500}), Run({9999, 9999}, kMiami), Run({3000}), Run({7777, 7777}, kParis, 117), Run({2000, 300}),
    };
    const fr::MapPace pace = fr::PaceFor(history, kParisCapitals, 119);
    CHECK(pace.source == PaceSource::Wins);
    CHECK(pace.first == doctest::Approx(200.0));
    REQUIRE(pace.gap);
    CHECK(*pace.gap == doctest::Approx(30.0));
}

TEST_CASE("pace: an even number of values uses the middle two's average") {
    const std::vector<MissionRun> history {Run({9000, 40}), Run({1000, 10}), Run({2001, 20}), Run({1500, 25})};
    const fr::MapPace pace = fr::PaceFor(history, kParis, 119);
    CHECK(pace.first == doctest::Approx(175.05));
    REQUIRE(pace.gap);
    CHECK(*pace.gap == doctest::Approx(2.25));
}

TEST_CASE("pace: a reset objective's is the median of each win's longest wait, from its own wins alone") {
    const std::vector<MissionRun> history {
        Run({100, 1800, 300}, kParis, 117), Run({1200}, kParis, 117),       Run({50, 60, 3000}, kParis, 117),
        Run({9000}, kParis, 118),           Run({9000, 9000}, kMiami, 117), Run({9000, 9000}),
    };
    const fr::MapPace pace = fr::PaceFor(history, kParis, 117);
    CHECK(pace.source == PaceSource::Wins);
    CHECK(pace.first == doctest::Approx(180.0));
    CHECK_FALSE(pace.gap);
    CHECK(fr::PaceFor(history, kParis, 118).first == doctest::Approx(900.0));
    CHECK(fr::PaceFor(history, kParis, 120).source == PaceSource::NoWins);
}

TEST_CASE("pace: the source says whether there are wins, none yet, a showdown or no known map") {
    const std::vector<MissionRun> history {Run({1000}), Run({700}, kParisShowdown, 126)};
    CHECK(fr::PaceFor(history, kParis, 119).source == PaceSource::Wins);
    CHECK_FALSE(fr::PaceFor(history, kParis, 119).gap);
    CHECK(fr::PaceFor(history, kMiami, 119).source == PaceSource::NoWins);
    CHECK(fr::PaceFor({}, kParis, 119).source == PaceSource::NoWins);
    CHECK(fr::PaceFor(history, "", 119).source == PaceSource::Unavailable);

    for (const int objective : {117, 118, 119, 120}) {
        CAPTURE(objective);
        CHECK(fr::PaceFor(history, kParisShowdown, objective).source == PaceSource::Showdown);
    }

    CHECK(fr::PaceFor(history, kParisShowdown, 126).source == PaceSource::Wins);
    CHECK(fr::PaceFor(history, kParisShowdown, 126).first == doctest::Approx(70.0));
    CHECK(fr::PaceFor({}, kParisShowdown, 126).source == PaceSource::NoWins);
}

TEST_CASE("pace: the usual time adds a gap for each target after the first") {
    const fr::MapPace known {PaceSource::Wins, 100.0, 20.5};
    CHECK(fr::UsualSeconds(known, 1, 60) == doctest::Approx(100.0));
    CHECK(fr::UsualSeconds(known, 3, 60) == doctest::Approx(141.0));

    const fr::MapPace noGap {PaceSource::Wins, 100.0, {}};
    CHECK(fr::UsualSeconds(noGap, 1, 60) == doctest::Approx(100.0));
    CHECK(fr::UsualSeconds(noGap, 3, 60) == doctest::Approx(220.0));
}
