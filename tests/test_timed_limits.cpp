#include "doctest.h"

#include "TimedLimits.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using fr::JsonNode;
using fr::LimitSource;
using fr::MapPace;
using fr::PaceSource;
using fr::TimedLimit;
using fr::TimedSettings;

JsonNode Obj(std::string_view key, JsonNode value) {
    JsonNode node;
    node.Add(key, std::move(value));
    return node;
}

JsonNode Timer(JsonNode after, std::string_view next = "Failure") {
    JsonNode timer = Obj("Condition", Obj("$after", std::move(after)));
    timer.Add("Transition", JsonNode::Of(next));
    return timer;
}

JsonNode Objective(JsonNode context, JsonNode states) {
    JsonNode definition = Obj("Context", std::move(context));
    definition.Add("States", std::move(states));
    JsonNode node = Obj("Type", JsonNode::Of("statemachine"));
    node.Add("Definition", std::move(definition));
    return node;
}

JsonNode Reset(JsonNode after) {
    return Objective(Obj("Seen", JsonNode::Array({})), Obj("Active", Obj("$timer", Timer(std::move(after)))));
}

JsonNode Trial(JsonNode handler, JsonNode timer = Timer(JsonNode::Of("$.Delay")), JsonNode delay = JsonNode::Of(7.0)) {
    JsonNode states = Obj("Start", Obj("NumberOfTargets", std::move(handler)));
    states.Add("Timer_Start", Obj("$timer", std::move(timer)));
    return Objective(Obj("Delay", std::move(delay)), std::move(states));
}

JsonNode Texts(std::initializer_list<std::string_view> texts) {
    JsonNode array = JsonNode::Array({});

    for (const std::string_view text : texts)
        array.items.push_back(JsonNode::Of(text));

    return array;
}

JsonNode Multiply(JsonNode args = Texts({"Delay", "$Value", "Delay"}), std::string_view next = "Timer_Start") {
    return JsonNode::Array({Obj("Actions", Obj("$mul", std::move(args))), Obj("Transition", JsonNode::Of(next))});
}

const JsonNode* Find(const JsonNode& node, std::string_view key) {
    const auto it = std::find(node.keys.begin(), node.keys.end(), key);
    return it == node.keys.end() ? nullptr : &node.items[static_cast<size_t>(it - node.keys.begin())];
}

const JsonNode& At(const JsonNode& node, std::initializer_list<std::string_view> keys) {
    const JsonNode* at = &node;

    for (const std::string_view key : keys) {
        at = Find(*at, key);
        REQUIRE(at);
    }

    return *at;
}

// What the game's state machine does with a NumberOfTargets event: each entry in turn, its actions when its condition
// holds or it has none. The timer's length once an entry moves to Timer_Start; empty if none does.
std::optional<double> PlayTrial(const JsonNode& objective, double targets) {
    double delay = At(objective, {"Definition", "Context", "Delay"}).number;

    for (const JsonNode& entry : At(objective, {"Definition", "States", "Start", "NumberOfTargets"}).items) {
        if (Find(entry, "Condition") && At(entry, {"Condition", "$eq"}).items[1].number != targets)
            continue;

        if (const JsonNode* const actions = Find(entry, "Actions")) {
            if (const JsonNode* const set = Find(*actions, "$set"))
                delay = set->items[1].number;
            else
                delay *= targets;
        }

        if (Find(entry, "Transition"))
            return delay;
    }

    return std::nullopt;
}

const fr::TimedObjective& Known(std::string_view id) {
    const fr::TimedObjective* const objective = fr::FindTimedObjective(id);
    REQUIRE(objective);
    return *objective;
}

const fr::TimedObjective& Disguises() {
    return Known("D8D6BCE8-1e48-4378-a0d0-4b276e5c7163");
}

const fr::TimedObjective& Suspects() {
    return Known("c79732d4-58a5-4b60-9fe9-633dee59fb15");
}

const fr::TimedObjective& TimeTrial() {
    return Known("4d153527-7d08-438a-ad1e-e304ebd0720b");
}

TimedSettings SetTimes(int base, int perTarget) {
    TimedSettings settings;
    settings.trialBase = base;
    settings.trialPerTarget = perTarget;
    settings.pace = false;
    return settings;
}

MapPace Pace(double first, std::optional<double> gap) {
    return {PaceSource::Wins, first, gap};
}

TimedLimit TrialLimit(const TimedSettings& settings, const MapPace& pace, int targets, std::optional<int> roll = {}) {
    const std::vector<TimedLimit> limits = fr::LimitsFor(TimeTrial(), settings, pace, roll);
    REQUIRE(static_cast<int>(limits.size()) >= targets);
    return limits[static_cast<size_t>(targets) - 1];
}

std::string TrialStatus(const TimedSettings& settings, const MapPace& pace, int targets, std::optional<int> roll = {}) {
    return fr::TimedStatusText(TimeTrial(), fr::LimitsFor(TimeTrial(), settings, pace, roll), targets);
}

} // namespace

TEST_CASE("timed limits: an objective is found by its id in any case, and an unknown id finds none") {
    CHECK(Disguises().number == 117);
    CHECK(TimeTrial().perTarget);
    CHECK_FALSE(fr::FindTimedObjective("4d153527-7d08-438a-ad1e-e304ebd0720c"));
    CHECK_FALSE(fr::FindTimedObjective(""));
}

TEST_CASE("timed limits: Time Trial's set time is the base plus the time for each target") {
    const TimedSettings settings = SetTimes(60, 45);
    CHECK(TrialLimit(settings, {}, 1).seconds == 105);
    CHECK(TrialLimit(settings, {}, 8).seconds == 420);
    CHECK(TrialLimit(settings, Pace(10.0, 10.0), 2).source == LimitSource::SetTime);
    CHECK(TrialLimit(settings, Pace(10.0, 10.0), 2).seconds == 150);
}

TEST_CASE("timed limits: each reset objective uses its own set time without the pace") {
    TimedSettings settings;
    settings.pace = false;
    settings.getDisguises = 30;
    settings.hideAndSeek = 45;
    settings.silentTakedown = 60;
    settings.pacifySuspects = 75;
    const auto seconds = [&](const fr::TimedObjective& objective) {
        const std::vector<TimedLimit> limits = fr::LimitsFor(objective, settings, Pace(500.0, 500.0), {});
        REQUIRE(limits.size() == 1);
        return limits.front().seconds;
    };
    CHECK(seconds(Disguises()) == 30);
    CHECK(seconds(Known("2f5e14ee-4414-4468-98bb-26bd29797599")) == 45);
    CHECK(seconds(Known("5bab5de3-0139-4dfd-af73-1457c1c07da8")) == 60);
    CHECK(seconds(Suspects()) == 75);
}

TEST_CASE(
    "timed limits: a reset objective's pace is the percent of its usual longest wait, with the change and floor") {
    TimedSettings settings;
    settings.pacePercent = 90;

    for (const fr::TimedObjective& objective : fr::TimedObjectiveList()) {
        if (objective.perTarget)
            continue;

        CAPTURE(objective.name);
        const auto limit = [&](const MapPace& pace, std::optional<int> roll) {
            const std::vector<TimedLimit> limits = fr::LimitsFor(objective, settings, pace, roll);
            REQUIRE(limits.size() == 1);
            return limits.front();
        };
        const TimedLimit paced = limit(Pace(180.0, {}), {});
        CHECK(paced.seconds == 162);
        CHECK(paced.source == LimitSource::Pace);
        CHECK(paced.usual == 180);
        CHECK(paced.percent == 90);
        CHECK(limit(Pace(180.0, {}), -12).seconds == 150);
        CHECK(limit(Pace(20.0, {}), -12).seconds == 15);
        CHECK(limit(Pace(20.0, {}), -12).floored);

        const int setTime = limit({}, {}).seconds;
        CHECK(limit({}, {}).source == LimitSource::SetTime);
        CHECK(limit({PaceSource::NoWins, 0.0, {}}, {}).seconds == setTime);
        CHECK(limit({PaceSource::NoWins, 0.0, {}}, {}).source == LimitSource::SetTimeNoWins);
        CHECK(limit({PaceSource::Showdown, 0.0, {}}, {}).source == LimitSource::SetTimeShowdown);
    }
}

TEST_CASE("timed limits: Time Trial's pace is the percent of the first time plus a gap for each further target") {
    TimedSettings settings;
    settings.pacePercent = 90;
    const MapPace pace = Pace(100.0, 50.0);
    CHECK(TrialLimit(settings, pace, 1).seconds == 90);
    CHECK(TrialLimit(settings, pace, 3).seconds == 180);
    CHECK(TrialLimit(settings, pace, 3).source == LimitSource::Pace);
    // 90% of 100.5 is 90.45, and of 101 is 90.9: rounded once, at the end.
    CHECK(TrialLimit(settings, Pace(100.5, {}), 1).seconds == 90);
    CHECK(TrialLimit(settings, Pace(101.0, {}), 1).seconds == 91);
}

TEST_CASE("timed limits: without a known gap the time per target stands in, for two targets or more") {
    TimedSettings settings;
    settings.trialPerTarget = 120;
    settings.pacePercent = 100;
    const MapPace pace = Pace(80.0, {});
    CHECK(TrialLimit(settings, pace, 1).source == LimitSource::Pace);
    CHECK(TrialLimit(settings, pace, 1).seconds == 80);
    CHECK(TrialLimit(settings, pace, 3).source == LimitSource::PaceAndSetGap);
    CHECK(TrialLimit(settings, pace, 3).seconds == 320);
    // Targets that always died together: a gap of 0 is a known gap.
    CHECK(TrialLimit(settings, Pace(80.0, 0.0), 3).seconds == 80);
}

TEST_CASE("timed limits: without a usable pace the set times are used, and say why") {
    TimedSettings settings = SetTimes(60, 60);
    settings.pace = true;
    CHECK(TrialLimit(settings, {PaceSource::NoWins, 0.0, {}}, 2).source == LimitSource::SetTimeNoWins);
    CHECK(TrialLimit(settings, {PaceSource::Showdown, 0.0, {}}, 2).source == LimitSource::SetTimeShowdown);
    CHECK(TrialLimit(settings, {PaceSource::Unavailable, 0.0, {}}, 2).source == LimitSource::SetTime);
    CHECK(TrialLimit(settings, {PaceSource::Showdown, 0.0, {}}, 2).seconds == 180);
}

TEST_CASE("timed limits: the random change moves every limit, but none below 0:15") {
    CHECK(TrialLimit(SetTimes(60, 60), {}, 1, 12).seconds == 132);
    CHECK(TrialLimit(TimedSettings {}, Pace(100.0, {}), 1, -20).seconds == 70);

    const TimedLimit atFloor = TrialLimit(SetTimes(0, 20), {}, 1, -5);
    CHECK(atFloor.seconds == 15);
    CHECK_FALSE(atFloor.floored);

    const TimedLimit below = TrialLimit(SetTimes(0, 20), {}, 1, -6);
    CHECK(below.seconds == 15);
    CHECK(below.floored);

    const TimedLimit fastPace = TrialLimit(TimedSettings {}, Pace(3.0, {}), 1);
    CHECK(fastPace.seconds == 15);
    CHECK(fastPace.floored);
}

TEST_CASE("timed limits: settings out of range become the nearest allowed") {
    TimedSettings settings;
    settings.trialBase = -1;
    settings.trialPerTarget = 100000;
    settings.pacePercent = 0;
    settings.getDisguises = 0;
    settings.hideAndSeek = 601;
    settings.silentTakedown = 77;
    settings = fr::ClampTimedSettings(settings);
    CHECK(settings.trialBase == 0);
    CHECK(settings.trialPerTarget == 600);
    CHECK(settings.pacePercent == 50);
    CHECK(settings.getDisguises == 15);
    CHECK(settings.hideAndSeek == 600);
    CHECK(settings.silentTakedown == 77);
}

TEST_CASE("timed limits: when both Time Trial times are 0, the time per target becomes 0:15") {
    CHECK(fr::ClampTimedSettings(SetTimes(0, 0)).trialPerTarget == 15);
    CHECK(fr::ClampTimedSettings(SetTimes(0, 0)).trialBase == 0);
    CHECK(fr::ClampTimedSettings(SetTimes(-30, -30)).trialPerTarget == 15);
    CHECK(fr::ClampTimedSettings(SetTimes(15, 0)).trialPerTarget == 0);
}

TEST_CASE("timed limits: a reset objective's countdown is replaced and nothing else") {
    JsonNode node = Reset(JsonNode::Of(9.0));
    const auto limits = fr::LimitsFor(Disguises(), {}, {}, 10);
    const fr::TimedPlan plan = fr::PlanTimedRewrite(Disguises(), node, limits);
    CHECK(plan.problem.empty());
    REQUIRE(fr::ApplyEdits(node, plan.edits));
    CHECK(node == Reset(JsonNode::Of(static_cast<double>(limits.front().seconds))));
}

TEST_CASE("timed limits: the game starts Time Trial at the target count's own limit") {
    JsonNode node = Trial(Multiply());
    REQUIRE(PlayTrial(node, 2) == 14.0);

    // A pace whose limits are not multiples of anything, so each count must have its own.
    const auto limits = fr::LimitsFor(TimeTrial(), {}, Pace(100.0, 37.0), -3);
    const fr::TimedPlan plan = fr::PlanTimedRewrite(TimeTrial(), node, limits);
    CHECK(plan.problem.empty());
    REQUIRE(fr::ApplyEdits(node, plan.edits));

    for (int targets = 1; targets <= 8; ++targets) {
        CAPTURE(targets);
        CHECK(PlayTrial(node, targets) == static_cast<double>(limits[static_cast<size_t>(targets) - 1].seconds));
    }

    // The safehouse counts no targets: no time, as with the game's own rule.
    CHECK(PlayTrial(node, 0) == 0.0);

    // More targets than the table has: the last limit, not the contract's own Delay.
    CHECK(PlayTrial(node, 9) == static_cast<double>(limits.back().seconds));
    CHECK(PlayTrial(node, 20) == static_cast<double>(limits.back().seconds));
}

TEST_CASE("timed limits: the edits name an existing number whose type theirs take") {
    for (const bool trial : {false, true}) {
        const JsonNode node = trial ? Trial(Multiply()) : Reset(JsonNode::Of(9.0));
        const fr::TimedObjective& objective = trial ? TimeTrial() : Disguises();
        const fr::TimedPlan plan = fr::PlanTimedRewrite(objective, node, fr::LimitsFor(objective, {}, {}, {}));
        REQUIRE_FALSE(plan.edits.empty());

        for (const fr::JsonEdit& edit : plan.edits) {
            const JsonNode* at = &node;

            for (const size_t index : edit.numberLike) {
                REQUIRE(index < at->items.size());
                at = &at->items[index];
            }

            CHECK(at->kind == JsonNode::Kind::Number);
        }
    }
}

TEST_CASE("timed limits: an unexpected shape is left alone, with a reason") {
    const auto refused = [](const fr::TimedObjective& objective, const JsonNode& node) {
        const fr::TimedPlan plan = fr::PlanTimedRewrite(objective, node, fr::LimitsFor(objective, {}, {}, {}));
        return plan.edits.empty() && !plan.problem.empty();
    };
    CHECK(refused(Disguises(), JsonNode {}));
    CHECK(refused(Disguises(), Reset(JsonNode::Of("$.Duration"))));
    CHECK(refused(Disguises(), Reset(JsonNode::Of(0.0))));
    CHECK(refused(Disguises(), Trial(Multiply())));
    CHECK(refused(TimeTrial(), Reset(JsonNode::Of(9.0))));
    CHECK(refused(TimeTrial(), Trial(JsonNode::Array({Obj("Transition", JsonNode::Of("Timer_Start"))}))));

    JsonNode extra = Multiply();
    extra.items.push_back(Obj("Transition", JsonNode::Of("Failure")));
    CHECK(refused(TimeTrial(), Trial(extra)));

    // The multiplication: each argument, and nothing besides it.
    CHECK(refused(TimeTrial(), Trial(Multiply(Texts({"Other", "$Value", "Delay"})))));
    CHECK(refused(TimeTrial(), Trial(Multiply(Texts({"Delay", "Other", "Delay"})))));
    CHECK(refused(TimeTrial(), Trial(Multiply(Texts({"Delay", "$Value", "Other"})))));
    CHECK(refused(TimeTrial(), Trial(Multiply(Texts({"Delay", "$Value", "Delay", "Delay"})))));

    JsonNode moreActions = Multiply();
    moreActions.items[0].items[0].Add("$inc", JsonNode::Of("Seen"));
    CHECK(refused(TimeTrial(), Trial(moreActions)));

    JsonNode conditional = Multiply();
    conditional.items[0].Add("Condition", JsonNode::Of("$.Seen"));
    CHECK(refused(TimeTrial(), Trial(conditional)));

    // The move to Timer_Start.
    CHECK(refused(TimeTrial(), Trial(Multiply(Texts({"Delay", "$Value", "Delay"}), "Success"))));

    JsonNode conditionalMove = Multiply();
    conditionalMove.items[1].Add("Condition", JsonNode::Of("$.Seen"));
    CHECK(refused(TimeTrial(), Trial(conditionalMove)));

    // The length and the timer that uses it.
    CHECK(refused(TimeTrial(), Trial(Multiply(), Timer(JsonNode::Of("$.Delay")), JsonNode::Of("$.Other"))));
    CHECK(refused(TimeTrial(), Trial(Multiply(), Timer(JsonNode::Of(7.0)))));
    CHECK(refused(TimeTrial(), Trial(Multiply(), Timer(JsonNode::Of("$.Delay"), "Success"))));

    JsonNode timerActions = Timer(JsonNode::Of("$.Delay"));
    timerActions.Add("Actions", Obj("$inc", JsonNode::Of("Seen")));
    CHECK(refused(TimeTrial(), Trial(Multiply(), timerActions)));

    JsonNode twoConditions = Timer(JsonNode::Of("$.Delay"));
    twoConditions.items[0].Add("$eq", Texts({"$.Seen", "$.Other"}));
    CHECK(refused(TimeTrial(), Trial(Multiply(), twoConditions)));

    JsonNode otherType = Trial(Multiply());
    otherType.items[0] = JsonNode::Of("custom");
    CHECK(refused(TimeTrial(), otherType));

    JsonNode rewritten = Trial(Multiply());
    const fr::TimedPlan plan = fr::PlanTimedRewrite(TimeTrial(), rewritten, fr::LimitsFor(TimeTrial(), {}, {}, {}));
    REQUIRE(fr::ApplyEdits(rewritten, plan.edits));
    CHECK(refused(TimeTrial(), rewritten));
}

TEST_CASE("timed limits: no limits, no edits") {
    const fr::TimedPlan plan = fr::PlanTimedRewrite(TimeTrial(), Trial(Multiply()), {});
    CHECK(plan.edits.empty());
    CHECK_FALSE(plan.problem.empty());
}

TEST_CASE("timed limits: an edit whose path leads nowhere is reported") {
    JsonNode node = Reset(JsonNode::Of(9.0));
    CHECK_FALSE(fr::ApplyEdits(node, {{{1, 9}, JsonNode::Of(1.0), {}}}));
    CHECK(node == Reset(JsonNode::Of(9.0)));
}

TEST_CASE("timed limits: the example line names the 0:15 floor only when the random change can reach below it") {
    CHECK(fr::SetTimesText(SetTimes(0, 30), 16) ==
          "Set times for 1 to 4 targets: 0:30, 1:00, 1:30, 2:00, each up to 0:16 longer or shorter, never below 0:15");
    CHECK(fr::SetTimesText(SetTimes(0, 30), 15) ==
          "Set times for 1 to 4 targets: 0:30, 1:00, 1:30, 2:00, each up to 0:15 longer or shorter");
}

TEST_CASE("timed status: Time Trial from the pace") {
    const TimedSettings settings;
    CHECK(TrialStatus(settings, Pace(130.0, 60.0), 2, 12) ==
          "Time limit: 3:03 for Time Trial, 2 targets (90% of your usual 3:10 is 2:51, random +0:12)");
    CHECK(TrialStatus(settings, Pace(152.0, {}), 2, 12) ==
          "Time limit: 4:17 for Time Trial, 2 targets (90% of 4:32, from your past wins and the time per target, is "
          "4:05, random +0:12)");
    CHECK(TrialStatus(settings, Pace(100.0, {}), 1) ==
          "Time limit: 1:30 for Time Trial, 1 target (90% of your usual 1:40 is 1:30)");
}

TEST_CASE("timed status: Time Trial from the set times") {
    TimedSettings settings = SetTimes(120, 120);
    CHECK(TrialStatus(settings, {}, 2, 12) ==
          "Time limit: 6:12 for Time Trial, 2 targets (set time 6:00, random +0:12)");
    CHECK(TrialStatus(settings, {}, 2, -12) ==
          "Time limit: 5:48 for Time Trial, 2 targets (set time 6:00, random -0:12)");
    CHECK(TrialStatus(settings, {}, 9) == "Time limit: 18:00 for Time Trial, 9 targets (set time 18:00)");

    settings.pace = true;
    CHECK(TrialStatus(settings, {PaceSource::NoWins, 0.0, {}}, 2) ==
          "Time limit: 6:00 for Time Trial, 2 targets (set time 6:00). Win here with this objective, and your "
          "pace sets the limit next time.");
    CHECK(TrialStatus(settings, {PaceSource::Showdown, 0.0, {}}, 1) ==
          "Time limit: 4:00 for Time Trial, 1 target (set time 4:00). In showdowns, Time Trial never uses "
          "your pace.");
}

TEST_CASE("timed status: a limit raised to 0:15 says so") {
    CHECK(TrialStatus(SetTimes(0, 30), {}, 1, -20) ==
          "Time limit: 0:15 for Time Trial, 1 target (set time 0:30, random -0:20, never below 0:15)");
}

TEST_CASE("timed status: a reset objective, by its name without the showdown") {
    CHECK(fr::TimedStatusText(Disguises(), fr::LimitsFor(Disguises(), {}, {}, 12), {}) ==
          "Reset time: 4:12 for Get Disguises (set time 4:00, random +0:12)");
    CHECK(fr::TimedStatusText(Suspects(), fr::LimitsFor(Suspects(), {}, {}, {}), {}) ==
          "Reset time: 4:30 for Timed - Pacify Suspects - Silent (set time 4:30)");
}

TEST_CASE("timed status: a reset objective says which pace or set time its limit comes from") {
    const auto status = [](const fr::TimedObjective& objective, const MapPace& pace, std::optional<int> roll = {}) {
        return fr::TimedStatusText(objective, fr::LimitsFor(objective, {}, pace, roll), {});
    };
    CHECK(status(Disguises(), Pace(180.0, {})) ==
          "Reset time: 2:42 for Get Disguises (90% of your usual longest wait 3:00 is 2:42)");
    CHECK(status(Disguises(), Pace(20.0, {}), -12) ==
          "Reset time: 0:15 for Get Disguises (90% of your usual longest wait 0:20 is 0:18, random -0:12, never below "
          "0:15)");
    CHECK(status(Suspects(), {PaceSource::NoWins, 0.0, {}}) ==
          "Reset time: 4:30 for Timed - Pacify Suspects - Silent (set time 4:30). Win here with this objective, and "
          "your pace "
          "sets the limit next time.");
    CHECK(status(Disguises(), {PaceSource::Showdown, 0.0, {}}) ==
          "Reset time: 4:00 for Get Disguises (set time 4:00). In showdowns, Get Disguises never uses your pace.");
}

TEST_CASE("timed status: the game's own limit, and a target count not sent yet") {
    CHECK(fr::TimedStatusText(TimeTrial(), {}, 2) ==
          "Time limit: the game's own for Time Trial. The mod couldn't read the objective's rules; the log says why.");

    const std::string early = fr::TimedStatusText(TimeTrial(), fr::LimitsFor(TimeTrial(), {}, {}, {}), {});
    CHECK(early == "Time limit: Time Trial's limit appears here once the game counts this mission's targets.");
}
