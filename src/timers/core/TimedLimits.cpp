#include "TimedLimits.h"

#include "SettingsTable.h" // FormatClock
#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace fr {

namespace {

using Kind = JsonNode::Kind;

constexpr std::array<TimedObjective, 5> kObjectives {{
    {"d8d6bce8-1e48-4378-a0d0-4b276e5c7163", 117, false, "Get Disguises", "Activate_Timed_Disguising"},
    {"2f5e14ee-4414-4468-98bb-26bd29797599", 118, false, "Hide and Seek", "Activate_Timed_Hiding"},
    {"4d153527-7d08-438a-ad1e-e304ebd0720b", 119, true, "Time Trial", "Activate_Timed_NumberOfTargets"},
    {"5bab5de3-0139-4dfd-af73-1457c1c07da8", 120, false, "Silent Takedown", "Activate_Timed_SilientTakedown"},
    {"c79732d4-58a5-4b60-9fe9-633dee59fb15", 126, false, "Timed - Pacify Suspects - Silent",
     "Activate_Hot_Timed_Pacifying_Suspect"},
}};

constexpr int kMostSetTime = 600; // s

// A walk down from one node that remembers its path; At() is null once a step was missing.
class Step {
public:
    explicit Step(const JsonNode& node) : m_Node(&node) {}

    Step Key(std::string_view key) const {
        if (!m_Node || m_Node->kind != Kind::Object)
            return Missing();

        const auto it = std::find(m_Node->keys.begin(), m_Node->keys.end(), key);
        return it == m_Node->keys.end() ? Missing() : Index(static_cast<size_t>(it - m_Node->keys.begin()));
    }

    Step Index(size_t index) const {
        if (!m_Node || index >= m_Node->items.size())
            return Missing();

        Step next = *this;
        next.m_Node = &m_Node->items[index];
        next.m_Path.push_back(index);
        return next;
    }

    Step Missing() const {
        Step next = *this;
        next.m_Node = nullptr;
        return next;
    }

    const JsonNode* At() const { return m_Node; }
    const JsonPath& Path() const { return m_Path; }
    bool IsNumberAboveZero() const { return m_Node && m_Node->kind == Kind::Number && m_Node->number > 0.0; }
    bool IsText(std::string_view text) const { return m_Node && m_Node->kind == Kind::String && m_Node->text == text; }
    bool HasSize(Kind kind, size_t size) const {
        return m_Node && m_Node->kind == kind && m_Node->items.size() == size;
    }

private:
    const JsonNode* m_Node;
    JsonPath m_Path;
};

// The state's $timer condition's $after, when the timer is that condition and a move to Failure.
Step TimerAfter(const Step& states, std::string_view state) {
    const Step timer = states.Key(state).Key("$timer");
    const Step condition = timer.Key("Condition");
    const bool expected = timer.HasSize(Kind::Object, 2) && timer.Key("Transition").IsText("Failure") &&
                          condition.HasSize(Kind::Object, 1);
    return expected ? condition.Key("$after") : states.Missing();
}

// {"Condition": {"$eq": ["$Value", targets]}, "Actions": {"$set": ["Delay", seconds]}}
JsonNode TableEntry(int targets, int seconds) {
    JsonNode condition;
    condition.Add("$eq", JsonNode::Array({JsonNode::Of("$Value"), JsonNode::Of(static_cast<double>(targets))}));
    JsonNode actions;
    actions.Add("$set", JsonNode::Array({JsonNode::Of("Delay"), JsonNode::Of(static_cast<double>(seconds))}));
    JsonNode entry;
    entry.Add("Condition", std::move(condition));
    entry.Add("Actions", std::move(actions));
    return entry;
}

// The game's rule multiplies Context.Delay by the target count, then starts the timer. The table sets Delay for the
// matching count instead. When none matches, the timer still starts, with Delay as Context has it, so that becomes the
// last count's limit.
TimedPlan PlanTrial(const Step& definition, std::span<const TimedLimit> limits) {
    const Step states = definition.Key("States");
    const Step delay = definition.Key("Context").Key("Delay");
    const Step handler = states.Key("Start").Key("NumberOfTargets");
    const Step mul = handler.Index(0).Key("Actions").Key("$mul");

    if (!delay.IsNumberAboveZero())
        return {{}, "Context.Delay is not a number above 0"};

    if (!TimerAfter(states, "Timer_Start").IsText("$.Delay"))
        return {{}, "Timer_Start's $timer is not \"$after $.Delay, then Failure\""};

    if (!handler.HasSize(Kind::Array, 2) || !handler.Index(0).HasSize(Kind::Object, 1) ||
        !handler.Index(0).Key("Actions").HasSize(Kind::Object, 1) || !mul.HasSize(Kind::Array, 3) ||
        !mul.Index(0).IsText("Delay") || !mul.Index(1).IsText("$Value") || !mul.Index(2).IsText("Delay") ||
        !handler.Index(1).HasSize(Kind::Object, 1) || !handler.Index(1).Key("Transition").IsText("Timer_Start"))
        return {{}, "Start.NumberOfTargets is not \"$mul Delay, then Timer_Start\""};

    // No targets, as the safehouse sends when the objective is taken there: 0, as the game's own rule gives.
    JsonNode table = JsonNode::Array({TableEntry(0, 0)});

    for (size_t i = 0; i < limits.size(); ++i)
        table.items.push_back(TableEntry(static_cast<int>(i) + 1, limits[i].seconds));

    table.items.push_back(*handler.Index(1).At());
    return {{{handler.Path(), std::move(table), delay.Path()},
             {delay.Path(), JsonNode::Of(static_cast<double>(limits.back().seconds)), delay.Path()}},
            {}};
}

TimedPlan PlanReset(const Step& definition, const TimedLimit& limit) {
    const Step after = TimerAfter(definition.Key("States"), "Active");

    if (!after.IsNumberAboveZero())
        return {{}, "Active's $timer is not \"$after a number above 0, then Failure\""};

    return {{{after.Path(), JsonNode::Of(static_cast<double>(limit.seconds)), after.Path()}}, {}};
}

int ResetSeconds(const TimedObjective& objective, const TimedSettings& settings) {
    switch (objective.number) {
        case 117: return settings.getDisguises;
        case 118: return settings.hideAndSeek;
        case 120: return settings.silentTakedown;
        default: return settings.pacifySuspects;
    }
}

// The objective's limit before the random change. targets: Time Trial only.
TimedLimit LimitBefore(const TimedObjective& objective, const TimedSettings& settings, const MapPace& pace,
                       int targets) {
    TimedLimit limit;
    limit.before = objective.perTarget ? settings.trialBase + targets * settings.trialPerTarget
                                       : ResetSeconds(objective, settings);

    if (!settings.pace)
        return limit;

    switch (pace.source) {
        case PaceSource::Unavailable: return limit;
        case PaceSource::Showdown: limit.source = LimitSource::SetTimeShowdown; return limit;
        case PaceSource::NoWins: limit.source = LimitSource::SetTimeNoWins; return limit;
        case PaceSource::Wins: break;
    }

    const double usual = objective.perTarget ? UsualSeconds(pace, targets, settings.trialPerTarget) : pace.first;
    limit.source = objective.perTarget && targets > 1 && !pace.gap ? LimitSource::PaceAndSetGap : LimitSource::Pace;
    limit.before = static_cast<int>(std::lround(usual * settings.pacePercent / 100.0));
    limit.usual = static_cast<int>(std::lround(usual));
    limit.percent = settings.pacePercent;
    return limit;
}

TimedLimit WithRoll(TimedLimit limit, std::optional<int> roll) {
    const int seconds = limit.before + roll.value_or(0);
    limit.roll = roll;
    limit.floored = seconds < kLeastLimit;
    limit.seconds = std::max(seconds, kLeastLimit);
    return limit;
}

// What the limit comes from: the text in the Status line's brackets.
std::string SourceText(const TimedObjective& objective, const TimedLimit& limit) {
    std::string text;

    if (limit.source == LimitSource::Pace || limit.source == LimitSource::PaceAndSetGap) {
        const bool setGap = limit.source == LimitSource::PaceAndSetGap;
        const char* const whose = setGap ? "" : objective.perTarget ? "your usual " : "your usual longest wait ";
        text = std::to_string(limit.percent) + "% of " + whose + FormatClock(limit.usual) +
               (setGap ? ", from your past wins and the time per target," : "") + " is " + FormatClock(limit.before);
    }
    else {
        text = "set time " + FormatClock(limit.before);
    }

    if (limit.roll)
        text += std::string(", random ") + (*limit.roll < 0 ? '-' : '+') + FormatClock(std::abs(*limit.roll));

    if (limit.floored)
        text += ", never below " + FormatClock(kLeastLimit);

    return text;
}

} // namespace

JsonNode JsonNode::Of(double value) {
    JsonNode node;
    node.kind = Kind::Number;
    node.number = value;
    return node;
}

JsonNode JsonNode::Of(std::string_view value) {
    JsonNode node;
    node.kind = Kind::String;
    node.text = value;
    return node;
}

JsonNode JsonNode::Array(std::vector<JsonNode> items) {
    JsonNode node;
    node.kind = Kind::Array;
    node.items = std::move(items);
    return node;
}

JsonNode& JsonNode::Add(std::string_view key, JsonNode value) {
    kind = Kind::Object;
    keys.emplace_back(key);
    items.push_back(std::move(value));
    return *this;
}

bool ApplyEdits(JsonNode& node, const std::vector<JsonEdit>& edits) {
    for (const JsonEdit& edit : edits) {
        JsonNode* at = &node;

        for (const size_t index : edit.path) {
            if (index >= at->items.size())
                return false;

            at = &at->items[index];
        }

        *at = edit.value;
    }

    return true;
}

std::span<const TimedObjective> TimedObjectiveList() {
    return kObjectives;
}

const TimedObjective* FindTimedObjective(std::string_view id) {
    for (const TimedObjective& objective : kObjectives) {
        if (EqualsNoCase(id, objective.id))
            return &objective;
    }

    return nullptr;
}

const TimedObjective* TimedObjectiveByNumber(int number) {
    for (const TimedObjective& objective : kObjectives) {
        if (objective.number == number)
            return &objective;
    }

    return nullptr;
}

TimedSettings ClampTimedSettings(TimedSettings settings) {
    settings.trialBase = std::clamp(settings.trialBase, 0, kMostSetTime);
    settings.trialPerTarget = std::clamp(settings.trialPerTarget, 0, kMostSetTime);
    settings.pacePercent = std::clamp(settings.pacePercent, 50, 150);

    if (settings.trialBase == 0 && settings.trialPerTarget == 0)
        settings.trialPerTarget = kLeastLimit;

    for (int* const reset :
         {&settings.getDisguises, &settings.hideAndSeek, &settings.silentTakedown, &settings.pacifySuspects})
        *reset = std::clamp(*reset, kLeastLimit, kMostSetTime);

    return settings;
}

std::vector<TimedLimit> LimitsFor(const TimedObjective& objective, const TimedSettings& settings, const MapPace& pace,
                                  std::optional<int> roll) {
    std::vector<TimedLimit> limits;
    const int count = objective.perTarget ? kTrialMaxTargets : 1;

    for (int targets = 1; targets <= count; ++targets)
        limits.push_back(WithRoll(LimitBefore(objective, settings, pace, targets), roll));

    return limits;
}

std::string SetTimesText(TimedSettings settings, int random) {
    constexpr size_t kShown = 4;
    const auto trial = std::find_if(kObjectives.begin(), kObjectives.end(),
                                    [](const TimedObjective& objective) { return objective.perTarget; });
    settings.pace = false;
    const std::vector<TimedLimit> limits = LimitsFor(*trial, settings, {}, std::nullopt);
    std::string text = "Set times for 1 to " + std::to_string(kShown) + " targets: ";

    for (size_t i = 0; i < kShown; ++i)
        text += (i == 0 ? "" : ", ") + FormatClock(limits[i].seconds);

    if (random > 0) {
        text += ", each up to " + FormatClock(random) + " longer or shorter";

        // The first is the lowest: more targets never get less time.
        if (limits.front().seconds - random < kLeastLimit)
            text += ", never below " + FormatClock(kLeastLimit);
    }

    return text;
}

TimedPlan PlanTimedRewrite(const TimedObjective& objective, const JsonNode& node, std::span<const TimedLimit> limits) {
    const Step root(node);

    if (limits.empty())
        return {{}, "there is no limit for it"};

    if (!root.Key("Type").IsText("statemachine"))
        return {{}, "its Type is not statemachine"};

    const Step definition = root.Key("Definition");
    return objective.perTarget ? PlanTrial(definition, limits) : PlanReset(definition, limits.front());
}

std::string TimedStatusText(const TimedObjective& objective, std::span<const TimedLimit> limits,
                            std::optional<int> targets) {
    const std::string lead = objective.perTarget ? "Time limit: " : "Reset time: ";
    const std::string name(objective.name);

    if (limits.empty()) {
        return lead + "the game's own for " + name + ". The mod couldn't read the objective's rules; the log says why.";
    }

    if (objective.perTarget && (!targets || *targets < 1))
        return lead + name + "'s limit appears here once the game counts this mission's targets.";

    const size_t count = objective.perTarget ? static_cast<size_t>(*targets) : 1;
    const TimedLimit& limit = limits[std::min(count, limits.size()) - 1];
    std::string text = lead + FormatClock(limit.seconds) + " for " + name;

    if (objective.perTarget)
        text += ", " + std::to_string(count) + (count == 1 ? " target" : " targets");

    text += " (" + SourceText(objective, limit) + ")";

    if (limit.source == LimitSource::SetTimeNoWins)
        text += ". Win here with this objective, and your pace sets the limit next time.";
    else if (limit.source == LimitSource::SetTimeShowdown)
        text += ". In showdowns, " + name + " never uses your pace.";

    return text;
}

} // namespace fr
