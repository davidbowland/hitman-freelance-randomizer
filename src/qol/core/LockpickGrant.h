#pragma once

// Pure part of the lockpick grant's giving, in the Randomizer and Essentials (lockpick_grant, lockpick_nails; glue
// in src/qol/mod/FreeItems.cpp): when 47 starts a mission with no lockpick-like item, he gets a few Rusty Old Nails
// (kRustyNailId, "Tool_Rusty_Nail_OneTimeUse", a vanilla one-use lockpick from Freelancer's stash crates), each its
// own item; the game uses one up per pick. Nails are not kept out of the save: vanilla nails never come back to the
// safehouse (the save is still logged).

#include "Guid.h"

#include <cstdint>
#include <string_view>

namespace fr {

// The Freelancer tool Lockpick Mk III and the Collector's Lockpick.
inline constexpr std::string_view kLockpickMk3Id = "d3387f28-866d-4262-88cb-6e5b1076bac0";
inline constexpr std::string_view kCollectorsLockpickId = "3c52b8c3-f4a5-4fcd-ae16-ff45b56d4351";

bool IsLockpickId(const Guid& id);

inline constexpr std::string_view kRustyNailId = "14bf3a3c-54c7-4c98-9452-1e7f67da09bf"; // Rusty Old Nail

inline constexpr int32_t kDefaultLockpickNails = 5;
inline constexpr int32_t kMinLockpickNails = 1;
inline constexpr int32_t kMaxLockpickNails = 20;
int32_t ClampLockpickNails(int32_t nails);

// A lockpick-like pro.repo item by its names (Title / CommonName): "lockpick",
// "lock pick", "lock_pick" or "rusty nail" / "rusty_nail" (any case). Used to
// list the candidates in the log and to tell whether 47 carries one.
bool IsLockpickLikeName(std::string_view title, std::string_view commonName);

// Whether the hook blocks an "Inventory items" pin: a PushRepositoryId or
// RemoveRepositoryId whose id is a given one, while given items exist this
// scene (from just before the first CreateItem to the scene's end).
bool GrantListBlocks(bool givenThisScene, bool pushOrRemove, bool sameId);

// What the lockpick grant gives 47 when he carries no lockpick: `count` items of `id`. name: the setting's choice,
// for the log ("nails").
struct LockpickGive {
    Guid id;
    int32_t count = 0;
    std::string_view name;
};

// The nails: kRustyNailId, `nails` of them (clamped).
LockpickGive NailsGive(int32_t nails);

} // namespace fr
