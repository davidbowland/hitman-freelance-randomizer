#include "TimedFetch.h"

#include "TimedRoll.h"
#include "doctest.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using fr::JsonNode;
using fr::LimitSource;
using fr::MissionRun;
using fr::TimedFetch;
using fr::TimedOutcome;

constexpr std::string_view kContract = "11111111-aaaa-bbbb-cccc-000000000001";
const std::string kParis = "assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity";
const std::string kParisCapitals = "assembly:/_PRO/Scenes/Missions/Paris/scene_peacock_mild_craps.entity";
const std::string kParisShowdown = "assembly:/_pro/scenes/missions/paris/scene_peacock_hot_craps.entity";
const std::string kMiami = "assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity";

const fr::TimedObjective& Disguises() {
    return *fr::FindTimedObjective("d8d6bce8-1e48-4378-a0d0-4b276e5c7163");
}

const fr::TimedObjective& TimeTrial() {
    return *fr::FindTimedObjective("4d153527-7d08-438a-ad1e-e304ebd0720b");
}

JsonNode Obj(std::string_view key, JsonNode value) {
    JsonNode node;
    node.Add(key, std::move(value));
    return node;
}

JsonNode Machine(JsonNode context, JsonNode states) {
    JsonNode definition = Obj("Context", std::move(context));
    definition.Add("States", std::move(states));
    JsonNode node = Obj("Type", JsonNode::Of("statemachine"));
    node.Add("Definition", std::move(definition));
    return node;
}

JsonNode Timer(JsonNode after) {
    JsonNode timer = Obj("Condition", Obj("$after", std::move(after)));
    timer.Add("Transition", JsonNode::Of("Failure"));
    return timer;
}

JsonNode Reset() {
    return Machine(JsonNode {}, Obj("Active", Obj("$timer", Timer(JsonNode::Of(150.0)))));
}

JsonNode Trial() {
    const JsonNode args = JsonNode::Array({JsonNode::Of("Delay"), JsonNode::Of("$Value"), JsonNode::Of("Delay")});
    JsonNode states =
        Obj("Start", Obj("NumberOfTargets", JsonNode::Array({Obj("Actions", Obj("$mul", args)),
                                                             Obj("Transition", JsonNode::Of("Timer_Start"))})));
    states.Add("Timer_Start", Obj("$timer", Timer(JsonNode::Of("$.Delay"))));
    return Machine(Obj("Delay", JsonNode::Of(120.0)), std::move(states));
}

TimedFetch Fetch(std::vector<MissionRun> history = {}) {
    TimedFetch fetch;
    fetch.contractId = kContract;
    fetch.history = std::move(history);
    return fetch;
}

TimedOutcome TrialFor(const TimedFetch& fetch, std::string_view scene) {
    return fr::OutcomeFor(TimeTrial(), std::vector<JsonNode> {Trial()}, fetch, fr::FindFreelancerMap(scene));
}

// Shows what it was keyed on.
int LengthRoll(int32_t seed, std::string_view mission, int objective, int amount) {
    return seed + static_cast<int>(mission.size()) + objective - amount;
}

} // namespace

TEST_CASE("timed fetch: the contract's map is the one its scene paths name") {
    const auto map = [](const std::vector<std::string>& paths) {
        const fr::FreelancerMap* const found = fr::MapOfContract(paths);
        return found ? std::string(found->name) : std::string();
    };
    CHECK(map({kParisCapitals}) == "Paris mild");
    CHECK(map({"assembly:/another.entity", kParis, kParisCapitals}) == "Paris mild");
    CHECK(map({}).empty());
    CHECK(map({"assembly:/another.entity"}).empty());
    CHECK(map({kParis, kMiami}).empty());
}

TEST_CASE("timed fetch: a restart keeps the seed it first had, until another contract is fetched") {
    fr::FetchedSeed seed;
    CHECK(seed.For("aa-1", 7) == 7);
    CHECK(seed.For("AA-1", 8) == 7);
    CHECK(seed.For("bb-2", 8) == 8);
    CHECK(seed.For("aa-1", 9) == 9);

    // Not known at first: the restart has no change either.
    CHECK_FALSE(seed.For("cc-3", std::nullopt));
    CHECK_FALSE(seed.For("cc-3", 11));
}

TEST_CASE("timed fetch: the pace comes from the map's wins") {
    const TimedFetch fetch = Fetch({{kParis, 1000, {500}}, {kMiami, 9000, {9000}}});
    const TimedOutcome paris = TrialFor(fetch, kParis);
    REQUIRE(paris.limits.size() >= 2);
    CHECK(paris.limits[1].source == LimitSource::Pace);
    CHECK(paris.limits[1].seconds == 135); // 90% of 100 s + 50 s
    CHECK(TrialFor(Fetch(), kParis).limits[1].source == LimitSource::SetTimeNoWins);
    CHECK(TrialFor(fetch, kParisShowdown).limits[1].source == LimitSource::SetTimeShowdown);
}

TEST_CASE("timed fetch: without a map or a usable history, the set times, and no promise about a first win") {
    const TimedOutcome noMap = TrialFor(Fetch({{kParis, 1000, {500}}}), "");
    CHECK(noMap.limits[1].source == LimitSource::SetTime);
    CHECK(noMap.limits[1].seconds == 360);

    TimedFetch unread = Fetch();
    unread.history.reset();
    CHECK(TrialFor(unread, kParis).limits[1].source == LimitSource::SetTime);
    CHECK(TrialFor(unread, kParisShowdown).limits[1].source == LimitSource::SetTimeShowdown);
}

TEST_CASE("timed fetch: the random change goes by the map's scene, or the contract's id without one") {
    TimedFetch fetch = Fetch();
    fetch.change = fr::TimedChange {100, 5, &LengthRoll};
    CHECK(TrialFor(fetch, kParisCapitals).limits[0].roll == 5 + static_cast<int>(kParis.size()) + 119 - 100);
    CHECK(TrialFor(fetch, "").limits[0].roll == 5 + static_cast<int>(kContract.size()) + 119 - 100);

    fetch.change->seed.reset();
    CHECK_FALSE(TrialFor(fetch, kParis).limits[0].roll);
    fetch.change = fr::TimedChange {0, 5, &LengthRoll};
    CHECK_FALSE(TrialFor(fetch, kParis).limits[0].roll);
}

TEST_CASE("timed fetch: the Randomizer's roll moves every limit of a mission by one amount") {
    TimedFetch fetch = Fetch();
    const TimedOutcome plain = TrialFor(fetch, kParis);
    fetch.change = fr::TimedChange {30, 1234, &fr::RollTimedOffset};
    const TimedOutcome changed = TrialFor(fetch, kParis);
    const int roll = fr::RollTimedOffset(1234, kParis, 119, 30);
    REQUIRE(changed.limits.size() == plain.limits.size());

    for (size_t i = 0; i < plain.limits.size(); ++i)
        CHECK(changed.limits[i].seconds == plain.limits[i].seconds + roll);
}

TEST_CASE("timed fetch: an objective held twice is changed in both places or in neither") {
    const std::vector<JsonNode> both {Reset(), Reset()};
    const TimedOutcome changed = fr::OutcomeFor(Disguises(), both, Fetch(), nullptr);
    REQUIRE(changed.plans.size() == 2);
    CHECK(changed.problem.empty());

    for (size_t i = 0; i < both.size(); ++i) {
        JsonNode node = both[i];
        CHECK(fr::ApplyEdits(node, changed.plans[i].edits));
        CHECK(node != both[i]);
    }

    const TimedOutcome kept = fr::OutcomeFor(Disguises(), std::vector<JsonNode> {Reset(), Trial()}, Fetch(), nullptr);
    CHECK(kept.plans.empty());
    CHECK(kept.limits.empty());
    CHECK_FALSE(kept.problem.empty());
}

TEST_CASE("timed fetch: the log lines") {
    TimedFetch fetch = Fetch({{kParis, 1000, {}}});
    fetch.change = fr::TimedChange {30, 1, [](int32_t, std::string_view, int, int) { return -12; }};
    CHECK(fr::OutcomeText(fr::OutcomeFor(Disguises(), std::vector<JsonNode> {Reset()}, fetch, nullptr)) ==
          "117 Get Disguises: 3:48 (set time, random -0:12)");

    const std::string trial = fr::OutcomeText(TrialFor(fetch, kParis));
    CHECK(trial.starts_with("119 Time Trial, 1 to 8 targets: 1:18, 3:06, "));
    CHECK(trial.ends_with("(90% of the usual time, the time per target standing in for the gaps, random -0:12)"));

    const TimedOutcome kept = fr::OutcomeFor(Disguises(), std::vector<JsonNode> {JsonNode {}}, fetch, nullptr);
    CHECK(fr::OutcomeText(kept) == "117 Get Disguises: keeps the game's own limit: " + kept.problem);

    CHECK(fr::RunText({kParis, 654, {301, 0}}) == "Paris mild, targets: 3, first death at 1:05, then after 0:30, 0:00");
    CHECK(fr::RunText({kParis, 654, {}}) == "Paris mild, targets: 1, first death at 1:05");
}

TEST_CASE("timed fetch: the status is the mission's own objective's") {
    const std::vector<TimedOutcome> outcomes {
        fr::OutcomeFor(Disguises(), std::vector<JsonNode> {Reset()}, Fetch(), nullptr), TrialFor(Fetch(), "")};
    CHECK(fr::OutcomeStatus(outcomes, 117, 2) == fr::TimedStatusText(Disguises(), outcomes[0].limits, 2));
    CHECK(fr::OutcomeStatus(outcomes, 119, 2) == fr::TimedStatusText(TimeTrial(), outcomes[1].limits, 2));
    CHECK(fr::OutcomeStatus(outcomes, 118, 2).empty()); // timed, but not in this contract
    CHECK(fr::OutcomeStatus(outcomes, 101, 2).empty());
    CHECK(fr::OutcomeStatus(outcomes, std::nullopt, 2).empty());
}

TEST_CASE("timed fetch: when the contract couldn't be searched, the status says the limit is the game's own") {
    const std::vector<TimedOutcome> outcomes = fr::UnreadOutcomes("too big");

    for (const int number : {117, 118, 119, 120, 126}) {
        CAPTURE(number);
        CHECK(fr::OutcomeStatus(outcomes, number, 2).find("the game's own for ") != std::string::npos);
    }

    CHECK(fr::OutcomeStatus(outcomes, 119, std::nullopt) == fr::TimedStatusText(TimeTrial(), {}, std::nullopt));
    CHECK(fr::OutcomeStatus(outcomes, 101, 2).empty()); // not a timed one
    CHECK(fr::OutcomeText(outcomes.front()).ends_with(": keeps the game's own limit: too big"));
}

TEST_CASE("timed fetch: every event the run timer uses passes the filter") {
    const auto event = [](std::string_view name, std::string_view value) {
        return std::pair(std::string(name), R"({"Timestamp":60.000000,"Name":")" + std::string(name) +
                                                R"(","ContractId":")" + std::string(kContract) + R"(","Value":)" +
                                                std::string(value) + "}");
    };
    const auto kill = event("Kill", R"({"RepositoryId":"a","IsTarget":true})");
    const std::vector<std::pair<std::string, std::string>> win {
        event("NumberOfTargets", "1"), kill, event("NoTargetsLeft", "\"\""), event("EvergreenExitTriggered", "\"\""),
        event("CpdSet", R"({"CPDGameflowIndex":13.000000})")};

    // Whether a mission with this event in the middle of it ends in a saved run, sending only what passes.
    const auto saved = [&](const std::optional<std::pair<std::string, std::string>>& between) {
        fr::RunTimer timer;
        timer.Fetched(kContract);
        std::optional<fr::RunResult> result;
        const auto send = [&](const std::pair<std::string, std::string>& sent) {
            if (fr::IsRunEvent(sent.first)) {
                if (auto last = timer.OnEvent(sent.second, kParis))
                    result = std::move(last);
            }
        };

        for (size_t i = 0; i < win.size(); ++i) {
            send(win[i]);

            if (i == 1 && between)
                send(*between);
        }

        return result && result->run;
    };
    CHECK(saved(std::nullopt));
    CHECK_FALSE(saved(event("ContractStart", "{}")));
    CHECK_FALSE(saved(event("ContractFailed", "{}")));
    CHECK(saved(event("ItemPickedUp", "{}")));
    CHECK_FALSE(fr::IsRunEvent("ItemPickedUp"));
}
