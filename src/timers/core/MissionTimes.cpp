#include "MissionTimes.h"

#include "FreelancerMaps.h"
#include "JsonScan.h"
#include "SceneKinds.h"
#include "TextNoCase.h"
#include "TimedLimits.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace fr {

namespace {

// CPDGameflowIndex
constexpr double kMissionWon = 13.0;
constexpr double kShowdownWon = 16.0;

// OptinPayoutObjective
constexpr int kGetDisguises = 117;
constexpr int kHideAndSeek = 118;
constexpr int kTimeTrial = 119;
constexpr int kSilentTakedown = 120;
constexpr int kPacifySuspects = 126;

// The most resets, disguises or suspects one run holds. More than any mission has, so past it the run is spoiled.
constexpr size_t kMaxNoted = 4096;

bool IsTrueField(std::string_view json, std::string_view key) {
    const std::array<std::string_view, 1> parts {key};

    for (const JsonScalar& scalar : JsonScalarsWithKeyContaining(json, parts)) {
        if (scalar.key == key)
            return scalar.value == "true";
    }

    return false;
}

// The event's time in tenths of a second; empty when it has none a run can use.
std::optional<int> EventTenths(std::string_view json) {
    const std::optional<double> at = JsonNumberField(json, "Timestamp");

    if (!at || *at < 0.0 || *at * 10.0 > kMaxRunTenths)
        return std::nullopt;

    return static_cast<int>(std::lround(*at * 10.0));
}

const TimedObjective* ActivatedBy(std::string_view name) {
    for (const TimedObjective& objective : TimedObjectiveList()) {
        if (objective.activateEvent == name)
            return &objective;
    }

    return nullptr;
}

bool IsHidingPlace(std::string_view setpiece) {
    return setpiece == "Enter_Closet" || setpiece == "Exit_Closet" || setpiece == "Enter_Crate" ||
           setpiece == "Exit_Crate";
}

// Whether the objective's wins in the scene are saved and used.
bool HasPaceIn(std::string_view scene, int objective) {
    return objective == kPacifySuspects || !IsShowdownScene(scene);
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
    static constexpr std::array<std::string_view, 12> kUsed {
        "ContractStart", "ContractFailed",         "NumberOfTargets", "Kill",      "NoTargetsLeft",
        "CpdSet",        "EvergreenExitTriggered", "Disguise",        "setpieces", "Unnoticed_Pacified",
        "Pacify",        "AddSuspectGlow",
    };
    return std::find(kUsed.begin(), kUsed.end(), name) != kUsed.end() || ActivatedBy(name);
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

std::optional<int> RunTimer::Objective() const {
    std::lock_guard lock(m_Mutex);
    return m_Run.objective != 0 ? std::optional(m_Run.objective) : std::nullopt;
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
    else if (const TimedObjective* const activated = ActivatedBy(name)) {
        // The safehouse sends one too, when the objective is taken there.
        if (m_Run.objective == 0 && !IsTrueField(json, "SafehouseDummy"))
            Activate(m_Run, activated->number, json);
    }
    else if (name == "AddSuspectGlow") {
        if (const std::optional<std::string_view> id = JsonStringField(json, "Event_ContactID"))
            AddId(m_Run, m_Run.suspects, *id);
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
    else if (name == "CpdSet" && m_Run.exited && !m_Run.over &&
             JsonNumberField(json, "CPDGameflowIndex") == (IsShowdownScene(scene) ? kShowdownWon : kMissionWon)) {
        m_Run.over = true;
        return Finish(m_Run, scene);
    }

    if (m_Run.objective != 0 && m_Run.objective != kTimeTrial && m_Run.spoiled.empty())
        AddWaitEvent(m_Run, name, json);

    return std::nullopt;
}

void RunTimer::AddKill(Run& run, std::string_view json) {
    // The first RepositoryId is the victim's.
    const std::optional<std::string_view> id = JsonStringField(json, "RepositoryId");
    const std::optional<int> at = EventTenths(json);

    // A death that can't be timed is left out, so the count is short and Time Trial's run isn't saved.
    if (!IsTrueField(json, "IsTarget") || !id || id->empty() || !at)
        return;

    const bool known = std::any_of(run.deaths.begin(), run.deaths.end(),
                                   [&](const Death& death) { return EqualsNoCase(death.id, *id); });

    if (!known)
        run.deaths.push_back({std::string(*id), *at});
}

void RunTimer::Activate(Run& run, int objective, std::string_view json) {
    run.objective = objective;

    if (const std::optional<int> at = EventTenths(json))
        run.start = *at;
    else
        run.spoiled = "the objective's start had no usable time";
}

// Adds the id unless it is there already; whether it was added.
bool RunTimer::AddId(Run& run, std::vector<std::string>& ids, std::string_view id) {
    if (id.empty() ||
        std::any_of(ids.begin(), ids.end(), [&](const std::string& known) { return EqualsNoCase(known, id); }))
        return false;

    if (ids.size() >= kMaxNoted) {
        run.spoiled = "there were too many disguises or suspects to keep";
        return false;
    }

    ids.emplace_back(id);
    return true;
}

// Whether the event puts the reset objective's countdown back, by the game's own rules. A field that can't be read makes
// it none. Remembers a new disguise as worn.
bool RunTimer::IsReset(Run& run, std::string_view name, std::string_view json) {
    switch (run.objective) {
        case kGetDisguises:
            return name == "Disguise" && AddId(run, run.disguises, JsonStringField(json, "Value").value_or(""));
        case kHideAndSeek:
            return name == "setpieces" && IsHidingPlace(JsonStringField(json, "setpieceType_metricvalue").value_or(""));
        case kSilentTakedown: return name == "Unnoticed_Pacified";
        case kPacifySuspects: {
            if (name != "Pacify")
                return false;

            // The first RepositoryId is the victim's.
            const std::string_view id = JsonStringField(json, "RepositoryId").value_or("");
            return std::any_of(run.suspects.begin(), run.suspects.end(),
                               [&](const std::string& suspect) { return EqualsNoCase(suspect, id); });
        }
        default: return false;
    }
}

// Notes the event's time when it resets or ends the run's reset objective.
void RunTimer::AddWaitEvent(Run& run, std::string_view name, std::string_view json) {
    const bool ends =
        run.objective == kPacifySuspects ? name == "Kill" && IsTrueField(json, "IsTarget") : name == "NoTargetsLeft";

    if (ends ? run.end.has_value() : !IsReset(run, name, json))
        return;

    const std::optional<int> at = EventTenths(json);

    if (!at || *at < run.start)
        run.spoiled = ends ? "the objective's end had no usable time" : "a reset of the countdown had no usable time";
    else if (ends)
        run.end = at;
    else if (run.resets.size() >= kMaxNoted)
        run.spoiled = "the countdown was reset too many times to keep";
    else
        run.resets.push_back(*at);
}

RunResult RunTimer::Finish(const Run& run, std::string_view scene) {
    if (run.objective == 0)
        return {{}, "no timed objective"};

    if (!HasPaceIn(scene, run.objective))
        return {{}, "it was a showdown"};

    const FreelancerMap* const map = FindFreelancerMap(scene);

    if (!map)
        return {{}, "its scene is not a known map"};

    RunResult result = run.objective == kTimeTrial ? TrialTimes(run) : Waits(run);

    if (result.run) {
        result.run->map = map->scene;
        result.run->objective = run.objective;
    }

    return result;
}

RunResult RunTimer::TrialTimes(const Run& run) {
    if (run.targets == 0)
        return {{}, "the game never said how many targets there were"};

    if (run.deaths.size() != static_cast<size_t>(run.targets)) {
        return {{}, "timed kills: " + std::to_string(run.deaths.size()) + ", targets: " + std::to_string(run.targets)};
    }

    if (!run.noneLeft)
        return {{}, "the game did not report every target dead before the win"};

    std::vector<int> deaths;

    for (const Death& death : run.deaths)
        deaths.push_back(death.tenths);

    std::sort(deaths.begin(), deaths.end());
    MissionRun won;
    int last = 0; // the mission's start

    for (const int at : deaths) {
        won.times.push_back(at - last);
        last = at;
    }

    return {std::move(won), {}};
}

RunResult RunTimer::Waits(const Run& run) {
    if (!run.spoiled.empty())
        return {{}, run.spoiled};

    if (!run.end)
        return {{}, "the game did not report the objective's end before the win"};

    std::vector<int> resets = run.resets;
    std::sort(resets.begin(), resets.end());
    MissionRun won;
    int last = run.start;

    for (const int at : resets) {
        if (at > *run.end)
            break;

        won.times.push_back(at - last);
        last = at;
    }

    // Not below 0: a reset is at the start or later, and so is the end.
    won.times.push_back(*run.end - last);
    return {std::move(won), {}};
}

RunResult CountWaits(MissionRun run, int limitSeconds) {
    if (run.objective == kTimeTrial)
        return {std::move(run), {}};

    std::vector<int>& waits = run.times;
    const auto ranOut = std::find_if(waits.begin(), waits.end(), [&](int wait) { return wait > limitSeconds * 10; });

    if (ranOut != waits.end()) {
        if (ranOut + 1 == waits.end())
            return {{}, "the countdown ran out and the objective wasn't done again"};

        waits.erase(ranOut + 1, waits.end());
    }

    while (waits.size() > kMaxRunTimes)
        waits.erase(std::min_element(waits.begin(), waits.end()));

    return {std::move(run), {}};
}

MapPace PaceFor(std::span<const MissionRun> history, std::string_view scene, int objective) {
    if (!HasPaceIn(scene, objective))
        return {PaceSource::Showdown, 0.0, {}};

    const FreelancerMap* const map = FindFreelancerMap(scene);

    if (!map)
        return {};

    std::vector<int> firsts; // a reset objective's: each win's longest wait
    std::vector<int> gaps;

    for (const MissionRun& run : history) {
        if (run.map != map->scene || run.objective != objective)
            continue;

        if (objective == kTimeTrial) {
            firsts.push_back(run.times.front());
            gaps.insert(gaps.end(), run.times.begin() + 1, run.times.end());
        }
        else {
            firsts.push_back(*std::max_element(run.times.begin(), run.times.end()));
        }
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
