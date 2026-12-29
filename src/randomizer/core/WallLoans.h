#pragma once

// Gear wall loans (random_loadout): every item the random loadout takes from
// the gear wall (CPD PersistentItems) comes back to the wall after the
// mission, whatever happens to it there.
//
// How: the mod never takes a wall item off the wall. The mission's
// "Persistent items" list is what the mission saves, so an item 47 drops,
// throws, places, loses or uses up stays on the wall. An item 47 carries out
// is moved by the game itself: into InventoryItems and off the wall (never
// both), so nothing is doubled. Putting gear away (src/qol/core/GearReturn.h)
// moves it back to the wall at the exit, whatever put_gear_away says, unless
// other copies are about (PlanGear).
// Freelancer tools (TransientItems) are taken off the tools list once 47 holds
// them and lost unless carried out; put_gear_away then decides where they go.
//
// The loans are a safety net on top: each wall item given is remembered (in
// the state file, so a crash or quit keeps it) until a CPD shows it back on the
// wall. While it sits in 47's loadout (carried out) the loan stays open. If it
// is ever in neither list (lost by some other path), the mod
// pushes it back onto the mission's "Persistent items" list at the next
// Freelancer mission (the pin the game's own "Add persistent item" drives),
// which that mission's CpdSet saves; at most kMaxLoanRepairs departures.

#include "Guid.h"
#include "Loadout.h"
#include "LoadoutState.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// After this many departures with a push sent, a still-missing item is given up (logged).
inline constexpr int32_t kMaxLoanRepairs = 3;

// A source list whose entry the mod removes once 47 holds the item: the
// Freelancer tools only. A gear wall item is never removed (it always comes
// back; the game moves it to the loadout itself when it is carried out).
bool RemovesFromSource(LoadoutSource source);

struct WallLoan {
    Guid id;
    std::string name;                // for the log (single line, no commas needed)
    int32_t repairs = 0;             // departures with a push back onto the wall
    int64_t lastRepairDeparture = 0; // the departure snapshot's updatedUnix of the last push
};

struct WallLoans {
    std::vector<WallLoan> loans;

    const WallLoan* Find(const Guid& id) const;
    // Adds a loan (once per id; a second add keeps the first). True when new.
    bool Add(const Guid& id, std::string_view name);
};

// Where a loaned item is by a CPD state.
enum class LoanStatus : uint8_t {
    OnWall,    // in PersistentItems (back on the wall): the loan is closed
    InLoadout, // in InventoryItems only (carried out): the loan stays open
    Missing,   // in neither: pushed back onto the wall at the next mission
    Unknown,   // no gear wall list in the state, or an empty one (a wiped wall is never refilled)
};

LoanStatus JudgeLoan(const LoadoutState& state, const Guid& id);
const char* LoanStatusName(LoanStatus status);

// One loan after a review.
struct LoanOutcome {
    WallLoan loan;
    LoanStatus status = LoanStatus::Unknown;
    bool closed = false; // removed from the loans (OnWall, or given up)
    bool repair = false; // push it onto "Persistent items" in this mission (only with a departure)
    bool gaveUp = false; // missing after kMaxLoanRepairs departures with a push
};

// Reviews every loan against a CPD state: OnWall closes it. With
// departureUnix (a mission load: the departure snapshot's updatedUnix), a
// Missing loan gets repair = true and counts one more repair when this
// departure differs from its last (a restart of the same departure pushes
// again without counting); past kMaxLoanRepairs it is given up and closed.
// Without it (a safehouse load) nothing is repaired or counted.
std::vector<LoanOutcome> ReviewLoans(WallLoans& loans, const LoadoutState& state, std::optional<int64_t> departureUnix);

// The loans in the state file: one "loan=<guid>,<repairs>,<last departure>,<name>" line each, and back
// (other lines are ignored, malformed ones skipped).
std::string FormatWallLoans(const WallLoans& loans);
WallLoans ParseWallLoans(std::string_view text);

// The plain log line for a review outcome ("loadout: ..."), for the player.
std::string LoanOutcomeText(const LoanOutcome& outcome);

} // namespace fr
