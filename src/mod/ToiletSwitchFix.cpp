// New York toilet fix (see ToiletSwitchFix.h). Engine reads and writes only through the guarded helpers of EntityWalk.h
// and EntityReads.h.

#include "ToiletSwitchFix.h"

#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "PinIds.h"
#include "Scene.h"
#include "SceneOf.h"

#include <cstring>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

namespace {

constexpr std::string_view kTag = "New York toilet";
constexpr std::string_view kTypeProperty = "m_eEvaluation";
constexpr std::string_view kValueProperty = "m_bValue";
constexpr std::string_view kInputsProperty = "m_aValues";
constexpr std::string_view kTrackedProperty = "m_TriggerEntities";

uintptr_t AddressOf(ZEntityType** p_Entity) {
    return reinterpret_cast<uintptr_t>(p_Entity);
}

// The brick's root entity; empty when the brick isn't loaded.
std::optional<ZEntityType**> FindBrick(const ZEntitySceneContext* p_Context) {
    const auto& s_Bricks = p_Context->m_aLoadedBricks;

    for (size_t i = 0; i < s_Bricks.size(); ++i) {
        if (s_Bricks[i].m_RuntimeResourceID.GetID() == fr::kWaitingRoomBrickRid)
            return s_Bricks[i].m_EntityRef.m_pObj;
    }

    return std::nullopt;
}

// LookUpSubEntity, with a fault added to *p_Faults.
SubEntityLookup LookUp(ZEntityType** p_Parent, ZEntityBlueprintFactoryBase* p_Factory, uint64_t p_Id,
                       std::string* p_Faults) {
    const SubEntityLookup s_Lookup = LookUpSubEntity(p_Parent, p_Factory, p_Id);

    if (s_Lookup.faultStep)
        *p_Faults += fmt::format("; {}: {} {}", IdText(p_Id), s_Lookup.faultStep, FaultText(s_Lookup.faultCode));

    return s_Lookup;
}

fr::ToiletEntityList ReadList(ZEntityType** p_Entity, std::string_view p_Property) {
    const RefArrayRead s_Read = ReadEntityRefArray(p_Entity, p_Property);
    fr::ToiletEntityList s_Out;
    s_Out.why = s_Read.why;

    for (ZEntityType** s_Entity : s_Read.entities)
        s_Out.entities.push_back(AddressOf(s_Entity));

    return s_Out;
}

// The switch's evaluation type; empty with *p_Why when unread.
std::optional<int32_t> ReadType(ZEntityType** p_Operation, std::string* p_Why) {
    const RawRead32 s_Read = ReadPropertyRaw32(ZEntityRef(p_Operation), kTypeProperty);

    switch (s_Read.status) {
        case RawRead32::Status::Ok: break;
        case RawRead32::Status::Missing: *p_Why = "no such property"; return std::nullopt;
        case RawRead32::Status::NotRaw:
            *p_Why = fmt::format("{} bytes, or read through a getter", s_Read.typeSize);
            return std::nullopt;
        case RawRead32::Status::Fault: *p_Why = FaultText(s_Read.faultCode); return std::nullopt;
    }

    int32_t s_Type = 0;
    std::memcpy(&s_Type, &s_Read.bits, sizeof(s_Type));
    return s_Type;
}

} // namespace

void ToiletSwitchFix::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    if (!p_Context || p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
        return;

    Contained(kTag, "scene playing", [&] { ScenePlaying(p_Context); });
}

void ToiletSwitchFix::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] { StopWatching(); });
}

void ToiletSwitchFix::StopWatching() {
    m_PinsOn.store(false, std::memory_order_relaxed);
    std::unique_lock s_Lock(m_Mutex);
    m_Watched = {};
    m_Scene.clear();
}

fr::ToiletValues ToiletSwitchFix::ReadValues(const Entities& p_Entities) {
    const auto s_Read = [](ZEntityType** p_Entity) { return ReadBoolProperty(p_Entity, kValueProperty); };
    return {s_Read(p_Entities.operation), s_Read(p_Entities.enabled), s_Read(p_Entities.reachable),
            s_Read(p_Entities.open)};
}

void ToiletSwitchFix::ScenePlaying(ZEntitySceneContext* p_Context) {
    StopWatching();
    const auto s_PlayingAt = std::chrono::steady_clock::now();
    const std::string s_ScenePath = SceneOf(p_Context);

    if (!fr::IsFreelancerMission(p_Context->m_SceneInitParameters.m_Type.ToStringView(), s_ScenePath)) {
        m_Ours = nullptr;
        return;
    }

    std::string s_Scene = SceneLabelOf(p_Context->m_SceneInitParameters.m_SceneResource.ToStringView());
    const std::optional<ZEntityType**> s_Brick = FindBrick(p_Context);

    if (!s_Brick) {
        m_Ours = nullptr;

        if (fr::ToLower(s_ScenePath).find("mission_raccoon") != std::string::npos)
            LogTo(fr::LogTopic::AiDifficulty,
                  "New York toilet: {}: scenario_raccoon.brick {:016X} isn't loaded; nothing changed", s_Scene,
                  fr::kWaitingRoomBrickRid);

        return;
    }

    // The wiring. From here to the plan, a failure keeps the remembered switch: a later restart can still put it back.
    std::string s_Faults;
    const SubEntityLookup s_Operation = LookUp(*s_Brick, nullptr, fr::kWaitingRoomSwitchId, &s_Faults);
    const SubEntityLookup s_Trigger = LookUp(*s_Brick, nullptr, fr::kWaitingRoomTriggerId, &s_Faults);
    const SubEntityLookup s_Applicant = LookUp(*s_Brick, nullptr, fr::kWaitingRoomApplicantId, &s_Faults);
    const SubEntityLookup s_Toilet = LookUp(*s_Brick, nullptr, fr::kWaitingRoomToiletId, &s_Faults);

    fr::ToiletWiring s_Wiring;
    uint64_t s_Id = 0; // not used: the lookup was by id

    if (const uint32_t s_Code = ReadEntityClassName(s_Operation.entity, s_Wiring.operationClass, &s_Id))
        s_Faults += "; the switch's class: " + FaultText(s_Code);

    s_Wiring.operation = AddressOf(s_Operation.entity);
    s_Wiring.trigger = AddressOf(s_Trigger.entity);
    s_Wiring.applicant = AddressOf(s_Applicant.entity);
    s_Wiring.toilet = AddressOf(s_Toilet.entity);
    s_Wiring.operationInputs = ReadList(s_Operation.entity, kInputsProperty);
    s_Wiring.toiletInputs = ReadList(s_Toilet.entity, kInputsProperty);
    s_Wiring.trackedEntities = ReadList(s_Trigger.entity, kTrackedProperty);

    std::string s_Problem = fr::ToiletWiringProblem(s_Wiring);
    std::optional<int32_t> s_Type;

    if (s_Problem.empty()) {
        std::string s_Why;
        s_Type = ReadType(s_Operation.entity, &s_Why);

        if (!s_Type)
            s_Problem = fmt::format("the switch's {} can't be read ({})", kTypeProperty, s_Why);
    }

    if (!s_Type) {
        LogTo(fr::LogTopic::AiDifficulty, "New York toilet: {}: {}{}; nothing changed", s_Scene, s_Problem, s_Faults);
        return;
    }

    // The sick spot's values, for the log only.
    std::string s_SpotFaults;
    const SubEntityLookup s_Core = LookUp(s_Toilet.entity, s_Toilet.factory, fr::kToiletCoreId, &s_SpotFaults);
    const SubEntityLookup s_Spot = LookUp(s_Core.entity, s_Core.factory, fr::kToiletSickSpotId, &s_SpotFaults);
    const Entities s_Entities {
        s_Operation.entity,
        LookUp(s_Spot.entity, s_Spot.factory, fr::kSpotEnabledId, &s_SpotFaults).entity,
        LookUp(s_Spot.entity, s_Spot.factory, fr::kSpotReachableId, &s_SpotFaults).entity,
        LookUp(s_Spot.entity, s_Spot.factory, fr::kSpotOpenId, &s_SpotFaults).entity,
    };

    fr::ToiletLoadReport s_Report;
    s_Report.typeBefore = *s_Type;
    s_Report.typeAfter = s_Type;
    s_Report.before = ReadValues(s_Entities);
    s_Report.action = fr::PlanToiletSwitch(m_On, *s_Type, m_Ours == s_Operation.entity);

    if (const std::optional<int32_t> s_Write = fr::ToiletTypeToWrite(s_Report.action)) {
        // Nothing is watched and m_Mutex isn't held here (see ToiletSwitchFix.h).
        bool s_Ok = false;
        const uint32_t s_Code = WriteBoolOperationType(s_Operation.entity, kTypeProperty, *s_Write, &s_Ok);
        std::string s_Why; // the report says "can't be read back"
        s_Report.typeAfter = ReadType(s_Operation.entity, &s_Why);
        m_Ours = fr::ToiletFixIsOurs(s_Report.action, s_Report.typeAfter) ? s_Operation.entity : nullptr;

        if (s_Code)
            s_Report.writeFailure = FaultText(s_Code);
        else if (!s_Ok)
            s_Report.writeFailure = "refused";
    }
    else {
        m_Ours = fr::ToiletFixIsOurs(s_Report.action, s_Report.typeAfter) ? s_Operation.entity : nullptr;
    }

    s_Report.now = ReadValues(s_Entities);

    const bool s_CanWatch = s_Entities.enabled && s_Entities.reachable && s_Entities.open;

    if (!s_CanWatch)
        s_Report.unwatched = fmt::format("its sick spot's values: Enabled {}, Reachable {}, Enabled and reachable {}{}",
                                         s_Entities.enabled ? "found" : "missing",
                                         s_Entities.reachable ? "found" : "missing",
                                         s_Entities.open ? "found" : "missing", s_SpotFaults);

    LogTo(fr::LogTopic::AiDifficulty, "New York toilet: {}: {}", s_Scene, fr::ToiletLoadText(s_Report));

    if (!s_CanWatch)
        return;

    std::unique_lock s_Lock(m_Mutex);
    m_Watched = s_Entities;
    m_Scene = std::move(s_Scene);
    m_PlayingAt = s_PlayingAt;
    m_PlayLines.store(0, std::memory_order_relaxed);
    m_PinsOn.store(true, std::memory_order_relaxed);
}

void ToiletSwitchFix::OnOutputPin(const ZEntityRef& p_Entity, uint32_t p_PinId) noexcept {
    if (p_PinId != fr::kPinOnTrue && p_PinId != fr::kPinOnFalse)
        return;

    Contained(kTag, "output pin", [&] {
        std::shared_lock s_Lock(m_Mutex);

        if (!m_Watched.open || p_Entity.m_pObj != m_Watched.open)
            return;

        const uint32_t s_Line = m_PlayLines.fetch_add(1, std::memory_order_relaxed) + 1;

        if (s_Line > fr::kToiletMaxPlayLines)
            return;

        // The spot's inputs were set before it worked its own value out, so these are current.
        const double s_Seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_PlayingAt).count();
        std::string s_Why; // the line shows "?" for the applicant
        const std::optional<int32_t> s_Type = ReadType(m_Watched.operation, &s_Why);
        LogTo(fr::LogTopic::AiDifficulty, "New York toilet: {}: {}", m_Scene,
              fr::ToiletPlayText(p_PinId == fr::kPinOnTrue, s_Seconds, s_Type, ReadValues(m_Watched),
                                 s_Line == fr::kToiletMaxPlayLines));
    });
}
