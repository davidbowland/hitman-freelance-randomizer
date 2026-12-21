#include "doctest.h"

#include "Scene.h"

#include <string_view>

TEST_CASE("freelancer_detection") {
    constexpr const char* mission = "assembly:/_PRO/Scenes/Missions/Ancestral/scene_ancestral_mild_bridge.entity";
    CHECK(fr::IsFreelancerMission("evergreen", mission));
    CHECK_FALSE(fr::IsFreelancerMission("mission", mission));
}

TEST_CASE("brick_resource_path") {
    CHECK(fr::BrickResourcePath("assembly:/_pro/scenes/missions/snug/mission_vanilla.brick") ==
          "[assembly:/_pro/scenes/missions/snug/mission_vanilla.brick].pc_entitytype");
    CHECK(fr::BrickResourcePath("assembly:/_PRO/Scenes/Bricks/Evergreen_Setup.brick") ==
          "[assembly:/_pro/scenes/bricks/evergreen_setup.brick].pc_entitytype");
    CHECK(fr::BrickResourcePath("assembly:/_pro/scenes/missions/paris/scene_peacock_hot_craps.entity") ==
          "[assembly:/_pro/scenes/missions/paris/scene_peacock_hot_craps.entity].pc_entitytype");
    CHECK(fr::BrickResourcePath("[assembly:/_pro/scenes/bricks/X.brick].pc_entitytype") ==
          "[assembly:/_pro/scenes/bricks/x.brick].pc_entitytype");
    CHECK(fr::BrickResourcePath("") == "[].pc_entitytype");
}

TEST_CASE("scene_resource_path") {
    // A scene's TEMP is its .pc_entitytemplate (004B6755A8F753FA, 00FD4FC867F311FE; MD5 checked offline), not
    // the .pc_entitytype a brick's is.
    CHECK(fr::SceneResourcePath("assembly:/_PRO/Scenes/Missions/CoastalTown/scene_costaltown_mild_bingo.entity") ==
          "[assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity].pc_entitytemplate");
    CHECK(fr::SceneResourcePath("assembly:/_pro/scenes/missions/coastaltown/_scene_mamba.entity") ==
          "[assembly:/_pro/scenes/missions/coastaltown/_scene_mamba.entity].pc_entitytemplate");
    CHECK(fr::SceneResourcePath("[assembly:/_pro/scenes/X.entity].pc_entitytemplate") ==
          "[assembly:/_pro/scenes/x.entity].pc_entitytemplate");
}

TEST_CASE("safehouse_detection_case") {
    CHECK_FALSE(fr::IsFreelancerMission("evergreen", "assembly:/_pro/scenes/missions/snug/scene_vanilla.entity"));
    CHECK_FALSE(fr::IsFreelancerMission("evergreen", "assembly:/_PRO/Scenes/Missions/SNUG/scene_vanilla.entity"));
}

TEST_CASE("freelancer_scene_includes_safehouse") {
    CHECK(fr::IsFreelancerScene("evergreen"));
    CHECK_FALSE(fr::IsFreelancerScene(""));
    CHECK_FALSE(fr::IsFreelancerScene("mission"));
}

TEST_CASE("main_menu_detection") {
    CHECK(fr::IsMainMenuScene("assembly:/_PRO/Scenes/Frontend/MainMenu.entity"));
    CHECK(fr::IsMainMenuScene("assembly:/_pro/scenes/frontend/mainmenu.entity"));
    CHECK_FALSE(fr::IsMainMenuScene("assembly:/_pro/scenes/missions/snug/scene_vanilla.entity"));
    CHECK_FALSE(fr::IsMainMenuScene("assembly:/_PRO/Scenes/Missions/Ancestral/scene_ancestral_mild_bridge.entity"));
    CHECK_FALSE(fr::IsMainMenuScene(""));
}

TEST_CASE("mission_kind_by_type") {
    using K = fr::MissionKind;
    constexpr std::string_view mission = "assembly:/_PRO/Scenes/Missions/Ancestral/scene_ancestral_mild_bridge.entity";

    CHECK(fr::MissionKindOf("evergreen", mission) == K::Freelancer);
    CHECK(fr::MissionKindOf("mission", mission) == K::Campaign);
    CHECK(fr::MissionKindOf("escalation", mission) == K::Escalation);

    // Every other type, known or not, is none of them.
    for (const std::string_view type :
         {"elusive", "arcade", "sniper", "usercreated", "creation", "tutorial", "", " "}) {
        CAPTURE(type);
        CHECK(fr::MissionKindOf(type, mission) == K::None);
    }
}

TEST_CASE("mission_kind_safehouse_and_main_menu_are_none") {
    for (const std::string_view scene : {"assembly:/_pro/scenes/missions/snug/scene_vanilla.entity",
                                         "assembly:/_PRO/Scenes/Missions/SNUG/scene_vanilla.entity",
                                         "assembly:/_PRO/Scenes/Frontend/MainMenu.entity"}) {
        CAPTURE(scene);
        CHECK(fr::MissionKindOf("evergreen", scene) == fr::MissionKind::None);
    }

    CHECK(fr::MissionKindOf("", "assembly:/_PRO/Scenes/Frontend/MainMenu.entity") == fr::MissionKind::None);
    CHECK(fr::MissionKindOf("mission", "assembly:/_PRO/Scenes/Frontend/MainMenu.entity") == fr::MissionKind::None);
}

TEST_CASE("mission_kind_reads_the_type_as_freelancer_detection_does") {
    constexpr std::string_view mission = "assembly:/_PRO/Scenes/Missions/Ancestral/scene_ancestral_mild_bridge.entity";

    for (const std::string_view type : {"evergreen", "Evergreen", "EVERGREEN", "evergreen "}) {
        CAPTURE(type);
        CHECK((fr::MissionKindOf(type, mission) == fr::MissionKind::Freelancer) == fr::IsFreelancerScene(type));
    }

    CHECK(fr::MissionKindOf("Mission", mission) == fr::MissionKind::None);
    CHECK(fr::MissionKindOf("ESCALATION", mission) == fr::MissionKind::None);
}
