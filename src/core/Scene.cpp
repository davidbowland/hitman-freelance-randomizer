#include "Scene.h"

namespace fr {

std::string ToLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return out;
}

std::string BrickResourcePath(std::string_view path) {
    std::string lower = ToLower(path);

    if (!lower.empty() && lower.front() == '[')
        return lower;

    return "[" + lower + "].pc_entitytype";
}

std::string SceneResourcePath(std::string_view path) {
    std::string lower = ToLower(path);

    if (!lower.empty() && lower.front() == '[')
        return lower;

    return "[" + lower + "].pc_entitytemplate";
}

namespace {

// The safehouse: the scene resource (any case) is under /snug/.
bool IsSafehouseScene(std::string_view sceneResource) {
    return ToLower(sceneResource).find("/snug/") != std::string::npos;
}

} // namespace

bool IsFreelancerMission(std::string_view type, std::string_view sceneResource) {
    return IsFreelancerScene(type) && !IsSafehouseScene(sceneResource);
}

bool IsFreelancerScene(std::string_view type) {
    return type == "evergreen";
}

bool IsMainMenuScene(std::string_view sceneResource) {
    return ToLower(sceneResource).ends_with("/frontend/mainmenu.entity");
}

MissionKind MissionKindOf(std::string_view type, std::string_view sceneResource) {
    if (IsMainMenuScene(sceneResource) || IsSafehouseScene(sceneResource))
        return MissionKind::None;

    if (IsFreelancerScene(type))
        return MissionKind::Freelancer;

    if (type == "mission" || type == "flashback")
        return MissionKind::Campaign;

    if (type == "escalation")
        return MissionKind::Escalation;

    return MissionKind::None;
}

} // namespace fr
