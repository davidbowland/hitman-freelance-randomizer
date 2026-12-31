#pragma once

// One fetched contract's timed objectives: what their limits are worked out from, each one's limits and edits, and what
// the log and the Status tab say of them. TimedLimits.h does the math; src/timers/mod/TimedObjectives.h reads and changes
// the contract.

#include "FreelancerMaps.h"
#include "MissionTimes.h"
#include "TimedLimits.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// The random change to each limit, which only the Randomizer has.
struct TimedChange {
    int amount = 0;              // the most a limit gains or loses, in seconds; 0: none
    std::optional<int32_t> seed; // the campaign's; empty: not known, so no change
    // RollTimedOffset (TimedRoll.h).
    int (*roll)(int32_t seed, std::string_view mission, int objective, int amount) = nullptr;
};

// Taken when the contract is fetched, and never changed after.
struct TimedFetch {
    std::string contractId;
    TimedSettings settings;                         // clamped
    std::optional<std::vector<MissionRun>> history; // empty: can't be used
    std::optional<TimedChange> change;              // empty in Personalized Timers
};

// The seed the limits of one contract change by, kept so a restart, which fetches the contract again, changes them the
// same way though the campaign's seed was corrected meanwhile. A seed not known at the first fetch stays unknown. The
// safehouse is fetched as a contract of its own, so a visit there ends the keeping.
class FetchedSeed {
public:
    // The contract's seed: the one kept, or known, kept from now on in place of any other contract's.
    std::optional<int32_t> For(std::string_view contractId, std::optional<int32_t> known);

private:
    std::string m_ContractId; // empty: none kept
    std::optional<int32_t> m_Seed;
};

// The map the contract's ScenePath texts name; null when none is a known map or they name two.
const FreelancerMap* MapOfContract(std::span<const std::string> scenePaths);

struct TimedOutcome {
    const TimedObjective* objective = nullptr;
    std::vector<TimedLimit> limits; // LimitsFor's; empty: it keeps the game's own
    std::vector<TimedPlan> plans;   // one for each place in the contract that holds it
    std::string problem;            // why it keeps the game's own

    void Keep(std::string why);
};

// The objective's limits and the edits for every place, or for none when one place can't be changed. places: the
// objective as each place holds it. map: null when not known, which leaves the pace out and keys the random change on
// the contract's id.
TimedOutcome OutcomeFor(const TimedObjective& objective, std::span<const JsonNode> places, const TimedFetch& fetch,
                        const FreelancerMap* map);

// When the contract couldn't be searched, so which objectives it holds isn't known: every timed objective, each keeping
// the game's own limit.
std::vector<TimedOutcome> UnreadOutcomes(std::string_view why);

// For the log: the objective's limits and where they come from, or why it keeps the game's.
std::string OutcomeText(const TimedOutcome& outcome);
// For the log: "Paris mild, Time Trial, targets: 2, first death at 1:05, then after 0:30", or for a reset objective
// "Paris mild, Get Disguises, waits: 1:30, 3:00, 0:32".
std::string RunText(const MissionRun& run);

// What the reset objective's countdown was set to in the mission of these outcomes, in seconds, for CountWaits: the
// game's own limit when the mod didn't change it. Means nothing for Time Trial, whose times CountWaits always counts.
int CountdownSeconds(std::span<const TimedOutcome> outcomes, int objective);

// The Status tab's line for the mission's prestige objective (liveObjective: OptinPayoutObjective); empty when that is
// no timed objective of this contract. targets: as TimedStatusText's.
std::string OutcomeStatus(std::span<const TimedOutcome> outcomes, std::optional<int32_t> liveObjective,
                          std::optional<int> targets);

} // namespace fr
