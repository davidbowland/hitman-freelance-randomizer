#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace fr {

// ASCII lower-case copy of s.
std::string ToLower(std::string_view s);

// The resource path whose hash (ZRuntimeResourceID::FromString) is a brick's
// or scene's runtime resource id: "assembly:/a/b.brick" ->
// "[assembly:/a/b.brick].pc_entitytype", ASCII lowercase (a path already in
// brackets is only lowercased).
std::string BrickResourcePath(std::string_view path);

// The same for a scene, whose TEMP is its "[path].pc_entitytemplate"
// (scene_costaltown_mild_bingo.entity -> 004B6755A8F753FA).
std::string SceneResourcePath(std::string_view path);

// A Freelancer mission: type "evergreen" and the scene resource (any case) is
// not under /snug/ (the safehouse).
bool IsFreelancerMission(std::string_view type, std::string_view sceneResource);

// Any Freelancer scene, mission or safehouse: type "evergreen".
bool IsFreelancerScene(std::string_view type);

// The main menu: the scene resource (any case) ends in /frontend/mainmenu.entity.
bool IsMainMenuScene(std::string_view sceneResource);

// The mission types Backup Investigations and Loud Footsteps can run in (Places.h).
enum class MissionKind : uint8_t { None, Campaign, Escalation, Freelancer };

// Freelancer: IsFreelancerMission. Campaign: type "mission", or "flashback" (special assignments). Escalation: type
// "escalation". The type is compared as IsFreelancerScene compares it (exact case). None for every other type (elusive targets, sniper missions,
// player-made contracts, an empty or unknown type), and for the main menu and the safehouse (under /snug/) whatever
// their type.
MissionKind MissionKindOf(std::string_view type, std::string_view sceneResource);

} // namespace fr
