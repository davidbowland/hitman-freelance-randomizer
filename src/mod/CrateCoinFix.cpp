// Supply crate coin (see CrateCoinFix.h). Engine reads and writes only through the guarded helpers of EntityWalk.h and
// EntityReads.h.

#include "CrateCoinFix.h"

#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "GameIds.h" // fr::kCrateOptionTblu
#include "LogTopics.h"
#include "ModLog.h"
#include "SafehouseCoin.h" // fr::kCoinBrickRid
#include "Scene.h"
#include "SceneOf.h"
#include "SupplyCrateCoin.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace {

constexpr std::string_view kTag = "supply crate";
constexpr std::string_view kValueProperty = "m_bValue";

// The coin option's two flags, or why they weren't found.
struct CoinFlags {
    ZEntityType** stash = nullptr;
    ZEntityType** rewardCrate = nullptr;
    std::string why; // empty when both were found
};

// An entity with the factory its sub-entities come from.
struct Node {
    ZEntityType** entity = nullptr;
    ZEntityBlueprintFactoryBase* factory = nullptr;
};

// Why a lookup found no entity.
std::string LookupText(const SubEntityLookup& p_Lookup) {
    return p_Lookup.faultStep ? fmt::format("{} {}", p_Lookup.faultStep, FaultText(p_Lookup.faultCode))
                              : std::string("missing");
}

std::string_view BoolText(const std::optional<bool>& p_Value) {
    return p_Value ? (*p_Value ? "true" : "false") : "unreadable";
}

std::string_view FlagName(fr::CrateCoinFlag p_Flag) {
    return p_Flag == fr::CrateCoinFlag::Stash ? "Stash" : "Reward crate";
}

std::string_view ResultText(fr::CrateCoinResult p_Result) {
    switch (p_Result) {
        case fr::CrateCoinResult::Fixed: return "fixed the coin, now a stash item only";
        case fr::CrateCoinResult::AlreadyRight: return "the coin is a stash item only already; nothing written";
        case fr::CrateCoinResult::Unreadable: return "a flag of the coin can't be read; nothing written";
        case fr::CrateCoinResult::PutBack: return "a write didn't take; the coin has the game's values again";
        case fr::CrateCoinResult::Stuck: return "a write didn't take, and the flags don't both read as the game's";
    }

    return "?";
}

// The option's helper: its direct sub-entity made from fr::kCrateOptionTblu. *p_Why says why there is none.
Node FindHelper(const Node& p_Option, std::string* p_Why) {
    int64_t s_Count = 0;

    if (const uint32_t s_Code = ReadSubEntityCount(p_Option.factory, &s_Count)) {
        *p_Why = fmt::format("counting the coin option's sub-entities: {}", FaultText(s_Code));
        return {};
    }

    for (int i = 0; i < s_Count; ++i) {
        Node s_Sub;
        uint64_t s_Rid = 0;
        uint32_t s_Code = ReadSubEntityAt(p_Option.factory, p_Option.entity, i, &s_Sub.entity, &s_Sub.factory);

        if (!s_Code)
            s_Code = ReadFactoryRid(s_Sub.factory, &s_Rid);

        if (s_Code) {
            *p_Why = fmt::format("reading the coin option's sub-entity {}: {}", i, FaultText(s_Code));
            return {};
        }

        if (s_Sub.entity && s_Rid == fr::kCrateOptionTblu)
            return s_Sub;
    }

    *p_Why = fmt::format("no option helper {:016X} among the coin option's {} sub-entities", fr::kCrateOptionTblu,
                         s_Count);
    return {};
}

CoinFlags FindFlags(ZEntitySceneContext* p_Context) {
    CoinFlags s_Out;
    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    ZEntityType** s_Root = nullptr;

    for (size_t i = 0; i < s_Bricks.size(); ++i) {
        if (s_Bricks[i].m_RuntimeResourceID.GetID() == fr::kCoinBrickRid)
            s_Root = s_Bricks[i].m_EntityRef.m_pObj;
    }

    if (!s_Root) {
        s_Out.why = fmt::format("safehouse brick {:016X} not loaded", fr::kCoinBrickRid);
        return s_Out;
    }

    const SubEntityLookup s_Crate = LookUpSubEntity(s_Root, nullptr, fr::kSupplyCrateId);

    if (!s_Crate.entity) {
        s_Out.why = fmt::format("the crate {}: {}", IdText(fr::kSupplyCrateId), LookupText(s_Crate));
        return s_Out;
    }

    Node s_Option;
    const WalkStats s_Walk = VisitEntityTree(
        s_Crate.entity, fr::kCoinBrickRid,
        [&](const VisitedEntity& p_Visit) {
            EntityClassCheck s_Check {};

            // Only the id is used.
            if (CheckEntityClass(p_Visit.entity, "", &s_Check) || !s_Check.hasType ||
                s_Check.id != fr::kCrateCoinOptionId)
                return false;

            s_Option = {p_Visit.entity, p_Visit.factory};
            return true;
        },
        kWalkEntityCap, s_Crate.factory);

    if (s_Walk.faults || s_Walk.matched != 1) {
        s_Out.why = fmt::format("the coin's option {}: {} found among {} entities under the crate{}{}",
                                IdText(fr::kCrateCoinOptionId), s_Walk.matched, s_Walk.visited,
                                s_Walk.faults ? ", the walk faulted" : "",
                                s_Walk.capped ? ", the walk was capped" : "");
        return s_Out;
    }

    const Node s_Helper = FindHelper(s_Option, &s_Out.why);

    if (!s_Helper.entity)
        return s_Out;

    const SubEntityLookup s_Stash = LookUpSubEntity(s_Helper.entity, s_Helper.factory, fr::kCrateStashFlagId);
    const SubEntityLookup s_Reward = LookUpSubEntity(s_Helper.entity, s_Helper.factory, fr::kCrateRewardFlagId);

    if (!s_Stash.entity || !s_Reward.entity) {
        s_Out.why = fmt::format("the coin's flags: Stash {} {}, Reward crate {} {}", IdText(fr::kCrateStashFlagId),
                                s_Stash.entity ? "found" : LookupText(s_Stash), IdText(fr::kCrateRewardFlagId),
                                s_Reward.entity ? "found" : LookupText(s_Reward));
        return s_Out;
    }

    s_Out.stash = s_Stash.entity;
    s_Out.rewardCrate = s_Reward.entity;
    return s_Out;
}

} // namespace

void CrateCoinFix::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    Contained(kTag, "loading stage", [&] { LoadingStage(p_Stage, p_Context); });
}

void CrateCoinFix::LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) {
    std::string_view s_Stage;

    switch (p_Stage) {
        case ESceneLoadingStage::eLoading_SceneStarted: s_Stage = "eLoading_SceneStarted"; break;
        case ESceneLoadingStage::eLoading_ScenePlaying: s_Stage = "eLoading_ScenePlaying"; break;
        default: return;
    }

    if (!m_On || !p_Context)
        return;

    const std::string s_Scene = SceneOf(p_Context);
    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();

    if (!fr::IsFreelancerScene(s_Type) || fr::IsFreelancerMission(s_Type, s_Scene))
        return;

    const CoinFlags s_Flags = FindFlags(p_Context);

    if (!s_Flags.why.empty()) {
        LogTo(fr::LogTopic::Safehouse, "supply crate: {}: {}; nothing written", s_Stage, s_Flags.why);
        return;
    }

    const auto s_Entity = [&](fr::CrateCoinFlag p_Flag) {
        return p_Flag == fr::CrateCoinFlag::Stash ? s_Flags.stash : s_Flags.rewardCrate;
    };
    std::string s_Failed; // the writes the engine refused or that faulted

    const auto s_Read = [&](fr::CrateCoinFlag p_Flag) { return ReadBoolProperty(s_Entity(p_Flag), kValueProperty); };

    const fr::CrateCoinOutcome s_Outcome =
        fr::FixCrateCoin(s_Read, [&](fr::CrateCoinFlag p_Flag, bool p_Value) {
            bool s_Ok = false;
            const uint32_t s_Code = WriteBoolProperty(s_Entity(p_Flag), kValueProperty, p_Value, &s_Ok);

            if (s_Code || !s_Ok)
                s_Failed += fmt::format("; writing {} {}: {}", FlagName(p_Flag), p_Value,
                                        s_Code ? FaultText(s_Code) : std::string("refused"));
        });

    LogTo(fr::LogTopic::Safehouse, "supply crate: {}: {} (Stash {}, now {}; Reward crate {}, now {}){}", s_Stage,
          ResultText(s_Outcome.result), BoolText(s_Outcome.gameStash), BoolText(s_Read(fr::CrateCoinFlag::Stash)),
          BoolText(s_Outcome.gameRewardCrate), BoolText(s_Read(fr::CrateCoinFlag::RewardCrate)), s_Failed);
}
