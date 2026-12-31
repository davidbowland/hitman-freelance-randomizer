// Showdown selection (see ShowdownSelect.h). Engine reads and signals only through the guarded helpers of EntityWalk.h,
// EntityReads.h and Guard.h.

#include "ShowdownSelect.h"

#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "Guard.h"
#include "ModLog.h"
#include "PinIds.h"
#include "QolGameIds.h" // fr::kSafehouseBrickRid, fr::kShowdownActiveId, fr::kLeaderCorneredStateActiveId
#include "QolLogTopics.h"
#include "Scene.h"
#include "SceneOf.h"

#include <cstddef>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kTag = "showdown select";
constexpr std::string_view kValueProperty = "m_bValue";
constexpr std::string_view kDestinationProperty = "m_destination";

constexpr double kPollSeconds = 0.25;

// Changes of the four values logged in one visit.
constexpr int kMaxLoggedChanges = 20;

// Far more locations than the campaign has (19).
constexpr size_t kMaxTerritories = 256;

// Why a lookup found no entity.
std::string LookupText(const SubEntityLookup& p_Lookup) {
    return p_Lookup.faultStep ? fmt::format("{} {}", p_Lookup.faultStep, FaultText(p_Lookup.faultCode))
                              : std::string("missing");
}

std::string_view BoolText(const std::optional<bool>& p_Value) {
    return p_Value ? (*p_Value ? "true" : "false") : "unreadable";
}

std::string ReadingText(const fr::ShowdownReading& p_Reading) {
    return fmt::format("data loaded {}, showdown active {}, a location selected {}, map open {}",
                       BoolText(p_Reading.dataLoaded), BoolText(p_Reading.showdownActive),
                       BoolText(p_Reading.anySelected), BoolText(p_Reading.mapOpen));
}

// An entity's m_destination (EDestination), or why it can't be read.
struct Destination {
    std::optional<int32_t> number;
    std::string why;
};

Destination ReadDestination(ZEntityType** p_Entity) {
    const RawRead32 s_Read = ReadPropertyRaw32(ZEntityRef(p_Entity), kDestinationProperty);

    switch (s_Read.status) {
        case RawRead32::Status::Ok: return {static_cast<int32_t>(s_Read.bits), {}};
        case RawRead32::Status::Missing: return {std::nullopt, "no m_destination"};
        case RawRead32::Status::NotRaw:
            return {std::nullopt, fmt::format("m_destination isn't a plain 4-byte value (size {})", s_Read.typeSize)};
        case RawRead32::Status::Fault: break;
    }

    return {std::nullopt, fmt::format("m_destination {}", FaultText(s_Read.faultCode))};
}

} // namespace

void ShowdownSelect::OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    Contained(kTag, "loading stage", [&] { LoadingStage(p_Stage, p_Context); });
}

void ShowdownSelect::LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) {
    if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded)
        m_Visit.reset();

    // One selector per visit.
    if (p_Stage != ESceneLoadingStage::eLoading_ScenePlaying || m_Visit || !m_On || !p_Context)
        return;

    const std::string s_Scene = SceneOf(p_Context);
    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();

    if (fr::IsFreelancerScene(s_Type) && !fr::IsFreelancerMission(s_Type, s_Scene))
        Find(p_Context);
}

void ShowdownSelect::Find(ZEntitySceneContext* p_Context) {
    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    ZEntityType** s_Root = nullptr;

    for (size_t i = 0; i < s_Bricks.size(); ++i) {
        if (s_Bricks[i].m_RuntimeResourceID.GetID() == fr::kSafehouseBrickRid)
            s_Root = s_Bricks[i].m_EntityRef.m_pObj;
    }

    if (!s_Root) {
        LogTo(fr::topics::Safehouse, "showdown select: safehouse brick {:016X} not loaded; nothing is selected",
              fr::kSafehouseBrickRid);
        return;
    }

    std::string s_Missing;
    const auto s_Find = [&s_Missing](ZEntityType** p_Parent, ZEntityBlueprintFactoryBase* p_Factory, uint64_t p_Id,
                                     std::string_view p_Name) {
        const SubEntityLookup s_Lookup = LookUpSubEntity(p_Parent, p_Factory, p_Id);

        if (!s_Lookup.entity)
            s_Missing += fmt::format("; {} {}: {}", p_Name, IdText(p_Id), LookupText(s_Lookup));

        return s_Lookup;
    };

    Visit s_Visit;
    s_Visit.dataLoaded = s_Find(s_Root, nullptr, fr::kAllMissionDataLoadedId, "AllMissionDataLoaded").entity;
    s_Visit.showdownActive = s_Find(s_Root, nullptr, fr::kShowdownActiveId, "Showdown_Active").entity;
    s_Visit.anySelected = s_Find(s_Root, nullptr, fr::kAnyDestinationSetId, "AnyDestinationSet").entity;
    s_Visit.campaign = s_Find(s_Root, nullptr, fr::kCampaignStatusId, "CampaignStatus").entity;
    s_Visit.showdownState =
        s_Find(s_Root, nullptr, fr::kLeaderCorneredStateActiveId, "VBB_LeaderCorneredStateActive").entity;

    const SubEntityLookup s_Map = s_Find(s_Root, nullptr, fr::kWorldMapId, "the map");
    s_Visit.map = s_Map.entity;
    s_Visit.mapFactory = s_Map.factory;

    if (s_Visit.map)
        s_Visit.mapOpen =
            s_Find(s_Visit.map, s_Visit.mapFactory, fr::kWorldMapOpenId, "IsOpenOrOpening WorldMap").entity;

    if (!s_Missing.empty()) {
        LogTo(fr::topics::Safehouse, "showdown select: not everything was found, so nothing is selected this visit{}",
              s_Missing);
        return;
    }

    LogTo(fr::topics::Safehouse, "showdown select: found everything; watching for the showdown");
    m_Visit = s_Visit;
}

void ShowdownSelect::Tick(double p_Dt) noexcept {
    if (!m_Visit || !m_Visit->running)
        return;

    m_Visit->sincePoll += p_Dt;

    if (m_Visit->sincePoll < kPollSeconds)
        return;

    const double s_Seconds = m_Visit->sincePoll;
    m_Visit->sincePoll = 0.0;

    // A failure is logged once: nothing more is done this visit.
    if (!Contained(kTag, "tick", [&] { Poll(*m_Visit, s_Seconds); }))
        m_Visit->running = false;
}

void ShowdownSelect::Poll(Visit& p_Visit, double p_Seconds) {
    const fr::ShowdownReading s_Reading {
        ReadBoolProperty(p_Visit.dataLoaded, kValueProperty), ReadBoolProperty(p_Visit.showdownActive, kValueProperty),
        ReadBoolProperty(p_Visit.anySelected, kValueProperty), ReadBoolProperty(p_Visit.mapOpen, kValueProperty)};
    LogChange(p_Visit, s_Reading);

    const fr::ShowdownStep s_Step = p_Visit.selector.Next(s_Reading, p_Seconds);

    // Before acting, so a throw or a fault below can't lead to a second act.
    if (p_Visit.selector.Done())
        p_Visit.running = false;

    switch (s_Step) {
        case fr::ShowdownStep::None: return;
        case fr::ShowdownStep::Select: Select(p_Visit); return;
        case fr::ShowdownStep::ShowState: ShowState(p_Visit); return;
        case fr::ShowdownStep::AlreadySelected:
            LogTo(fr::topics::Safehouse, "showdown select: the showdown is selected already; left alone this visit");
            return;
        case fr::ShowdownStep::NotTaken:
            LogTo(fr::topics::Safehouse,
                  "showdown select: the game shows no selection {} s after the signal; the showdown state isn't set, "
                  "nothing more this visit",
                  fr::kShowdownConfirmSeconds);
            return;
        case fr::ShowdownStep::Unreadable:
            LogTo(fr::topics::Safehouse, "showdown select: a value can't be read ({}); nothing more this visit",
                  ReadingText(s_Reading));
            return;
    }
}

void ShowdownSelect::LogChange(Visit& p_Visit, const fr::ShowdownReading& p_Reading) {
    if (p_Visit.logged == p_Reading || p_Visit.changesLogged >= kMaxLoggedChanges)
        return;

    p_Visit.logged = p_Reading;
    ++p_Visit.changesLogged;
    LogTo(fr::topics::Safehouse, "showdown select: {}{}", ReadingText(p_Reading),
          p_Visit.changesLogged == kMaxLoggedChanges ? "; later changes this visit aren't logged" : "");
}

ShowdownSelect::Target ShowdownSelect::FindTarget(const Visit& p_Visit) {
    Target s_Out;
    const RefArrayRead s_Territories = ReadEntityRefArray(p_Visit.campaign, "m_territories", kMaxTerritories);

    if (!s_Territories.why.empty()) {
        s_Out.why = fmt::format("CampaignStatus m_territories: {}", s_Territories.why);
        return s_Out;
    }

    // Which locations are the showdown.
    std::vector<std::optional<bool>> s_Hot;
    std::string s_Unreadable; // the first one
    size_t s_HotCount = 0;
    size_t s_UnreadableCount = 0;

    for (size_t i = 0; i < s_Territories.entities.size(); ++i) {
        const RefRead s_Ref = ReadEntityRefProperty(s_Territories.entities[i], "m_isHotMission");
        const std::optional<bool> s_Value =
            s_Ref.why.empty() ? ReadBoolProperty(s_Ref.entity, kValueProperty) : std::nullopt;
        s_Hot.push_back(s_Value);
        s_HotCount += s_Value.value_or(false);

        if (!s_Value && s_UnreadableCount++ == 0)
            s_Unreadable = fmt::format("; the first unreadable is entry {}, {}: m_isHotMission {}", i,
                                       EntityText(s_Territories.entities[i]),
                                       !s_Ref.why.empty() ? s_Ref.why
                                       : s_Ref.entity     ? "has no readable m_bValue"
                                                          : "is empty");
    }

    const std::optional<size_t> s_Index = fr::OnlyShowdown(s_Hot);

    if (!s_Index) {
        s_Out.why = fmt::format("of {} locations, {} are the showdown and {} can't be read{}", s_Hot.size(), s_HotCount,
                                s_UnreadableCount, s_Unreadable);
        return s_Out;
    }

    const Destination s_Wanted = ReadDestination(s_Territories.entities[*s_Index]);

    if (!s_Wanted.number) {
        s_Out.why = fmt::format("the showdown's location, entry {} of {}: {}", *s_Index, s_Hot.size(), s_Wanted.why);
        return s_Out;
    }

    // Its transmitter in the map.
    size_t s_Matches = 0;
    std::string s_BadTransmitter; // the first one that can't be read

    const WalkStats s_Walk = VisitEntityTree(
        p_Visit.map, fr::kSafehouseBrickRid,
        [&](const VisitedEntity& p_Entity) {
            EntityClassCheck s_Check {};

            // Only the id is used.
            if (CheckEntityClass(p_Entity.entity, "", &s_Check) || !s_Check.hasType ||
                s_Check.id != fr::kTravelTransmitterId)
                return false;

            const Destination s_Destination = ReadDestination(p_Entity.entity);

            if (!s_Destination.number && s_BadTransmitter.empty())
                s_BadTransmitter = s_Destination.why;

            if (s_Destination.number == s_Wanted.number) {
                ++s_Matches;
                s_Out.transmitter = p_Entity.entity;
            }

            return true;
        },
        kWalkEntityCap, p_Visit.mapFactory);

    s_Out.what = fmt::format("destination {} (entry {} of {}), {} of the map's {} transmitters match", *s_Wanted.number,
                             *s_Index, s_Hot.size(), s_Matches, s_Walk.matched);

    if (s_Walk.faults || s_Walk.capped || !s_BadTransmitter.empty() || s_Matches != 1) {
        s_Out.transmitter = nullptr;
        s_Out.why = fmt::format("{}, {} entities walked{}{}{}", s_Out.what, s_Walk.visited,
                                s_Walk.faults ? ", the walk faulted" : "", s_Walk.capped ? ", the walk was capped" : "",
                                s_BadTransmitter.empty() ? "" : ", one can't be read: " + s_BadTransmitter);
    }

    return s_Out;
}

void ShowdownSelect::Select(Visit& p_Visit) {
    const Target s_Target = FindTarget(p_Visit);

    if (!s_Target.transmitter) {
        p_Visit.running = false;
        LogTo(fr::topics::Safehouse, "showdown select: {}; nothing is selected this visit", s_Target.why);
        return;
    }

    if (const uint32_t s_Code = SendInputPin(s_Target.transmitter, fr::kPinSetTravelDestination, true)) {
        p_Visit.running = false;
        LogTo(fr::topics::Safehouse, "showdown select: {}; SetTravelDestination: {}; nothing more this visit",
              s_Target.what, FaultText(s_Code));
        return;
    }

    LogTo(fr::topics::Safehouse, "showdown select: {}; sent SetTravelDestination", s_Target.what);
}

void ShowdownSelect::ShowState(const Visit& p_Visit) {
    if (const uint32_t s_Code = SendInputPin(p_Visit.showdownState, fr::kPinSetTrue))
        LogTo(fr::topics::Safehouse,
              "showdown select: the showdown is selected, but setting the safehouse's showdown state: {}",
              FaultText(s_Code));
    else
        LogTo(fr::topics::Safehouse, "showdown select: the showdown is selected; sent the safehouse's showdown state");
}

void ShowdownSelect::Restore(const char* p_Why) noexcept {
    Contained(kTag, "disarm", [&] {
        if (m_Visit && m_Visit->running)
            LogTo(fr::topics::Safehouse, "showdown select: {}: no longer watching", p_Why);
    });

    m_Visit.reset();
}
