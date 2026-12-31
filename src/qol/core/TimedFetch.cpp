#include "TimedFetch.h"

#include "SettingsTable.h" // FormatClock
#include "TextNoCase.h"

#include <cmath>
#include <cstdlib>
#include <utility>

namespace fr {

namespace {

constexpr int kGameResetLimit = 150; // s, the same for every reset objective

std::string SecondsText(int tenths) {
    return FormatClock(static_cast<int>(std::lround(tenths / 10.0)));
}

std::string SourceName(const TimedObjective& objective, const TimedLimit& limit) {
    const std::string percent =
        std::to_string(limit.percent) + (objective.perTarget ? "% of the usual time" : "% of the usual longest wait");

    switch (limit.source) {
        case LimitSource::SetTime: break;
        case LimitSource::SetTimeNoWins: return "set time, no win with this objective on this map yet";
        case LimitSource::SetTimeShowdown: return "set time, a showdown";
        case LimitSource::Pace: return percent;
        case LimitSource::PaceAndSetGap: return percent + ", the time per target standing in for the gaps";
    }

    return "set time";
}

} // namespace

std::optional<int32_t> FetchedSeed::For(std::string_view contractId, std::optional<int32_t> known) {
    if (m_ContractId.empty() || !EqualsNoCase(m_ContractId, contractId)) {
        m_ContractId = contractId;
        m_Seed = known;
    }

    return m_Seed;
}

const FreelancerMap* MapOfContract(std::span<const std::string> scenePaths) {
    const FreelancerMap* found = nullptr;

    for (const std::string& path : scenePaths) {
        const FreelancerMap* const map = FindFreelancerMap(path);

        if (map && found && map != found)
            return nullptr;

        if (map)
            found = map;
    }

    return found;
}

void TimedOutcome::Keep(std::string why) {
    limits.clear();
    plans.clear();
    problem = std::move(why);
}

TimedOutcome OutcomeFor(const TimedObjective& objective, std::span<const JsonNode> places, const TimedFetch& fetch,
                        const FreelancerMap* map) {
    MapPace pace;

    if (map) {
        pace = PaceFor(fetch.history ? std::span<const MissionRun>(*fetch.history) : std::span<const MissionRun>(),
                       map->scene, objective.number);

        // Not "no wins yet": there may be some in the file.
        if (!fetch.history && pace.source == PaceSource::NoWins)
            pace = {};
    }

    std::optional<int> roll;

    if (fetch.change && fetch.change->roll && fetch.change->seed && fetch.change->amount > 0)
        roll = fetch.change->roll(*fetch.change->seed, map ? map->scene : std::string_view(fetch.contractId),
                                  objective.number, fetch.change->amount);

    TimedOutcome outcome;
    outcome.objective = &objective;
    outcome.limits = LimitsFor(objective, fetch.settings, pace, roll);

    for (const JsonNode& place : places) {
        TimedPlan plan = PlanTimedRewrite(objective, place, outcome.limits);

        if (plan.edits.empty()) {
            outcome.Keep(std::move(plan.problem));
            break;
        }

        outcome.plans.push_back(std::move(plan));
    }

    return outcome;
}

std::vector<TimedOutcome> UnreadOutcomes(std::string_view why) {
    std::vector<TimedOutcome> outcomes;

    for (const TimedObjective& objective : TimedObjectiveList()) {
        TimedOutcome& outcome = outcomes.emplace_back();
        outcome.objective = &objective;
        outcome.Keep(std::string(why));
    }

    return outcomes;
}

std::string OutcomeText(const TimedOutcome& outcome) {
    std::string text = std::to_string(outcome.objective->number) + " " + std::string(outcome.objective->name);

    if (outcome.limits.empty())
        return text + ": keeps the game's own limit: " + outcome.problem;

    if (outcome.objective->perTarget)
        text += ", 1 to " + std::to_string(outcome.limits.size()) + " targets";

    for (size_t i = 0; i < outcome.limits.size(); ++i)
        text += (i == 0 ? ": " : ", ") + FormatClock(outcome.limits[i].seconds);

    // The last count's: with one target there is no gap for the time per target to stand in for.
    const TimedLimit& last = outcome.limits.back();
    text += " (" + SourceName(*outcome.objective, last);

    if (last.roll)
        text += std::string(", random ") + (*last.roll < 0 ? '-' : '+') + FormatClock(std::abs(*last.roll));

    return text + ")";
}

std::string RunText(const MissionRun& run) {
    const FreelancerMap* const map = FindFreelancerMap(run.map);
    const TimedObjective* const objective = TimedObjectiveByNumber(run.objective);
    const bool trial = objective && objective->perTarget;
    std::string text = map ? std::string(map->name) : run.map;
    text += ", " + (objective ? std::string(objective->name) : "objective " + std::to_string(run.objective));

    if (trial)
        text += ", targets: " + std::to_string(run.times.size());

    for (size_t i = 0; i < run.times.size(); ++i) {
        if (i == 0)
            text += trial ? ", first death at " : ", waits: ";
        else
            text += trial && i == 1 ? ", then after " : ", ";

        text += SecondsText(run.times[i]);
    }

    return text;
}

int CountdownSeconds(std::span<const TimedOutcome> outcomes, int objective) {
    for (const TimedOutcome& outcome : outcomes) {
        if (outcome.objective->number == objective && !outcome.limits.empty())
            return outcome.limits.front().seconds;
    }

    return kGameResetLimit;
}

std::string OutcomeStatus(std::span<const TimedOutcome> outcomes, std::optional<int32_t> liveObjective,
                          std::optional<int> targets) {
    for (const TimedOutcome& outcome : outcomes) {
        if (liveObjective == outcome.objective->number)
            return TimedStatusText(*outcome.objective, outcome.limits, targets);
    }

    return {};
}

} // namespace fr
