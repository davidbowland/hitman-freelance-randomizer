#include "doctest.h"

#include "RoleActors.h"

#include <optional>
#include <string_view>

TEST_CASE("RoleFromActorName") {
    CHECK(fr::RoleFromActorName("Lookout 1") == std::optional<std::string_view>("lookout"));
    CHECK(fr::RoleFromActorName("The ASSASSIN") == std::optional<std::string_view>("assassin"));
    CHECK(fr::RoleFromActorName("Money Mule") == std::optional<std::string_view>("mule"));
    CHECK(fr::RoleFromActorName("Ali Supplier") == std::optional<std::string_view>("supplier"));
    CHECK(fr::RoleFromActorName("Suspect_04") == std::optional<std::string_view>("suspect"));
    CHECK_FALSE(fr::RoleFromActorName("Mark Chase"));
    CHECK_FALSE(fr::RoleFromActorName(""));
}
