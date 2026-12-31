#pragma once

// The timed objectives' pace: what each won mission's countdown measured (RunTimer, from the game's events, then
// CountWaits), and the usual times with one objective on one map (PaceFor), which its limit can come from
// (TimedLimits.h). MissionTimesFile.h keeps the runs.
//
// Time Trial (119) has one limit for the mission: its times are those between the targets' deaths. The others are reset
// objectives, whose countdown goes back to its limit at each reset: their times are the waits, from the objective's
// start or a reset to the next reset or the objective's end.

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// One mission won with a timed objective. Times are whole tenths of a second of play, pauses excluded.
struct MissionRun {
    std::string map;   // the map's scene, as FindFreelancerMap spells it; from the file, perhaps an unknown one
    int objective = 0; // OptinPayoutObjective: 117, 118, 119, 120 or 126; from the file, perhaps an unknown one
    // In order, never empty. Time Trial: from the mission's start to the first target's death, then from one death to
    // the next. A reset objective: its waits.
    std::vector<int> times;

    bool operator==(const MissionRun&) const = default;
};

constexpr int kMaxRunTargets = 32;               // Time Trial's times
constexpr size_t kMaxRunTimes = 64;              // of any saved run
constexpr int kMaxRunTenths = 24 * 60 * 60 * 10; // of any one time: a day

// What a win gave: the run to save, or why there is none.
struct RunResult {
    std::optional<MissionRun> run;
    std::string problem;
};

// Whether RunTimer uses the events of this name: the others needn't be serialized for it.
bool IsRunEvent(std::string_view name);

// Times the mission being played, from the events' Timestamps. The mission's timed objective is the one whose activation
// event the game sent. A win is the exit, then the game's state for a won mission or, in a showdown, a won showdown.
//   - Time Trial: a target's time is its first Kill event's. The run counts only when as many targets were killed as the
//     mission first said it has, and the game reported that none are left before the win.
//   - A reset objective: its resets and its end are the events the game's own rules use. One that can't be timed spoils
//     the run, as a wait would be missing or too long.
// Only Timed - Pacify Suspects - Silent is timed in showdowns. Any thread.
class RunTimer {
public:
    // A contract was fetched: events of any other are ignored from now on. A restart fetches its own again.
    void Fetched(std::string_view contractId);
    // Forgets the run, not the contract: the old scene is cleared after the next one's contract was fetched.
    void ForgetRun();
    // One game event; scene is the loaded one. A value only at the event that completes a win. The run has every wait:
    // CountWaits decides which count.
    std::optional<RunResult> OnEvent(std::string_view json, std::string_view scene);
    // The mission's target count, once the game has sent it.
    std::optional<int> Targets() const;
    // The mission's timed objective (OptinPayoutObjective), once the game has activated it. Forgotten with the run.
    std::optional<int> Objective() const;

private:
    struct Death {
        std::string id;
        int tenths;
    };

    struct Run {
        int targets = 0; // the first NumberOfTargets above 0; the game sends a smaller one after it
        std::vector<Death> deaths;
        int objective = 0;                  // the timed one's number, once the game activated it
        int start = 0;                      // when it did
        std::vector<int> resets;            // their times, as the game sent them
        std::optional<int> end;             // when the objective ended
        std::vector<std::string> disguises; // worn since the start: only a new one resets the countdown
        std::vector<std::string> suspects;  // every one the game marked, before the start too
        std::string spoiled;                // why a reset objective's waits can't be known
        bool noneLeft = false;
        bool exited = false;
        bool over = false; // the win was reported
    };

    static void AddKill(Run& run, std::string_view json);
    static void Activate(Run& run, int objective, std::string_view json);
    static void AddWaitEvent(Run& run, std::string_view name, std::string_view json);
    static bool IsReset(Run& run, std::string_view name, std::string_view json);
    static bool AddId(Run& run, std::vector<std::string>& ids, std::string_view id);
    static RunResult TrialTimes(const Run& run);
    static RunResult Waits(const Run& run);
    static RunResult Finish(const Run& run, std::string_view scene);

    mutable std::mutex m_Mutex;
    std::string m_ContractId;
    Run m_Run;
};

// The run with the waits that count, or why it isn't saved. limitSeconds: what the countdown was set to. When it ran out,
// the waits up to and including the first one longer than the limit count, at their real length; when that is the last
// one, the player gave up on the objective, so the win says nothing about their pace. Of more than kMaxRunTimes, the
// longest are kept. Time Trial's times always count.
RunResult CountWaits(MissionRun run, int limitSeconds);

enum class PaceSource : uint8_t {
    Unavailable, // not a known map, or the history can't be used
    Showdown,    // this objective never uses the pace there
    NoWins,      // none with this objective on this map yet
    Wins,
};

// The usual times with one objective on one map: medians, in seconds.
struct MapPace {
    PaceSource source = PaceSource::Unavailable;
    double first = 0.0;        // Time Trial: to the first death. A reset objective: the longest wait of a win
    std::optional<double> gap; // Time Trial only; empty: no win there had two or more targets
};

MapPace PaceFor(std::span<const MissionRun> history, std::string_view scene, int objective);

// Time Trial's usual time to kill this many targets, in seconds. setGap stands in for a missing gap.
double UsualSeconds(const MapPace& pace, int targets, int setGap);

} // namespace fr
