#pragma once

// The timed objectives' pace: how long each won mission's target deaths took (RunTimer, from the game's events), and
// the usual times on one map (PaceFor), which Time Trial's limit can come from (TimedLimits.h). MissionTimesFile.h
// keeps the runs.

#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// One won mission. Times are whole tenths of a second of play, pauses excluded.
struct MissionRun {
    std::string map;       // the map's scene, as FindFreelancerMap spells it; from the file, perhaps an unknown one
    int first = 0;         // from the start to the first target's death
    std::vector<int> gaps; // between one target's death and the next, in order; empty for one target

    int Targets() const { return static_cast<int>(gaps.size()) + 1; }
    bool operator==(const MissionRun&) const = default;
};

constexpr int kMaxRunTargets = 32;
constexpr int kMaxRunTenths = 24 * 60 * 60 * 10; // of any one time: a day

// What a win gave: the run to save, or why there is none.
struct RunResult {
    std::optional<MissionRun> run;
    std::string problem;
};

// Whether RunTimer uses the events of this name: the others needn't be serialized for it.
bool IsRunEvent(std::string_view name);

// Times the targets' deaths in the mission being played. A target's time is its first Kill event's Timestamp. A run
// counts only when as many targets were killed as the mission first said it has, and the game reported both the exit
// and that none are left, in either order, before the win. Any thread.
class RunTimer {
public:
    // A contract was fetched: events of any other are ignored from now on. A restart fetches its own again.
    void Fetched(std::string_view contractId);
    // Forgets the run, not the contract: the old scene is cleared after the next one's contract was fetched.
    void ForgetRun();
    // One game event; scene is the loaded one. A value only at the event that completes a win.
    std::optional<RunResult> OnEvent(std::string_view json, std::string_view scene);
    // The mission's target count, once the game has sent it.
    std::optional<int> Targets() const;

private:
    struct Death {
        std::string id;
        int tenths;
    };

    struct Run {
        int targets = 0; // the first NumberOfTargets above 0; the game sends a smaller one after it
        std::vector<Death> deaths;
        bool noneLeft = false;
        bool exited = false;
        bool over = false; // the win was reported
    };

    static void AddKill(Run& run, std::string_view json);
    static RunResult Finish(const Run& run, std::string_view scene);

    mutable std::mutex m_Mutex;
    std::string m_ContractId;
    Run m_Run;
};

enum class PaceSource : uint8_t {
    Unavailable, // not a known map, or the history can't be used
    Showdown,    // never uses the pace
    NoWins,      // none on this map yet
    Wins,
};

// The usual times on one map: medians, in seconds.
struct MapPace {
    PaceSource source = PaceSource::Unavailable;
    double first = 0.0;
    std::optional<double> gap; // empty: no win there had two or more targets
};

MapPace PaceFor(std::span<const MissionRun> history, std::string_view scene);

// The usual time to kill this many targets, in seconds. setGap stands in for a missing gap.
double UsualSeconds(const MapPace& pace, int targets, int setGap);

} // namespace fr
