#pragma once

// Freelancer scene kinds (mild missions, showdowns) and their mission brick, and behavior type names.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace fr {

// --- Scenes ---

// A Freelancer mild mission scene: its file name is scene_*_mild_<game>.entity (any case).
bool IsMildMissionScene(std::string_view scene);

// The mild mission's brick, in the scene's folder: .../scene_mongoose_mild_ludo.entity ->
// .../mission_mild_ludo.brick (lower case). Empty for other scenes.
std::optional<std::string> MildMissionBrickPath(std::string_view scene);

// A Freelancer showdown scene: scene_*_hot_<game>.entity (any case).
bool IsShowdownScene(std::string_view scene);

// The mission brick of a mild mission (MildMissionBrickPath) or a showdown
// (.../scene_ancestral_hot_bridge.entity -> .../mission_hot_bridge.brick, where
// the showdown's suspects, lookouts and assassins live). Empty for other scenes.
std::optional<std::string> MissionBrickPath(std::string_view scene);

// --- Behaviors (ECompiledBehaviorType) ---

// Behavior types are 0 to kBehaviorTypeEnd - 1 (BT_BEHAVIORS_END is 141).
constexpr int32_t kBehaviorTypeEnd = 141;

// "BT_Patrol"; "BT_#<n>" outside 0 to kBehaviorTypeEnd - 1.
std::string BehaviorName(int32_t type);

} // namespace fr
