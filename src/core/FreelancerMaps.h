#pragma once

// The Freelancer maps by scene: each mission scene's name ("Bangkok mild", "Bangkok hot"), for every edition (the bug
// report's WhereText). The randomizer's variant table (Variants.cpp) keeps its own copy of the same names and scenes,
// which tools/variants read from its text; tests/test_freelancer_maps.cpp keeps the two the same.

#include <span>
#include <string_view>

namespace fr {

struct FreelancerMap {
    std::string_view name;  // "Bangkok mild"
    std::string_view scene; // the scene resource, as the contract names it
};

// The 36 scenes Variants.cpp's map table lists, in the same order.
std::span<const FreelancerMap> FreelancerMaps();

// The map of a scene resource (compared ASCII case-insensitively), or null when it is not a Freelancer mission
// scene.
const FreelancerMap* FindFreelancerMap(std::string_view p_Scene);

} // namespace fr
