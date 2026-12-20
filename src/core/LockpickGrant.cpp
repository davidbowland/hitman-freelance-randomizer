#include "LockpickGrant.h"

#include "Scene.h" // ToLower

#include <algorithm>
#include <string>

namespace fr {

namespace {

bool LockpickLike(std::string_view name) {
    const std::string lower = ToLower(name);

    for (const std::string_view word : {"lockpick", "lock pick", "lock_pick", "rusty nail", "rusty_nail"}) {
        if (lower.find(word) != std::string::npos)
            return true;
    }

    return false;
}

} // namespace

bool IsLockpickId(const Guid& id) {
    static const Guid s_Mk3 = *ParseGuid(kLockpickMk3Id);
    static const Guid s_Collectors = *ParseGuid(kCollectorsLockpickId);
    return id == s_Mk3 || id == s_Collectors;
}

int32_t ClampLockpickNails(int32_t nails) {
    return std::clamp(nails, kMinLockpickNails, kMaxLockpickNails);
}

bool IsLockpickLikeName(std::string_view title, std::string_view commonName) {
    return LockpickLike(title) || LockpickLike(commonName);
}

bool GrantListBlocks(bool givenThisScene, bool pushOrRemove, bool sameId) {
    return givenThisScene && pushOrRemove && sameId;
}

LockpickGive NailsGive(int32_t nails) {
    return {ParseGuid(kRustyNailId).value_or(Guid {}), ClampLockpickNails(nails), false, "nails"};
}

} // namespace fr
