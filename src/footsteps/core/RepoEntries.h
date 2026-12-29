#pragma once

// Which difficulty each pro.repo entry with a Parameter belongs to, as measured in game.

#include "Guid.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace fr {

// Difficulty tiers of a pro.repo entry, as a bit mask (one entry can be in
// more than one collection).
constexpr uint8_t kCasual = 1;       // collection "Easy" (eDL_EASY)
constexpr uint8_t kProfessional = 2; // collection "Default" (eDL_NORMAL): the set Freelancer uses
constexpr uint8_t kMaster = 4;       // collection "Hard" (eDL_HARD)

// A pro.repo entry with a Parameter, as measured in game.
struct RepoEntryInfo {
    uint8_t tiers;                // 0: in no difficulty collection
    int32_t param;                // its Parameter text
    std::optional<int32_t> feeds; // the parameter of the collection entity built from it; empty when in none
    double value;                 // its Value then
};

// The entry by GUID, or empty when the table does not know it (for example
// after a game update rebuilt pro.repo).
std::optional<RepoEntryInfo> FindRepoEntry(const Guid& guid);

// The Values of the professional entries whose Parameter is param (usually one).
std::vector<double> ProfessionalRepoValues(int32_t param);

// "casual", "professional", "master", joined with '+' ("professional+master"),
// or "other" for 0.
std::string RepoTierLabel(uint8_t tiers);

} // namespace fr
