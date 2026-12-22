#pragma once

// The overlay's one row per parameter, built from the per-entry writes.

#include "RepoEntries.h" // the difficulty tiers

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace fr {

// One written value: a pro.repo entry, or an entity (an uncollected entity
// or a professional member written while loading, or the scene-start fallback).
struct DialEntry {
    int32_t param;
    std::string copy;             // "table entry <guid prefix>" or "level copy"
    std::optional<uint8_t> tiers; // empty: tier unknown (entry not in the table, entity without a repository id)
    std::optional<int32_t> feeds; // the collection entity's parameter (an entity's own parameter)
    double base;
    double multiplier;
    double written;
    std::string status;
    bool uncollected = false; // an entity in no difficulty collection (probably the value Freelancer reads
                              // when no professional entity has the parameter; unverified)
};

// How the parameter's Freelancer (professional) value turned out.
enum class FreelancerValue {
    Written,     // one professional entry chosen: before/after
    Ambiguous,   // several professional entries and none stands out
    Uncollected, // no professional entry, but the parameter's uncollected entities were written (probably
                 // what the game reads; unverified): before/after of the first, all in the text
    Zero,        // its professional entry is 0, so it was not written (unchanged)
    TierUnknown, // no professional entry written, but an entry of unknown tier was: before/after is that entry's
    Missing,     // no professional entry at all
};

// One parameter's writes.
struct DialSummary {
    int32_t param;
    double multiplier;      // the chosen entry's, else the first entry's
    bool multipliersDiffer; // some entry has another multiplier
    FreelancerValue freelancer;
    size_t professionalEntries;     // written professional entries
    size_t uncollectedEntries = 0;  // written uncollected entities
    std::optional<double> before;   // Written, Uncollected and TierUnknown: the entry's base
    std::optional<double> after;    // and its written value
    std::string status;             // the chosen entry's; else the status all entries share; else "mixed"
    std::vector<DialEntry> entries; // input order
};

// One summary per parameter, in the order each parameter first appears. The
// Freelancer entry is the only professional one, or else the only professional
// one whose collection entity is of this parameter (pro.repo has a cooldown
// entry named for one flashbang parameter that feeds another); without one,
// the first uncollected entity written.
std::vector<DialSummary> SummarizeDials(std::span<const DialEntry> entries);

// The roll almost certainly changes nothing in Freelancer (Zero or Missing).
// The overlay leaves such a row out of its table; the log still records it.
bool NoEffect(const DialSummary& summary);

// The Freelancer value as the overlay shows it: "60 -> 120.1" (no unit; the
// overlay has a unit column), "2 Professional copies", "5 -> 6.2 (level copy,
// may have no effect)" or "7 -> 3.5, 6 -> 3 (2 level copies, may have no
// effect)" for uncollected entities (each written entity, in input order),
// "Professional value is 0 (unchanged)", "60 -> 120.1 (difficulty unknown)" or
// "no professional entry".
// withUnit adds the unit as FormatDialChange does ("60 -> 120.1 m (?)"), for the log.
std::string FreelancerValueText(const DialSummary& summary, bool withUnit);

} // namespace fr
