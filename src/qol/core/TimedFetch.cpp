#include "TimedFetch.h"

#include "SettingsTable.h" // FormatClock
#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace fr {

namespace {

std::string SecondsText(int tenths) {
    return FormatClock(static_cast<int>(std::lround(tenths / 10.0)));
}

std::string SourceName(const TimedLimit& limit) {
    const std::string percent = std::to_string(limit.percent) + "% of the usual time";

    switch (limit.source) {
        case LimitSource::SetTime: break;
        case LimitSource::SetTimeNoWins: return "set time, no win on this map yet";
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

void FetchedSeed::Forget() {
    m_ContractId.clear();
    m_Seed.reset();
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
                       map->scene);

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
    text += " (" + SourceName(last);

    if (last.roll)
        text += std::string(", random ") + (*last.roll < 0 ? '-' : '+') + FormatClock(std::abs(*last.roll));

    return text + ")";
}

std::string RunText(const MissionRun& run) {
    const FreelancerMap* const map = FindFreelancerMap(run.map);
    std::string text = map ? std::string(map->name) : run.map;
    text += ", targets: " + std::to_string(run.Targets()) + ", first death at " + SecondsText(run.first);

    for (size_t i = 0; i < run.gaps.size(); ++i)
        text += (i == 0 ? ", then after " : ", ") + SecondsText(run.gaps[i]);

    return text;
}

std::string OutcomeStatus(std::span<const TimedOutcome> outcomes, std::optional<int32_t> liveObjective,
                          std::optional<int> targets) {
    for (const TimedOutcome& outcome : outcomes) {
        if (liveObjective == outcome.objective->number)
            return TimedStatusText(*outcome.objective, outcome.limits, targets);
    }

    return {};
}

bool IsRunEvent(std::string_view name) {
    static constexpr std::array<std::string_view, 7> kUsed {
        "ContractStart", "ContractFailed",         "NumberOfTargets", "Kill",
        "NoTargetsLeft", "EvergreenExitTriggered", "CpdSet",
    };
    return std::find(kUsed.begin(), kUsed.end(), name) != kUsed.end();
}

} // namespace fr
