#include "SupplyCrateCoin.h"

namespace fr {

CrateCoinOutcome FixCrateCoin(const ReadCrateCoinFlag& read, const WriteCrateCoinFlag& write) {
    using enum CrateCoinFlag;
    CrateCoinOutcome out {CrateCoinResult::Unreadable, read(Stash), read(RewardCrate)};

    if (!out.stashBefore || !out.rewardCrateBefore)
        return out;

    const bool stashBefore = *out.stashBefore;
    const bool rewardBefore = *out.rewardCrateBefore;

    if (stashBefore && !rewardBefore) {
        out.result = CrateCoinResult::AlreadyRight;
        return out;
    }

    if (rewardBefore)
        write(RewardCrate, false);

    const bool writeStash = !stashBefore && read(RewardCrate) == false;

    if (writeStash)
        write(Stash, true);

    if (read(Stash) == true && read(RewardCrate) == false) {
        out.result = CrateCoinResult::Fixed;
        return out;
    }

    // Back to the values from before, Stash first.
    if (writeStash && read(Stash) != stashBefore)
        write(Stash, stashBefore);

    if (rewardBefore && read(Stash) == stashBefore && read(RewardCrate) != rewardBefore)
        write(RewardCrate, rewardBefore);

    const bool back = read(Stash) == stashBefore && read(RewardCrate) == rewardBefore;
    out.result = back ? CrateCoinResult::PutBack : CrateCoinResult::Stuck;
    return out;
}

} // namespace fr
