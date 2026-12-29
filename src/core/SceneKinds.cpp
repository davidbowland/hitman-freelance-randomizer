#include "SceneKinds.h"

#include "Scene.h"

#include <array>
#include <cstddef>
#include <cstdio>

namespace fr {

namespace {

constexpr std::string_view kSceneMarker = "_mild_";
constexpr std::string_view kHotSceneMarker = "_hot_";

// ECompiledBehaviorType 0 to 140 (the SDK's Glacier/Enums.h; 4 is BT_Dummy,
// also named BT_BEHAVIORS_BEGIN).
constexpr std::array<std::string_view, kBehaviorTypeEnd> kBehaviorNames {
    "BT_ConditionScope",
    "BT_Random",
    "BT_Match",
    "BT_Sequence",
    "BT_Dummy",
    "BT_Dummy2",
    "BT_Error",
    "BT_Wait",
    "BT_WaitForStanding",
    "BT_WaitBasedOnDistanceToTarget",
    "BT_WaitForItemHandled",
    "BT_AbandonOrder",
    "BT_CompleteOrder",
    "BT_PlayAct",
    "BT_ConfiguredAct",
    "BT_PlayReaction",
    "BT_SimpleReaction",
    "BT_SituationAct",
    "BT_SituationApproach",
    "BT_SituationGetHelp",
    "BT_SituationFace",
    "BT_SituationConversation",
    "BT_Holster",
    "BT_SpeakWait",
    "BT_SpeakWaitWithFallbackIfAlone",
    "BT_ConfiguredSpeak",
    "BT_ConditionedConfiguredSpeak",
    "BT_ConditionedConfiguredAct",
    "BT_SpeakCustomOrDefaultDistractionAckSoundDef",
    "BT_SpeakCustomOrDefaultDistractionInvestigationSoundDef",
    "BT_SpeakCustomOrDefaultDistractionStndSoundDef",
    "BT_Pickup",
    "BT_Drop",
    "BT_PlayConversation",
    "BT_PlayAnimation",
    "BT_MoveToLocation",
    "BT_MoveToTargetKnownPosition",
    "BT_MoveToTargetActualPosition",
    "BT_MoveToInteraction",
    "BT_MoveToNPC",
    "BT_FollowTargetKnownPosition",
    "BT_FollowTargetActualPosition",
    "BT_PickUpItem",
    "BT_GrabItem",
    "BT_PutDownItem",
    "BT_Search",
    "BT_LimitedSearch",
    "BT_MoveTo",
    "BT_Reposition",
    "BT_SituationMoveTo",
    "BT_FormationMove",
    "BT_SituationJumpTo",
    "BT_AmbientWalk",
    "BT_AmbientStand",
    "BT_CrowdAmbientStand",
    "BT_AmbientItemUse",
    "BT_AmbientLook",
    "BT_Act",
    "BT_Patrol",
    "BT_MoveToPosition",
    "BT_AlertedStand",
    "BT_AlertedDebug",
    "BT_AttentionToPerson",
    "BT_StunnedByFlashGrenade",
    "BT_CuriousIdle",
    "BT_InvestigateWeapon",
    "BT_DeliverWeapon",
    "BT_RecoverUnconscious",
    "BT_GetOutfit",
    "BT_RadioCall",
    "BT_EscortOut",
    "BT_StashItem",
    "BT_CautiousSearchPosition",
    "BT_LockdownWarning",
    "BT_WakeUpUnconscious",
    "BT_DeadBodyInvestigate",
    "BT_GuardDeadBody",
    "BT_DragDeadBody",
    "BT_CuriousBystander",
    "BT_DeadBodyBystander",
    "BT_StandOffArrest",
    "BT_StandOffReposition",
    "BT_StandAndAim",
    "BT_CloseCombat",
    "BT_MoveToCloseCombat",
    "BT_MoveAwayFromCloseCombat",
    "BT_CoverFightSeasonTwo",
    "BT_ShootFromPosition",
    "BT_StandAndShoot",
    "BT_CheckLastPosition",
    "BT_ProtoSearchIdle",
    "BT_ProtoApproachSearchArea",
    "BT_ProtoSearchPosition",
    "BT_ShootTarget",
    "BT_TriggerAlarm",
    "BT_MoveInCover",
    "BT_MoveToCover",
    "BT_HomeAttackOrigin",
    "BT_Shoot",
    "BT_Aim",
    "BT_MoveToRandomNeighbourNode",
    "BT_MoveToRandomNeighbourNodeAiming",
    "BT_MoveToAndPlayCombatPositionAct",
    "BT_MoveToAimingAndPlayCombatPositionAct",
    "BT_PlayJumpyReaction",
    "BT_JumpyInvestigation",
    "BT_AgitatedPatrol",
    "BT_AgitatedGuard",
    "BT_HeroEscort",
    "BT_Escort",
    "BT_ControlledFormationMove",
    "BT_EscortSearch",
    "BT_LeadEscort",
    "BT_LeadEscort2",
    "BT_AimReaction",
    "BT_FollowHitman",
    "BT_RideTheLightning",
    "BT_Scared",
    "BT_Flee",
    "BT_AgitatedBystander",
    "BT_SentryFrisk",
    "BT_SentryIdle",
    "BT_SentryWarning",
    "BT_SentryCheckItem",
    "BT_VIPScared",
    "BT_VIPSafeRoomTrespasser",
    "BT_DefendVIP",
    "BT_CautiousVIP",
    "BT_CautiousGuardVIP",
    "BT_InfectedConfused",
    "BT_EnterInfected",
    "BT_CureInfected",
    "BT_SickActInfected",
    "BT_Smart",
    "BT_Controlled",
    "BT_SpeakTest",
    "BT_Conversation",
    "BT_RunToHelp",
    "BT_WaitForDialog",
    "BT_WaitForConfiguredAct",
    "BT_TestFlashbangGrenadeThrow",
};

// The file name part of a resource path.
std::string_view FileName(std::string_view path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

// The <game> of scene_*_mild_<game>.entity (in a lower-case path), or empty.
std::optional<std::string> GameAfter(const std::string& lowerScene, std::string_view sceneMarker) {
    const std::string_view file = FileName(lowerScene);
    constexpr std::string_view prefix = "scene_";
    constexpr std::string_view suffix = ".entity";

    if (!file.starts_with(prefix) || !file.ends_with(suffix))
        return std::nullopt;

    const std::string_view stem = file.substr(0, file.size() - suffix.size());
    const size_t marker = stem.rfind(sceneMarker);

    if (marker == std::string_view::npos || marker < prefix.size())
        return std::nullopt;

    const std::string_view game = stem.substr(marker + sceneMarker.size());

    if (game.empty() || game.find('/') != std::string_view::npos)
        return std::nullopt;

    return std::string(game);
}

std::optional<std::string> MildGame(const std::string& lowerScene) {
    return GameAfter(lowerScene, kSceneMarker);
}

} // namespace

bool IsMildMissionScene(std::string_view scene) {
    return MildGame(ToLower(scene)).has_value();
}

std::optional<std::string> MildMissionBrickPath(std::string_view scene) {
    const std::string lower = ToLower(scene);
    const auto game = MildGame(lower);

    if (!game)
        return std::nullopt;

    const size_t slash = lower.find_last_of('/');
    const std::string folder = slash == std::string::npos ? std::string() : lower.substr(0, slash + 1);
    return folder + "mission_mild_" + *game + ".brick";
}

bool IsShowdownScene(std::string_view scene) {
    return GameAfter(ToLower(scene), kHotSceneMarker).has_value();
}

std::optional<std::string> MissionBrickPath(std::string_view scene) {
    if (auto mild = MildMissionBrickPath(scene))
        return mild;

    const std::string lower = ToLower(scene);
    const auto game = GameAfter(lower, kHotSceneMarker);

    if (!game)
        return std::nullopt;

    const size_t slash = lower.find_last_of('/');
    const std::string folder = slash == std::string::npos ? std::string() : lower.substr(0, slash + 1);
    return folder + "mission_hot_" + *game + ".brick";
}

std::string BehaviorName(int32_t type) {
    if (type >= 0 && type < kBehaviorTypeEnd)
        return std::string(kBehaviorNames[static_cast<size_t>(type)]);

    char text[24];
    std::snprintf(text, sizeof(text), "BT_#%d", type);
    return text;
}

} // namespace fr
