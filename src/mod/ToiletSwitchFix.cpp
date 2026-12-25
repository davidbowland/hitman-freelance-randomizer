// New York toilet fix (see ToiletSwitchFix.h). Engine reads and writes only through the guarded helpers of EntityWalk.h
// and EntityReads.h.

#include "ToiletSwitchFix.h"

#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "Scene.h"
#include "SceneOf.h"
#include "ToiletSwitch.h"

#include <cstring>
#include <optional>
#include <string>
#include <vector>

namespace {

constexpr std::string_view kTypeProperty = "m_eEvaluation";

std::optional<int32_t> ReadType(ZEntityType** p_Switch) {
    const RawRead32 s_Read = ReadPropertyRaw32(ZEntityRef(p_Switch), kTypeProperty);

    if (s_Read.status != RawRead32::Status::Ok)
        return std::nullopt;

    int32_t s_Type = 0;
    std::memcpy(&s_Type, &s_Read.bits, sizeof(s_Type));
    return s_Type;
}

// The type and value, for the log.
std::string StateText(ZEntityType** p_Switch) {
    const std::optional<int32_t> s_Type = ReadType(p_Switch);
    const std::optional<bool> s_Value = ReadBoolProperty(p_Switch, "m_bValue");
    const std::string s_TypeText = !s_Type                         ? "unread"
                                   : *s_Type == fr::kOperationAll  ? "ALL"
                                   : *s_Type == fr::kOperationNone ? "NONE"
                                                                   : std::to_string(*s_Type);
    return fmt::format("type {}, switch {}", s_TypeText, !s_Value ? "unread" : *s_Value ? "on" : "off");
}

void SetSwitch(ZEntitySceneContext* p_Context, ZEntityType** p_Brick, bool p_On) {
    const std::string s_Scene = SceneLabelOf(p_Context->m_SceneInitParameters.m_SceneResource.ToStringView());
    ZEntityType** const s_Switch = LookUpSubEntity(p_Brick, nullptr, fr::kToiletSwitchId).entity;
    ZEntityType** const s_Trigger = LookUpSubEntity(p_Brick, nullptr, fr::kApplicantInBathroomTriggerId).entity;

    std::string s_Class;
    uint64_t s_Id = 0; // not used: the lookup was by id
    ReadEntityClassName(s_Switch, s_Class, &s_Id);
    const RefArrayRead s_Read = ReadEntityRefArray(s_Switch, "m_aValues");
    std::vector<uintptr_t> s_Inputs;

    for (ZEntityType** s_Input : s_Read.entities)
        s_Inputs.push_back(reinterpret_cast<uintptr_t>(s_Input));

    if (!s_Read.why.empty() || !fr::ToiletSwitchAsExpected(s_Class, s_Inputs, reinterpret_cast<uintptr_t>(s_Trigger))) {
        LogTo(fr::LogTopic::AiDifficulty,
              "New York toilet: {}: not as expected, nothing changed: switch {}, class \"{}\", trigger {}, {} inputs, "
              "first {} {}",
              s_Scene, s_Switch ? "found" : "missing", s_Class, s_Trigger ? "found" : "missing", s_Inputs.size(),
              s_Inputs.empty() ? "none" : EntityText(s_Read.entities.front()), s_Read.why);
        return;
    }

    const std::string s_Before = StateText(s_Switch);
    const std::optional<int32_t> s_Type = ReadType(s_Switch);
    const std::optional<int32_t> s_Write = s_Type ? fr::ToiletSwitchTypeToWrite(p_On, *s_Type) : std::nullopt;

    if (!s_Write) {
        LogTo(fr::LogTopic::AiDifficulty, "New York toilet: {}: setting {}, nothing changed: {}", s_Scene,
              p_On ? "on" : "off", s_Before);
        return;
    }

    bool s_Ok = false;
    const uint32_t s_Fault = WriteBoolOperationType(s_Switch, kTypeProperty, *s_Write, &s_Ok);
    LogTo(fr::LogTopic::AiDifficulty, "New York toilet: {}: setting {}: {} -> {}{}", s_Scene, p_On ? "on" : "off",
          s_Before, StateText(s_Switch),
          s_Ok ? "" : "; the write failed: " + (s_Fault ? FaultText(s_Fault) : std::string("refused")));
}

} // namespace

void FixToiletSwitch(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context, bool p_On) noexcept {
    if (!p_Context || p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
        return;

    Contained("New York toilet", "scene playing", [&] {
        if (!fr::IsFreelancerMission(p_Context->m_SceneInitParameters.m_Type.ToStringView(), SceneOf(p_Context)))
            return;

        const auto& s_Bricks = p_Context->m_aLoadedBricks;

        for (size_t i = 0; i < s_Bricks.size(); ++i) {
            if (s_Bricks[i].m_RuntimeResourceID.GetID() == fr::kNewYorkScenarioBrickRid)
                return SetSwitch(p_Context, s_Bricks[i].m_EntityRef.m_pObj, p_On);
        }
    });
}
