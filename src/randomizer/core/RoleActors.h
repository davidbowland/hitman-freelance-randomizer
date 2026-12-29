#pragma once

// The people of a Freelancer mission with a role, by their actor's name.

#include <optional>
#include <string_view>

namespace fr {

// "lookout", "assassin", "mule", "supplier" or "suspect" when the actor name
// contains that word (any case), checked in that order; else empty.
std::optional<std::string_view> RoleFromActorName(std::string_view name);

} // namespace fr
