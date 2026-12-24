#include "SupplyCrateCoin.h"

namespace fr {

CrateCoinOutcome FixCrateCoin(const ReadCrateCoinFlag& read, const WriteCrateCoinFlag& write) {
    using enum CrateCoinFlag;
    CrateCoinOutcome out {CrateCoinResult::Unreadable, read(Stash), read(RewardCrate)};

    if (!out.gameStash || !out.gameRewardCrate)
        return out;

    const bool gameStash = *out.gameStash;
    const bool gameReward = *out.gameRewardCrate;

    if (gameStash && !gameReward) {
        out.result = CrateCoinResult::AlreadyRight;
        return out;
    }

    if (gameReward)
        write(RewardCrate, false);

    const bool writeStash = !gameStash && read(RewardCrate) == false;

    if (writeStash)
        write(Stash, true);

    if (read(Stash) == true && read(RewardCrate) == false) {
        out.result = CrateCoinResult::Fixed;
        return out;
    }

    // Back to the game's values, Stash first.
    if (writeStash && read(Stash) != gameStash)
        write(Stash, gameStash);

    if (gameReward && read(Stash) == gameStash && read(RewardCrate) != gameReward)
        write(RewardCrate, gameReward);

    const bool back = read(Stash) == gameStash && read(RewardCrate) == gameReward;
    out.result = back ? CrateCoinResult::PutBack : CrateCoinResult::Stuck;
    return out;
}

} // namespace fr
