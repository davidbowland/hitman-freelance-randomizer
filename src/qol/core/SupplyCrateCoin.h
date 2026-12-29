#pragma once

// Supply crate coin (supply_crate_coin): the pure part of making the Outstanding Service coin a stash item, and only a
// stash item, in the safehouse's supply crate (qol/mod/CrateCoinFix.h does the engine's part).
//
// Each item the crate can give is an option with two flags, "Stash" and "Reward crate". Reward crate picks the weight
// table: the Reward crate table when true, the General table when false. 57 options have Stash true and Reward crate
// false. The coin's has them the other way around, and in the Reward crate table a Rare item weighs 0 except on one
// syndicate; an option that weighs 0 is never picked.

#include <cstdint>
#include <functional>
#include <optional>

namespace fr {

// "Setpiece_Evergreen_SupplyCrate" in the safehouse brick (kSafehouseBrickRid).
inline constexpr uint64_t kSupplyCrateId = 0x89af'8ee7'ca12'7745ull;

// The option of the Outstanding Service coin (b9b0c5f2-41d1-4087-a57b-48a67731b699), somewhere under the crate.
inline constexpr uint64_t kCrateCoinOptionId = 0x7ebd'b8be'b828'2b03ull;

// The two flags (ValueBools, m_bValue) in the option's helper (kCrateOptionTblu).
inline constexpr uint64_t kCrateStashFlagId = 0x00cc'5698'061e'6a95ull;
inline constexpr uint64_t kCrateRewardFlagId = 0x8127'dd6b'664f'f41eull;

enum class CrateCoinFlag { Stash, RewardCrate };

enum class CrateCoinResult {
    Fixed,        // written, and both flags read back as wanted
    AlreadyRight, // nothing to write
    Unreadable,   // a flag couldn't be read; nothing was written
    PutBack,      // a write didn't take; both flags read as the game's again
    Stuck,        // a write didn't take, and the flags don't both read as the game's
};

struct CrateCoinOutcome {
    CrateCoinResult result;
    std::optional<bool> stashBefore; // as read before any write
    std::optional<bool> rewardCrateBefore;
};

using ReadCrateCoinFlag = std::function<std::optional<bool>(CrateCoinFlag)>;
using WriteCrateCoinFlag = std::function<void(CrateCoinFlag, bool)>;

// Makes Stash true and Reward crate false, writing only what isn't so. A write is judged by reading the flag back. From
// the game's values, the coin is never tagged as both: Stash is written only once Reward crate reads false, and when a
// write doesn't take, Reward crate goes back only once Stash reads as the game's.
CrateCoinOutcome FixCrateCoin(const ReadCrateCoinFlag& read, const WriteCrateCoinFlag& write);

} // namespace fr
