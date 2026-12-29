#include "MissionTimes.h"

#include "FreelancerMaps.h"
#include "JsonScan.h"
#include "SceneKinds.h"
#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace fr {

namespace {

constexpr double kMissionWon = 13.0; // CPDGameflowIndex

bool IsTrueField(std::string_view json, std::string_view key) {
    const std::array<std::string_view, 1> parts {key};

    for (const JsonScalar& scalar : JsonScalarsWithKeyContaining(json, parts)) {
        if (scalar.key == key)
            return scalar.value == "true";
    }

    return false;
}

// 0 without values.
double Median(std::vector<int> values) {
    if (values.empty())
        return 0.0;

    std::sort(values.begin(), values.end());
    const size_t middle = values.size() / 2;
    return values.size() % 2 == 1 ? values[middle] : (values[middle - 1] + values[middle]) / 2.0;
}

} // namespace

bool IsRunEvent(std::string_view name) {
    static constexpr std::array<std::string_view, 7> kUsed {
        "ContractStart", "ContractFailed",         "NumberOfTargets", "Kill",
        "NoTargetsLeft", "EvergreenExitTriggered", "CpdSet",
    };
    return std::find(kUsed.begin(), kUsed.end(), name) != kUsed.end();
}

void RunTimer::Fetched(std::string_view contractId) {
    std::lock_guard lock(m_Mutex);
    m_ContractId = contractId;
    m_Run = {};
}

void RunTimer::ForgetRun() {
    std::lock_guard lock(m_Mutex);
    m_Run = {};
}

std::optional<int> RunTimer::Targets() const {
    std::lock_guard lock(m_Mutex);
    return m_Run.targets > 0 ? std::optional(m_Run.targets) : std::nullopt;
}

std::optional<RunResult> RunTimer::OnEvent(std::string_view json, std::string_view scene) {
    const std::string_view name = JsonEventName(json);

    if (!IsRunEvent(name))
        return std::nullopt;

    const std::optional<std::string_view> contract = JsonStringField(json, "ContractId");
    std::lock_guard lock(m_Mutex);

    if (!contract || contract->empty() || !EqualsNoCase(*contract, m_ContractId))
        return std::nullopt;

    if (name == "ContractStart" || name == "ContractFailed") {
        m_Run = {};
    }
    else if (name == "NumberOfTargets") {
        const double count = JsonNumberField(json, "Value").value_or(0.0);

        if (m_Run.targets == 0 && count >= 1.0 && count <= kMaxRunTargets)
            m_Run.targets = static_cast<int>(count);
    }
    else if (name == "Kill") {
        AddKill(m_Run, json);
    }
    else if (name == "NoTargetsLeft") {
        m_Run.noneLeft = true;
    }
    else if (name == "EvergreenExitTriggered") {
        m_Run.exited = true;
    }
    else if (m_Run.exited && !m_Run.over && JsonNumberField(json, "CPDGameflowIndex") == kMissionWon) {
        m_Run.over = true;
        return Finish(m_Run, scene);
    }

    return std::nullopt;
}

void RunTimer::AddKill(Run& run, std::string_view json) {
    // The first RepositoryId is the victim's.
    const std::optional<std::string_view> id = JsonStringField(json, "RepositoryId");
    const std::optional<double> at = JsonNumberField(json, "Timestamp");

    // A death that can't be timed is left out, so the count is short and the run isn't saved.
    if (!IsTrueField(json, "IsTarget") || !id || id->empty() || !at || *at < 0.0 || *at * 10.0 > kMaxRunTenths)
        return;

    const bool known = std::any_of(run.deaths.begin(), run.deaths.end(),
                                   [&](const Death& death) { return EqualsNoCase(death.id, *id); });

    if (!known)
        run.deaths.push_back({std::string(*id), static_cast<int>(std::lround(*at * 10.0))});
}

RunResult RunTimer::Finish(const Run& run, std::string_view scene) {
    if (IsShowdownScene(scene))
        return {{}, "it was a showdown"};

    const FreelancerMap* const map = FindFreelancerMap(scene);

    if (!map)
        return {{}, "its scene is not a known map"};

    if (run.targets == 0)
        return {{}, "the game never said how many targets there were"};

    if (run.deaths.size() != static_cast<size_t>(run.targets)) {
        return {{}, "timed kills: " + std::to_string(run.deaths.size()) + ", targets: " + std::to_string(run.targets)};
    }

    if (!run.noneLeft)
        return {{}, "the game did not report every target dead before the win"};

    std::vector<int> times;

    for (const Death& death : run.deaths)
        times.push_back(death.tenths);

    std::sort(times.begin(), times.end());
    MissionRun won;
    won.map = map->scene;
    won.first = times.front();

    for (size_t i = 1; i < times.size(); ++i)
        won.gaps.push_back(times[i] - times[i - 1]);

    return {std::move(won), {}};
}

MapPace PaceFor(std::span<const MissionRun> history, std::string_view scene) {
    if (IsShowdownScene(scene))
        return {PaceSource::Showdown, 0.0, {}};

    const FreelancerMap* const map = FindFreelancerMap(scene);

    if (!map)
        return {};

    std::vector<int> firsts;
    std::vector<int> gaps;

    for (const MissionRun& run : history) {
        if (run.map != map->scene)
            continue;

        firsts.push_back(run.first);
        gaps.insert(gaps.end(), run.gaps.begin(), run.gaps.end());
    }

    if (firsts.empty())
        return {PaceSource::NoWins, 0.0, {}};

    MapPace pace {PaceSource::Wins, Median(std::move(firsts)) / 10.0, {}};

    if (!gaps.empty())
        pace.gap = Median(std::move(gaps)) / 10.0;

    return pace;
}

double UsualSeconds(const MapPace& pace, int targets, int setGap) {
    return pace.first + (targets - 1) * pace.gap.value_or(setGap);
}

} // namespace fr
