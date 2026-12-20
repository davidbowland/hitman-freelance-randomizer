#include "doctest.h"

#include "Guid.h"
#include "LockpickGrant.h"

#include <string_view>

// The lockpick grant's shared parts (both editions): the nails, the lockpick-like names and the save guard.

TEST_CASE("lockpick-like names: lockpicks and rusty nails, not ice picks") {
    CHECK(fr::IsLockpickLikeName("(Tool) Lock pick S3", ""));
    CHECK(fr::IsLockpickLikeName("", "(Tool) Lockpick S3"));
    CHECK(fr::IsLockpickLikeName("", "Tool_Lockpick"));
    CHECK(fr::IsLockpickLikeName("ui_prop_tool_lock_pick_name", ""));
    CHECK(fr::IsLockpickLikeName("", "Tool_Rusty_Nail_OneTimeUse"));
    CHECK_FALSE(fr::IsLockpickLikeName("Rusty Old Nail", "")); // the display name: pro.repo names are read
    CHECK_FALSE(fr::IsLockpickLikeName("(Melee) Ice Pick", "Melee_IcePick"));
    CHECK_FALSE(fr::IsLockpickLikeName("Screwdriver", "Tool_Screwdriver"));
}

TEST_CASE("nails: the Rusty Old Nail, as many as asked within the slider's range, never guarding the save") {
    const fr::LockpickGive give = fr::NailsGive(3);
    CHECK(give.id == *fr::ParseGuid(fr::kRustyNailId));
    CHECK(give.count == 3);
    CHECK_FALSE(give.guardSave); // vanilla nails never come back to the safehouse
    CHECK_FALSE(give.name.empty());

    CHECK(fr::NailsGive(0).count == fr::kMinLockpickNails);
    CHECK(fr::NailsGive(fr::kMaxLockpickNails + 5).count == fr::kMaxLockpickNails);
    CHECK(fr::kMinLockpickNails <= fr::kDefaultLockpickNails);
    CHECK(fr::kDefaultLockpickNails <= fr::kMaxLockpickNails);
}

TEST_CASE("the lockpick ids count as lockpicks; the nail and other items do not") {
    CHECK(fr::IsLockpickId(*fr::ParseGuid(fr::kLockpickMk3Id)));
    CHECK(fr::IsLockpickId(*fr::ParseGuid(fr::kCollectorsLockpickId)));
    CHECK_FALSE(fr::IsLockpickId(*fr::ParseGuid(fr::kRustyNailId)));
    CHECK_FALSE(fr::IsLockpickId(fr::Guid {}));
}

TEST_CASE("the saved inventory list takes no push or remove of the given id while given items exist") {
    CHECK(fr::GrantListBlocks(true, true, true));
    CHECK_FALSE(fr::GrantListBlocks(false, true, true));
    CHECK_FALSE(fr::GrantListBlocks(true, false, true));
    CHECK_FALSE(fr::GrantListBlocks(true, true, false));
}
