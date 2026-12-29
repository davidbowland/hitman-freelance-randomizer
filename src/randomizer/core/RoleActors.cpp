#include "RoleActors.h"

#include "Scene.h" // ToLower

#include <array>
#include <string>

namespace fr {

namespace {

constexpr std::array<std::string_view, 5> kRoles {"lookout", "assassin", "mule", "supplier", "suspect"};

} // namespace

std::optional<std::string_view> RoleFromActorName(std::string_view name) {
    const std::string lower = ToLower(name);

    for (const std::string_view role : kRoles) {
        if (lower.find(role) != std::string::npos)
            return role;
    }

    return std::nullopt;
}

} // namespace fr
