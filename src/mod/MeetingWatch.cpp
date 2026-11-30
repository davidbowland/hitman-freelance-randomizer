// The meeting watch (see MeetingWatch.h): logging, and the Arrange Meeting
// fallback (arrange_meeting_fix). Every raw engine read follows the guard
// pattern in Guard.h.

#include "MeetingWatch.h"

#include "ActorReads.h"
#include "BlueprintRead.h"
#include "EngineText.h"
#include "EntityReads.h" // PositionText
#include "EntityWalk.h"
#include "Guard.h"
#include "JsonScan.h" // fr::RedactJson
#include "LogTopics.h"
#include "Merces.h" // fr::JsonEventName, fr::OneLine
#include "ModLog.h"
#include "ObjectValue.h"
#include "PinIds.h"
#include "Scene.h" // fr::IsFreelancerMission
#include "SceneKinds.h"
#include "SceneOf.h"

#include "../core/Guid.h"
#include "../core/LootMerces.h" // fr::JsonStringField

#include <Globals.h>

#include <Glacier/Hash.h>
#include <Glacier/ZActor.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZTypeRegistry.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::string_view kTag = "meeting watch";
constexpr size_t kMaxDumpBricks = 512;

struct PinName {
    uint32_t id;
    std::string_view name;
};

// Pin names seen on the chain's entities (the TBLU's connections) and the
// usual ones of their classes; any other is logged by its id.
constexpr std::string_view kPinNames[] = {
    "EventReceived",
    "TransmitEvent",
    "Poll",
    "PollTrue",
    "PollFalse",
    "TimeOut",
    "Trigger",
    "In",
    "Out",
    "Send",
    "SetValue",
    "GetValue",
    "OnValue",
    "OnChanged",
    "OnChange",
    "ValueChanged",
    "Increment",
    "Decrement",
    "Reset",
    "Start",
    "Stop",
    "Pause",
    "Resume",
    "OnTrue",
    "OnFalse",
    "SetTrue",
    "SetFalse",
    "OnGetIActor",
    "SetIActor",
    "GetIActor",
    "Activate",
    "Deactivate",
    "Enable",
    "Disable",
    "Done",
    "Completed",
    "OnStart",
    "OnStarted",
    "OnEnd",
    "OnStopped",
    "OnDone",
    "OnEqual",
    "OnNotEqual",
    "OnLess",
    "OnGreater",
    "OnLessOrEqual",
    "OnGreaterOrEqual",
    "Evaluate",
    "OnEvaluate",
    "Clear",
    "Add",
    "Remove",
    "Show",
    "Hide",
    "Play",
    "Fire",
    "EventOccurred",
    "Keyword",
    "GetKeyword",
    "Value",
    "OnSet",
    "Set",
    "Get",
    "Check",
    "OnCheck",
    "Speak",
    "OnSpeakDone",
    "OnDialogEnd",
    "OnDialogStart",
    "Out01",
    "Out02",
    "Out03",
    "Out04",
    "Out05",
    "Out06",
    "Enabled",
    "Started",
    "Triggered",
    "Placed",
    "Place",
    "PhoneIcon",
    "PhoneStarted",
    "SuccessfulActivation",
    "SetSignal",
    "SetValueSignal",
    "Signal",
    "SetPosition",
    "SetMode",
    "AddActor",
    "Break",
    "Detach",
    "Input",
    "True",
    "TurnOff",
    "AmbienceStart",
    "OnAlive",
    "OnDead",
    "OnDeadOrHidden",
    "OnBodyHidden",
    "OnPacified",
    "OnEquip",
    "OnUnEquip",
    "DisablePickupItem",
    "OnTimeOut",
    "OnTimeout",
    "Timeout",
    "Terminate",
    "OnTerminated",
    "OnReachable",
    "OnUnreachable",
    "Reached",
    "OnReached",
    "OnConditionTrue",
    "OnConditionFalse",
    "OnActivated",
    "OnDeactivated",
    "SendEvent",
    "OnEvent",
};

// The table index of a watched entity id (FindMeetingEntity's place).
size_t MeetingIndex(uint64_t p_Id) {
    const auto s_Entities = fr::MeetingWatchEntities();

    for (size_t i = 0; i < s_Entities.size(); ++i) {
        if (s_Entities[i].id == p_Id)
            return i;
    }

    return s_Entities.size();
}

__declspec(noinline) void TypeIdOf(const ZEntityType* p_Type, uint64_t* p_Out) {
    *p_Out = p_Type ? p_Type->m_nEntityID : 0;
}

__declspec(noinline) DWORD SafeTypeId(const ZEntityType* p_Type, uint64_t* p_Out) {
    DWORD s_Code = 0;

    __try {
        TypeIdOf(p_Type, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// The Objective's GUID property, read raw and guarded.
std::string ObjectiveGuidText(ZEntityType** p_Entity) {
    const PropertyLocation s_Location = LocatePropertyById(p_Entity, fr::kMeetingObjectiveGuidProperty);

    if (s_Location.status == PropertyLocation::Status::Fault)
        return FaultText(s_Location.faultCode);

    if (s_Location.status != PropertyLocation::Status::Ok || s_Location.typeSize != sizeof(fr::Guid))
        return fmt::format("GUID property not raw ({})",
                           s_Location.status == PropertyLocation::Status::Missing ? "missing" : s_Location.typeName);

    fr::Guid s_Guid {};

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, &s_Guid, sizeof(s_Guid)))
        return FaultText(s_Code);

    return fr::FormatGuid(s_Guid);
}

std::string PinText(uint32_t p_Pin) {
    for (const std::string_view s_Name : kPinNames) {
        if (Hash::Crc32(s_Name.data(), s_Name.size()) == p_Pin)
            return std::string(s_Name);
    }

    return fmt::format("pin {:08x}", p_Pin);
}

// "hh:mm:ss.mmm", local time.
std::string WallText() {
    SYSTEMTIME s_Time {};
    GetLocalTime(&s_Time);
    return fmt::format("{:02}:{:02}:{:02}.{:03}", s_Time.wHour, s_Time.wMinute, s_Time.wSecond, s_Time.wMilliseconds);
}

// The payload's type and value, and the entity (and actor) it refers to when
// it carries an entity reference (ZEntityRef, TEntityRef<...>).
std::string PayloadText(const ZObjectRef& p_Data, const STypeID* p_ActorType) {
    ObjectValue s_Value {};

    if (const DWORD s_Code = SafeReadObjectValue(&p_Data, &s_Value))
        return FaultText(s_Code);

    std::string s_Text = FormatObjectValue(s_Value);

    if (!std::string_view(s_Value.typeName).contains("EntityRef"))
        return s_Text;

    PinPayload s_Payload;

    if (const uint32_t s_Code = ReadPinPayload(p_Data, &s_Payload))
        return s_Text + " " + FaultText(s_Code);

    ZEntityType** s_Entity = nullptr;

    if (!s_Payload.data)
        return s_Text + " (no data)";

    if (const uint32_t s_Code =
            ReadEngineBytes(reinterpret_cast<uintptr_t>(s_Payload.data), &s_Entity, sizeof(s_Entity)))
        return s_Text + " " + FaultText(s_Code);

    if (!s_Entity)
        return s_Text + " -> <none>";

    s_Text += " -> " + EntityText(s_Entity) + " " + PositionText(s_Entity);

    if (!p_ActorType)
        return s_Text;

    void* s_Actor = nullptr;

    if (const DWORD s_Code = SafeInterface(s_Entity, p_ActorType, &s_Actor))
        return s_Text + " actor " + FaultText(s_Code);

    if (!s_Actor)
        return s_Text + " (not an actor)";

    NameOut s_Name {};

    if (const DWORD s_Code = SafeActorName(static_cast<const ZActor*>(s_Actor), &s_Name))
        return s_Text + " actor " + FaultText(s_Code);

    return s_Text + fmt::format(" actor \"{}\"", s_Name.text);
}

std::string SlotText(ZEntityType** p_Entity) {
    if (!p_Entity)
        return "not found";

    const RawRead32 s_Read = ReadPropertyRaw32(ZEntityRef(p_Entity), "m_nValue");

    switch (s_Read.status) {
        case RawRead32::Status::Ok: return fmt::format("m_nValue {}", std::bit_cast<int32_t>(s_Read.bits));
        case RawRead32::Status::Missing: return "no m_nValue";
        case RawRead32::Status::NotRaw: return "m_nValue not raw";
        case RawRead32::Status::Fault: return "m_nValue " + FaultText(s_Read.faultCode);
    }

    return "?";
}

std::string GuidList(const std::vector<std::string>& p_Items) {
    std::string s_Text;

    for (const std::string& s_Item : p_Items)
        s_Text += (s_Text.empty() ? "" : "; ") + s_Item;

    return s_Text;
}

// An entity's m_bValue (a ValueBool or a ValueBool_Operation), read raw.
std::string BoolText(ZEntityType** p_Entity) {
    if (!p_Entity)
        return "not found";

    const PropertyLocation s_Location = LocateProperty(p_Entity, "m_bValue");

    switch (s_Location.status) {
        case PropertyLocation::Status::Ok: break;
        case PropertyLocation::Status::Missing: return "no m_bValue";
        case PropertyLocation::Status::HasGetter: return "m_bValue has a getter";
        case PropertyLocation::Status::Fault: return "m_bValue " + FaultText(s_Location.faultCode);
    }

    if (s_Location.typeSize != 1)
        return fmt::format("m_bValue is {} bytes", s_Location.typeSize);

    uint8_t s_Byte = 0;

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, &s_Byte, 1))
        return "m_bValue " + FaultText(s_Code);

    return s_Byte ? "m_bValue true" : "m_bValue false";
}

// An entity's raw properties of at most 4 bytes ("m_bEnabled=true, m_nX=3"; at most p_Max), for entities
// whose state's property names are not known (HeroReachableCondition, the ValueBool_Operation's mode).
std::string SmallPropertiesText(ZEntityType** p_Entity, size_t p_Max) {
    if (!p_Entity)
        return "not found";

    const EntityPropertyTable s_Table = ListEntityProperties(p_Entity, 64);
    std::string s_Text;
    size_t s_Count = 0;

    for (const TableProperty& s_Property : s_Table.properties) {
        if (s_Property.hasGetter || s_Property.byteCount == 0 || s_Property.typeSize == 0 || s_Property.typeSize > 4)
            continue;

        if (s_Count++ >= p_Max) {
            s_Text += ", ...";
            break;
        }

        const std::string_view s_Type = s_Property.typeName;
        std::string s_Value;

        if (s_Property.typeSize == 1 && s_Type == "bool") {
            s_Value = s_Property.bytes[0] ? "true" : "false";
        }
        else if (s_Property.typeSize == 4 && s_Type == "float32") {
            float s_Float = 0.0f;
            std::memcpy(&s_Float, s_Property.bytes, sizeof(s_Float));
            s_Value = fmt::format("{}", s_Float);
        }
        else {
            uint32_t s_Bits = 0;
            std::memcpy(&s_Bits, s_Property.bytes, std::min<size_t>(s_Property.byteCount, sizeof(s_Bits)));
            s_Value = fmt::format("{} ({})", std::bit_cast<int32_t>(s_Bits), s_Type);
        }

        s_Text += fmt::format("{}{}={}", s_Text.empty() ? "" : ", ", s_Property.name, s_Value);
    }

    if (s_Table.faultCode)
        s_Text += (s_Text.empty() ? "" : "; ") + std::string("listing ") + FaultText(s_Table.faultCode);

    return s_Text.empty() ? std::string("no small raw properties") : s_Text;
}

// The entity's owner (GetOwningEntity, else its logical parent), or null.
ZEntityType** OwnerOf(ZEntityType** p_Entity) {
    ZEntityType** s_Owner = nullptr;

    if (SafeOwning(p_Entity, &s_Owner) == 0 && s_Owner && s_Owner != p_Entity)
        return s_Owner;

    s_Owner = nullptr;

    if (ReadLogicalParent(p_Entity, &s_Owner) == 0 && s_Owner != p_Entity)
        return s_Owner;

    return nullptr;
}

} // namespace

ZEntityType** MeetingWatch::Phone::Entity(uint64_t p_Id) const {
    const size_t i = MeetingIndex(p_Id);
    return i < entities.size() ? entities[i] : nullptr;
}

void MeetingWatch::SetSources(ObjectiveSource p_Objective, ContextSource p_Context) {
    m_Objective = std::move(p_Objective);
    m_Context = std::move(p_Context);
}

bool MeetingWatch::Wanted() {
    return fr::LogTopicOn(fr::LogTopic::PrestigeCards);
}

bool MeetingWatch::TakeLine(std::atomic<size_t>& p_Count, size_t p_Max, const char* p_What) {
    const size_t s_Line = p_Count.fetch_add(1, std::memory_order_relaxed) + 1;

    if (s_Line == p_Max + 1)
        LogTo(fr::LogTopic::PrestigeCards, "meeting watch: {} {} lines logged this load; further ones are not logged",
              p_Max, p_What);

    return s_Line <= p_Max;
}

// --- Load ---

void MeetingWatch::OnLoadScene(const std::string& p_Scene, bool p_IsMission) noexcept {
    Contained(kTag, "load scene", [&] {
        m_CaptureOn.store(false, std::memory_order_relaxed);
        {
            std::lock_guard s_Lock(m_CaptureMutex);
            m_Captured.clear();
            m_CapturedBlueprints = 0;
            m_CapturedMatches = 0;
            m_CaptureFaults = 0;
        }
        m_Dumped = false;

        const std::string s_Scene = SceneOf(p_Scene);

        if (!Wanted() || !p_IsMission || !fr::IsShowdownScene(s_Scene))
            return;

        const std::optional<int32_t> s_Objective = m_Objective ? m_Objective() : std::nullopt;

        LogTo(fr::LogTopic::PrestigeCards, "meeting watch: LoadScene {} (showdown): prestige {}{}", s_Scene,
              fr::MeetingObjectiveText(s_Objective),
              s_Objective == fr::kArrangeMeetingObjective
                  ? "; copying the meeting names of the blueprints built during this load"
                  : "");

        if (s_Objective == fr::kArrangeMeetingObjective)
            m_CaptureOn.store(true, std::memory_order_release);
    });
}

void MeetingWatch::OnBlueprintBuilt(const STemplateEntityBlueprint* p_Blueprint) noexcept {
    if (!p_Blueprint || !m_CaptureOn.load(std::memory_order_acquire))
        return;

    Contained(kTag, "blueprint", [&] {
        size_t s_Number = 0;
        {
            std::lock_guard s_Lock(m_CaptureMutex);

            if (m_CapturedBlueprints >= kMaxCapturedBlueprints || m_Captured.size() >= kMaxDumpLines)
                return;

            s_Number = ++m_CapturedBlueprints;
        }

        std::string s_Why;
        const std::optional<fr::BriefingGraph> s_Graph = CopyBriefingGraph(p_Blueprint, &s_Why);

        if (!s_Graph) {
            std::lock_guard s_Lock(m_CaptureMutex);
            ++m_CaptureFaults;
            return;
        }

        size_t s_Matched = 0;
        const std::vector<std::string> s_Lines = fr::MeetingGraphLines(*s_Graph, kMaxDumpLinesPerBlueprint, &s_Matched);

        if (s_Lines.empty())
            return;

        int32_t s_Root = -1;
        const bool s_RootRead = ReadBlueprintRoot(p_Blueprint, &s_Root) == 0;
        const std::string s_RootName = s_RootRead && s_Root >= 0 && static_cast<size_t>(s_Root) < s_Graph->names.size()
                                           ? s_Graph->names[static_cast<size_t>(s_Root)]
                                           : std::string("?");
        const std::string s_Label = fmt::format("built blueprint #{} (root \"{}\", {} sub-entities)", s_Number,
                                                s_RootName, s_Graph->ids.size());

        std::lock_guard s_Lock(m_CaptureMutex);
        m_CapturedMatches += s_Matched;

        for (const std::string& s_Line : s_Lines) {
            if (m_Captured.size() >= kMaxDumpLines)
                break;

            m_Captured.push_back(s_Label + ": " + s_Line);
        }
    });
}

void MeetingWatch::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    Contained(kTag, "loading stage", [&] { LoadingStage(p_Stage, p_Context); });
}

void MeetingWatch::LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) {
    switch (p_Stage) {
        case ESceneLoadingStage::eLoading_AssetsLoaded: Disarm(); return;
        case ESceneLoadingStage::eLoading_SceneStarted: break;
        default: return;
    }

    // The scene's factories are built by now.
    m_CaptureOn.store(false, std::memory_order_relaxed);

    if (!p_Context)
        return;

    const std::string s_Scene = SceneOf(p_Context);
    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();

    // The fallback arms with log_prestige_cards off too (it acts only while the objective is 135).
    if ((!Wanted() && !m_FixOn.load(std::memory_order_relaxed)) || !fr::IsFreelancerMission(s_Type, s_Scene))
        return;

    m_Scene = s_Scene;
    m_Showdown = fr::IsShowdownScene(s_Scene);
    Arm(p_Context);
}

void MeetingWatch::Arm(ZEntitySceneContext* p_Context) {
    Disarm();
    m_SceneContext = p_Context;
    m_PinLines.store(0, std::memory_order_relaxed);
    m_EventLines.store(0, std::memory_order_relaxed);
    m_ContextLines.store(0, std::memory_order_relaxed);
    m_ObjectiveLines.store(0, std::memory_order_relaxed);
    m_PhoneLines.store(0, std::memory_order_relaxed);
    m_FixLines.store(0, std::memory_order_relaxed);
    m_Pins.store(0, std::memory_order_relaxed);
    m_Events.store(0, std::memory_order_relaxed);
    m_PlaySeconds.store(0.0, std::memory_order_relaxed);
    m_ContextPending.store(false, std::memory_order_relaxed);
    m_LastObjective.reset();
    m_ObjectiveLogged = false;
    m_ObjectiveIn = 0.0;
    m_ContextIn = 0.0;

    if (*Globals::TypeRegistry && IsTypeRegistered("ZActor"))
        m_ActorType.store((*Globals::TypeRegistry)->GetTypeID(ZString(std::string_view("ZActor"))),
                          std::memory_order_relaxed);

    const auto s_Entities = fr::MeetingWatchEntities();
    std::vector<uint64_t> s_Ids;
    std::vector<size_t> s_Index; // s_Ids[k] is table entry s_Index[k]

    for (size_t i = 0; i < s_Entities.size(); ++i) {
        if (!s_Entities[i].instanced) {
            s_Ids.push_back(s_Entities[i].id);
            s_Index.push_back(i);
        }
    }

    std::vector<ZEntityType**> s_Found;
    const std::string s_Why = FindSetupBrickEntities(p_Context->m_aLoadedBricks, s_Ids, s_Found);
    m_Entities.assign(s_Entities.size(), nullptr);
    std::string s_List;
    size_t s_Count = 0;

    for (size_t k = 0; k < s_Ids.size() && k < s_Found.size(); ++k) {
        const size_t i = s_Index[k];
        m_Entities[i] = s_Found[k];

        if (s_Found[k] && m_Watch.Watch(s_Found[k], static_cast<uint32_t>(i + 1)))
            ++s_Count;

        s_List += fmt::format("{}\"{}\" {} {}", s_List.empty() ? "" : ", ", s_Entities[i].name,
                              IdText(s_Entities[i].id), s_Found[k] ? "found" : "MISSING");
    }

    m_Armed = true;
    m_LogPins = s_Count > 0;
    m_PinsOn.store(m_LogPins && Wanted(), std::memory_order_release);

    LogTo(fr::LogTopic::PrestigeCards,
          "meeting watch: {} ({}) at scene start: {}{} of {} evergreen_setup chain entities watched: {}", m_Scene,
          m_Showdown ? "showdown" : "mild mission", s_Why.empty() ? "" : s_Why + "; ", s_Count, s_Ids.size(),
          s_List.empty() ? std::string("none") : s_List);
    LogTo(fr::LogTopic::PrestigeCards, "meeting watch: suspect slots at scene start: ValueInt {}, ValueInt 2 {}",
          SlotText(SetupEntity(fr::kMeetingSuspectSlotId)), SlotText(SetupEntity(fr::kMeetingSuspectSlot2Id)));

    CheckObjective("scene start");
}

void MeetingWatch::Disarm() {
    m_PinsOn.store(false, std::memory_order_release);
    m_EventsOn.store(false, std::memory_order_release);
    m_Watch.Clear();
    m_Entities.clear();
    m_StepCounts.clear();
    m_Walked = false;
    m_Armed = false;
    m_LogPins = false;
    m_SceneContext = nullptr;
    m_PhoneSearch.store(false, std::memory_order_release);
    m_SuccessPending.store(false, std::memory_order_relaxed);
    m_MeetingSent.store(false, std::memory_order_relaxed);
    m_Escape.store(static_cast<uint8_t>(fr::LeaderEscape::None), std::memory_order_relaxed);
    m_LastStarted.store(0, std::memory_order_relaxed);
    m_BurnerPickups.store(0, std::memory_order_relaxed);
    m_Phones.clear();
    m_Fix.Reset();
    m_FireCheckAt = -1.0;
    m_PickupsChecked = 0;
    m_PickupCheckAt = -1.0;
    {
        std::lock_guard s_Lock(m_CandidateMutex);
        m_Candidates.clear();
        m_CandidatesTaken = 0;
    }
    std::lock_guard s_Lock(m_WindowMutex);
    m_Window.Clear();
}

void MeetingWatch::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        m_CaptureOn.store(false, std::memory_order_relaxed);

        if (!m_Armed)
            return;

        size_t s_Dropped = 0;
        {
            std::lock_guard s_Lock(m_WindowMutex);
            s_Dropped = m_Window.Dropped();
        }

        LogTo(fr::LogTopic::PrestigeCards,
              "meeting watch: {} cleared after {:.1f} s of game time: {} meeting pins ({} pin lines), objective {}; "
              "{} events seen while 135 ({} event lines), {} dropped unlogged from the before-pin buffer; {} burner "
              "phones found ({} burner phone pickups); Evergreen_Phone_MeetingStarted {}; meeting fix {}",
              m_Scene, m_PlaySeconds.load(std::memory_order_relaxed), m_Pins.load(std::memory_order_relaxed),
              m_PinLines.load(std::memory_order_relaxed),
              m_LastObjective ? fmt::format("{}", *m_LastObjective) : std::string("not seen"),
              m_Events.load(std::memory_order_relaxed), m_EventLines.load(std::memory_order_relaxed), s_Dropped,
              m_Phones.size(), m_BurnerPickups.load(std::memory_order_relaxed),
              m_MeetingSent.load(std::memory_order_relaxed) ? "seen" : "NOT seen",
              m_Fix.Fired() ? "FIRED" : "did not fire");
        Disarm();
    });
}

// --- Game thread, every frame ---

void MeetingWatch::Tick(double p_Dt) noexcept {
    if (!m_Armed)
        return;

    Contained(kTag, "tick", [&] {
        const double s_Now = m_PlaySeconds.load(std::memory_order_relaxed) + p_Dt;
        m_PlaySeconds.store(s_Now, std::memory_order_relaxed);

        m_ObjectiveIn -= p_Dt;

        if (m_ObjectiveIn <= 0.0) {
            m_ObjectiveIn = kObjectiveEverySeconds;
            CheckObjective("in play");
        }

        m_ContextIn -= p_Dt;

        if (m_ContextIn <= 0.0 && m_ContextPending.exchange(false, std::memory_order_relaxed)) {
            m_ContextIn = kContextEverySeconds;

            if (Wanted())
                LogContext();
        }

        SearchPhones();
        FixTick(s_Now);
    });
}

void MeetingWatch::CheckObjective(const char* p_When) {
    const std::optional<int32_t> s_Objective = m_Objective ? m_Objective() : std::nullopt;

    if (m_ObjectiveLogged && s_Objective == m_LastObjective)
        return;

    const bool s_Changed = m_ObjectiveLogged;
    m_ObjectiveLogged = true;
    m_LastObjective = s_Objective;
    const bool s_Is135 = s_Objective == fr::kArrangeMeetingObjective;

    if (TakeLine(m_ObjectiveLines, kMaxObjectiveLines, "objective"))
        LogTo(fr::LogTopic::PrestigeCards,
              "meeting watch: mission {} ({}): prestige {} (OptinPayoutObjective, {}{}){}{}", m_Scene,
              m_Showdown ? "showdown" : "mild mission", fr::MeetingObjectiveText(s_Objective), p_When,
              s_Changed ? ", changed" : "",
              s_Is135 ? "; logging PrestigeObjective_* events and every event within 60 s of a meeting pin" : "",
              s_Is135 && !m_Showdown ? "; NOT a showdown scene" : "");

    const bool s_Fix = m_FixOn.load(std::memory_order_relaxed);
    m_EventsOn.store(s_Is135, std::memory_order_release);
    m_PhoneSearch.store(s_Is135, std::memory_order_release);
    // Pins: the logging's (log_prestige_cards), or with 135 the phone search and the success receiver.
    m_PinsOn.store((m_LogPins && Wanted()) || (s_Is135 && (Wanted() || s_Fix)), std::memory_order_release);

    if (s_Is135 && TakeLine(m_FixLines, kMaxFixLines, "meeting fix"))
        LogTo(fr::LogTopic::PrestigeCards,
              "meeting fix: arrange_meeting_fix {}{}; the burner phones 47 picks up are searched (their "
              "Evergreen_Phone_MeetingStarted)",
              s_Fix ? "on" : "off",
              SetupEntity(fr::kMeetingSuccessReceiverId)
                  ? ""
                  : "; Feature_ArrangeMeeting's success receiver was NOT found, so the fallback can't act");

    // The diagnostics' walk and dump (seconds of work): logging only.
    if (!Wanted())
        return;

    if (s_Is135 && m_Showdown && !m_Walked)
        WalkInstances(p_When);

    if (s_Is135 && m_Showdown && !m_Dumped)
        Dump();
}

// Every instance of the instanced entities in the loaded bricks, watched by
// its id (one walk per arm, game thread).
void MeetingWatch::WalkInstances(const char* p_When) {
    m_Walked = true;
    ZEntitySceneContext* const s_Context = m_SceneContext;

    if (!s_Context)
        return;

    const auto s_Entities = fr::MeetingWatchEntities();
    std::vector<uint32_t> s_PerEntity(s_Entities.size(), 0);
    std::vector<std::string> s_Guids;
    uint32_t s_Watched = 0;
    size_t s_Full = 0;
    const auto s_Start = std::chrono::steady_clock::now();

    const WalkStats s_Stats = VisitAllEntities(s_Context->m_aLoadedBricks, [&](const VisitedEntity& p_Visited) {
        uint64_t s_Id = 0;

        if (SafeTypeId(p_Visited.type, &s_Id) || s_Id == 0)
            return false;

        const fr::MeetingEntity* s_Entity = fr::FindMeetingEntity(s_Id);

        if (!s_Entity || !s_Entity->instanced)
            return false;

        const size_t i = MeetingIndex(s_Id);
        const uint32_t s_Instance = ++s_PerEntity[i];

        if (s_Watched >= kMaxInstanced || s_Instance > 0xFFFFFF ||
            !m_Watch.Watch(p_Visited.entity, static_cast<uint32_t>(i + 1) | (s_Instance << 8))) {
            ++s_Full;
            return false;
        }

        ++s_Watched;

        if (s_Id == fr::kMeetingObjectiveEntityId && s_Guids.size() < 16)
            s_Guids.push_back(fmt::format("#{} {} in brick {}", s_Instance, ObjectiveGuidText(p_Visited.entity),
                                          IdText(p_Visited.brickRid)));

        if (s_Id == fr::kMeetingPhoneStepCountId && m_StepCounts.size() < kMaxStepCounts)
            m_StepCounts.push_back(p_Visited.entity);

        return true;
    });

    if (s_Watched > 0) {
        m_LogPins = true;
        m_PinsOn.store(true, std::memory_order_release);
    }

    std::string s_Counts;

    for (size_t i = 0; i < s_Entities.size(); ++i) {
        if (s_Entities[i].instanced)
            s_Counts += fmt::format("{}\"{}\" {} x{}", s_Counts.empty() ? "" : ", ", s_Entities[i].name,
                                    IdText(s_Entities[i].id), s_PerEntity[i]);
    }

    std::string s_Steps;

    for (ZEntityType** s_Step : m_StepCounts)
        s_Steps += (s_Steps.empty() ? "" : ", ") + SlotText(s_Step);

    LogTo(fr::LogTopic::PrestigeCards,
          "meeting watch walk: {} ({}): {} entities, {} faults, {}, {} ms: {} instances watched{}: {}; Objective "
          "GUIDs: {}; phone core ValueInt_StepCount: {}",
          m_Scene, p_When, s_Stats.visited, s_Stats.faults, s_Stats.capped ? "capped" : "complete",
          std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - s_Start).count(),
          s_Watched, s_Full ? fmt::format(" ({} more not watched: table full)", s_Full) : std::string(), s_Counts,
          s_Guids.empty() ? std::string("none found") : GuidList(s_Guids),
          s_Steps.empty() ? std::string("none found") : s_Steps);
}

// The dump: what was copied while the scene's factories were built, then the
// loaded bricks' blueprints the game still holds.
void MeetingWatch::Dump() {
    m_Dumped = true;
    std::vector<std::string> s_Captured;
    size_t s_Blueprints = 0;
    size_t s_Matches = 0;
    size_t s_Faults = 0;
    {
        std::lock_guard s_Lock(m_CaptureMutex);
        s_Captured.swap(m_Captured);
        s_Blueprints = m_CapturedBlueprints;
        s_Matches = m_CapturedMatches;
        s_Faults = m_CaptureFaults;
    }

    LogTo(fr::LogTopic::PrestigeCards,
          "meeting watch dump: {}: {} blueprints copied while the scene loaded ({} not readable), {} sub-entities "
          "named Meeting / Arrange / Phone / Call, {} lines{}",
          m_Scene, s_Blueprints, s_Faults, s_Matches, s_Captured.size(),
          s_Blueprints == 0 ? " (none: the objective was not 135 at LoadScene, or this load reused the factories)"
                            : "");

    size_t s_Lines = 0;

    for (const std::string& s_Line : s_Captured) {
        if (s_Lines++ >= kMaxDumpLines)
            break;

        LogTo(fr::LogTopic::PrestigeCards, "meeting watch dump: {}", s_Line);
    }

    ZEntitySceneContext* const s_Context = m_SceneContext;

    if (!s_Context)
        return;

    const auto& s_Bricks = s_Context->m_aLoadedBricks;
    size_t s_Resident = 0;
    size_t s_Matched = 0;
    std::string s_FirstWhy;

    for (size_t i = 0; i < s_Bricks.size() && i < kMaxDumpBricks; ++i) {
        ZEntityType** const s_Root = s_Bricks[i].m_EntityRef.m_pObj;
        const uint64_t s_Rid = s_Bricks[i].m_RuntimeResourceID.GetID();
        std::string s_Why;
        const STemplateEntityBlueprint* s_Blueprint = s_Root ? TemplateBlueprintOf(s_Root, &s_Why) : nullptr;
        std::optional<fr::BriefingGraph> s_Graph =
            s_Blueprint ? CopyBriefingGraph(s_Blueprint, &s_Why) : std::optional<fr::BriefingGraph>();

        if (!s_Graph) {
            if (s_FirstWhy.empty())
                s_FirstWhy = fmt::format("brick {}: {}", IdText(s_Rid), s_Root ? s_Why : "no root entity");

            continue;
        }

        ++s_Resident;
        size_t s_Count = 0;
        const size_t s_Room = s_Lines < kMaxDumpLines ? kMaxDumpLines - s_Lines : 0;

        for (const std::string& s_Line :
             fr::MeetingGraphLines(*s_Graph, std::min(s_Room, kMaxDumpLinesPerBlueprint), &s_Count)) {
            ++s_Lines;
            LogTo(fr::LogTopic::PrestigeCards, "meeting watch dump: resident brick {} ({} sub-entities): {}",
                  IdText(s_Rid), s_Graph->ids.size(), s_Line);
        }

        s_Matched += s_Count;
    }

    LogTo(fr::LogTopic::PrestigeCards,
          "meeting watch dump: {}: {} of {} loaded bricks' blueprints still resident at scene start, {} sub-entities "
          "matched{}{}",
          m_Scene, s_Resident, s_Bricks.size(), s_Matched, s_FirstWhy.empty() ? "" : "; first not read: ", s_FirstWhy);
}

ZEntityType** MeetingWatch::SetupEntity(uint64_t p_Id) const {
    const size_t i = MeetingIndex(p_Id);
    return i < m_Entities.size() ? m_Entities[i] : nullptr;
}

std::string MeetingWatch::StepCountsText() const {
    std::string s_Text;

    for (ZEntityType** s_Step : m_StepCounts)
        s_Text += (s_Text.empty() ? "" : ", ") + SlotText(s_Step);

    return s_Text.empty() ? std::string("none watched") : s_Text;
}

void MeetingWatch::LogContext() {
    if (!TakeLine(m_ContextLines, kMaxContextLines, "context"))
        return;

    LogTo(fr::LogTopic::PrestigeCards,
          "meeting watch context: at {:.1f} s game, wall {}: {}; suspect slots: ValueInt {}, ValueInt 2 {}; phone "
          "core ValueInt_StepCount: {}",
          m_PlaySeconds.load(std::memory_order_relaxed), WallText(),
          m_Context ? m_Context() : std::string("no context source"), SlotText(SetupEntity(fr::kMeetingSuspectSlotId)),
          SlotText(SetupEntity(fr::kMeetingSuspectSlot2Id)), StepCountsText());
}

// --- Any thread ---

void MeetingWatch::EventLine(const fr::MeetingEvent& p_Event, const char* p_Why) {
    if (TakeLine(m_EventLines, kMaxEventLines, "event"))
        LogTo(fr::LogTopic::PrestigeCards, "meeting watch event ({}): {}", p_Why, p_Event.text);
}

void MeetingWatch::OnPin(const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data,
                         bool p_Input) noexcept {
    if (!m_PinsOn.load(std::memory_order_acquire) || !p_Entity.m_pObj)
        return;

    // The phone search: an item 47 picks up or equips (a burner phone's ItemCoreNoPhys sends both; its burner
    // phone helper forwards them). Searched at the next tick.
    if (!p_Input && (p_PinId == fr::kPinOwnedByHitman || p_PinId == fr::kPinOnEquip) &&
        m_PhoneSearch.load(std::memory_order_relaxed))
        Contained(kTag, "phone candidate", [&] { QueueCandidate(p_Entity.m_pObj, p_PinId); });

    const std::optional<uint32_t> s_Value = m_Watch.Lookup(p_Entity.m_pObj);
    const auto s_Entities = fr::MeetingWatchEntities();
    const uint32_t s_Index = s_Value ? (*s_Value & 0xFF) : 0;

    if (s_Index == 0 || s_Index > s_Entities.size())
        return;

    Contained(kTag, "pin", [&] {
        const fr::MeetingEntity& s_Entity = s_Entities[s_Index - 1];
        const uint32_t s_Instance = *s_Value >> 8;
        const double s_Now = m_PlaySeconds.load(std::memory_order_relaxed);
        m_Pins.fetch_add(1, std::memory_order_relaxed);

        // The fallback: the game confirmed a meeting (decided at a tick).
        if (s_Entity.id == fr::kMeetingSuccessReceiverId && !p_Input && p_PinId == fr::kPinEventReceived)
            m_SuccessPending.store(true, std::memory_order_release);

        // The phone 47 uses: its phone core's Started is set.
        if (s_Entity.id == fr::kMeetingPhoneStartedId && s_Instance != 0 &&
            (p_Input ? p_PinId == fr::kPinSetTrue : p_PinId == fr::kPinOnTrue))
            m_LastStarted.store(s_Instance, std::memory_order_relaxed);

        if (!Wanted())
            return;

        if (TakeLine(m_PinLines, kMaxPinLines, "pin"))
            LogTo(fr::LogTopic::PrestigeCards,
                  "meeting watch pin: \"{}\" {}{} {} {}: {} at {:.1f} s game, wall {} [{}]", s_Entity.name,
                  IdText(s_Entity.id), s_Instance ? fmt::format(" #{}", s_Instance) : std::string(),
                  p_Input ? "input" : "output", PinText(p_PinId),
                  PayloadText(p_Data, m_ActorType.load(std::memory_order_relaxed)), s_Now, WallText(), s_Entity.where);

        m_ContextPending.store(true, std::memory_order_relaxed);

        std::vector<fr::MeetingEvent> s_Before;
        {
            std::lock_guard s_Lock(m_WindowMutex);
            s_Before = m_Window.OnPin(s_Now);
        }

        for (const fr::MeetingEvent& s_Event : s_Before)
            EventLine(s_Event, "within 60 s before a meeting pin");
    });
}

void MeetingWatch::OnEventSent(uint32_t p_EventIndex, const ZDynamicObject& p_Event) noexcept {
    if (!m_EventsOn.load(std::memory_order_acquire))
        return;

    Contained(kTag, "event", [&] {
        std::string s_Json;

        if (ReadDynamicObjectJson(p_Event, &s_Json))
            return;

        m_Events.fetch_add(1, std::memory_order_relaxed);
        const std::string_view s_Name = fr::JsonEventName(s_Json);
        const double s_Now = m_PlaySeconds.load(std::memory_order_relaxed);

        // The fallback's facts: the meeting started, the leader's escape, a burner phone picked up.
        if (s_Name == fr::kMeetingStartedEvent)
            m_MeetingSent.store(true, std::memory_order_release);

        const auto s_Escape = static_cast<fr::LeaderEscape>(m_Escape.load(std::memory_order_relaxed));
        m_Escape.store(static_cast<uint8_t>(fr::LeaderEscapeAfter(s_Escape, s_Name)), std::memory_order_relaxed);

        if (s_Name == "ItemPickedUp") {
            const std::optional<std::string_view> s_Item = fr::JsonStringField(s_Json, "ItemName");

            if (s_Item && fr::IsBurnerPhoneItemName(*s_Item))
                m_BurnerPickups.fetch_add(1, std::memory_order_relaxed);
        }

        if (!Wanted())
            return;

        fr::MeetingEvent s_Event {s_Now,
                                  fmt::format("#{} \"{}\" at {:.1f} s game, wall {}: {}", p_EventIndex, s_Name, s_Now,
                                              WallText(), fr::OneLine(fr::RedactJson(s_Json), kMaxEventChars))};

        if (fr::IsMeetingEventAlways(s_Name)) {
            EventLine(s_Event, "prestige / meeting event");
            return;
        }

        bool s_Now2 = false;
        {
            std::lock_guard s_Lock(m_WindowMutex);
            s_Now2 = m_Window.Add(s_Event.time, s_Event.text);
        }

        if (s_Now2)
            EventLine(s_Event, "within 60 s after a meeting pin");
    });
}

// --- The burner phones 47 picks up ---

// Any thread (the pin hooks): each item once per load, kMaxPhoneCandidates at most.
void MeetingWatch::QueueCandidate(ZEntityType** p_Entity, uint32_t p_Pin) {
    std::lock_guard s_Lock(m_CandidateMutex);

    if (m_Candidates.size() >= kMaxPhoneCandidates ||
        std::any_of(m_Candidates.begin(), m_Candidates.end(),
                    [&](const Candidate& p_Candidate) { return p_Candidate.entity == p_Entity; }))
        return;

    m_Candidates.push_back({p_Entity, p_Pin});
}

// Game thread: the items queued since the last tick.
void MeetingWatch::SearchPhones() {
    std::vector<Candidate> s_Items;
    {
        std::lock_guard s_Lock(m_CandidateMutex);

        if (m_CandidatesTaken >= m_Candidates.size())
            return;

        s_Items.assign(m_Candidates.begin() + static_cast<std::ptrdiff_t>(m_CandidatesTaken), m_Candidates.end());
        m_CandidatesTaken = m_Candidates.size();
    }

    for (const Candidate& s_Item : s_Items)
        SearchPhone(s_Item.entity, s_Item.pin);
}

// The item's owners, climbed until one's tree holds a phone core's Evergreen_Phone_MeetingStarted: that tree's
// burner phone and phone core entities are the phone's, and are watched. An item that is not a burner phone finds
// none (no line).
void MeetingWatch::SearchPhone(ZEntityType** p_Item, uint32_t p_Pin) {
    const auto s_Entities = fr::MeetingWatchEntities();
    ZEntityType** s_At = p_Item;

    for (size_t s_Level = 1; s_Level <= kPhoneClimb; ++s_Level) {
        s_At = OwnerOf(s_At);

        if (!s_At)
            return;

        // Its other pin (the helper forwards the item's) or a later pickup of the same phone.
        for (const Phone& s_Phone : m_Phones) {
            if (s_Phone.owner == s_At)
                return;
        }

        std::vector<std::pair<size_t, ZEntityType**>> s_Found;
        size_t s_Events = 0;

        const WalkStats s_Stats = VisitEntityTree(
            s_At, 0,
            [&](const VisitedEntity& p_Visited) {
                uint64_t s_Id = 0;

                if (SafeTypeId(p_Visited.type, &s_Id) || !fr::IsMeetingPhoneEntity(s_Id))
                    return false;

                if (s_Id == fr::kMeetingPhoneEventId)
                    ++s_Events;

                s_Found.emplace_back(MeetingIndex(s_Id), p_Visited.entity);
                return true;
            },
            kPhoneWalkCap);

        if (s_Events == 0) {
            if (s_Stats.capped)
                return; // too high up: not a phone of its own

            continue;
        }

        if (s_Events > 1 || m_Phones.size() >= kMaxPhones) {
            if (TakeLine(m_PhoneLines, kMaxPhoneLines, "phone"))
                LogTo(fr::LogTopic::PrestigeCards,
                      "meeting watch phone: item {} {} owner {} levels up holds {} Evergreen_Phone_MeetingStarted "
                      "entities; NOT watched ({})",
                      EntityText(p_Item), PositionText(p_Item), s_Level, s_Events,
                      s_Events > 1 ? "more than one phone core under one owner" : "too many phones this load");
            return;
        }

        Phone s_Phone;
        s_Phone.number = static_cast<uint32_t>(m_Phones.size() + 1);
        s_Phone.item = p_Item;
        s_Phone.owner = s_At;
        s_Phone.pickedAt = m_PlaySeconds.load(std::memory_order_relaxed);
        s_Phone.entities.assign(s_Entities.size(), nullptr);
        size_t s_Watched = 0;

        for (const auto& [s_Index, s_Entity] : s_Found) {
            if (s_Index >= s_Entities.size() || s_Phone.entities[s_Index])
                continue;

            s_Phone.entities[s_Index] = s_Entity;

            // Kept free of the walk's instances: the table holds 1024, the walk takes kMaxInstanced at most.
            if (m_Watch.Watch(s_Entity, static_cast<uint32_t>(s_Index + 1) | (s_Phone.number << 8)))
                ++s_Watched;
        }

        std::string s_Missing;

        for (size_t i = 0; i < s_Entities.size(); ++i) {
            if (fr::IsMeetingPhoneEntity(s_Entities[i].id) && !s_Phone.entities[i])
                s_Missing += fmt::format("{}\"{}\"", s_Missing.empty() ? "" : ", ", s_Entities[i].name);
        }

        m_Phones.push_back(std::move(s_Phone));
        const Phone& s_Added = m_Phones.back();

        if (TakeLine(m_PhoneLines, kMaxPhoneLines, "phone"))
            LogTo(fr::LogTopic::PrestigeCards,
                  "meeting watch phone #{}: a burner phone's item sent {} (47 picked it up or equipped it) at {:.1f} s "
                  "game, wall {}: item {} {}; its phone core under owner {} ({} levels up, {} entities walked): {} "
                  "entities watched, Evergreen_Phone_MeetingStarted {}{}; state: {}",
                  s_Added.number, PinText(p_Pin), s_Added.pickedAt, WallText(), EntityText(p_Item),
                  PositionText(p_Item), EntityText(s_At), s_Level, s_Stats.visited, s_Watched,
                  EntityText(s_Added.Entity(fr::kMeetingPhoneEventId)),
                  s_Missing.empty() ? std::string() : "; not found: " + s_Missing, PhoneStateText(s_Added));
        return;
    }
}

// What gates the meeting signal: ValueBool_Operation (Started, a count above 0, Active playOnce) .OnTrue ->
// Evergreen_Phone_MeetingStarted .Trigger; NoMeetingCalled and HeroReachableCondition gate the call itself.
std::string MeetingWatch::PhoneStateText(const Phone& p_Phone) const {
    ZEntityType** const s_Operation = p_Phone.Entity(0x70ab2c79a5d34c71ull);
    return fmt::format(
        "ValueBool_Operation {} [{}]; its inputs: Started {}, ValueInt_StepCount {}, Active playOnce {}; "
        "NoMeetingCalled {}; HeroReachableCondition [{}]",
        BoolText(s_Operation), SmallPropertiesText(s_Operation, 6),
        BoolText(p_Phone.Entity(fr::kMeetingPhoneStartedId)), SlotText(p_Phone.Entity(fr::kMeetingPhoneStepCountId)),
        BoolText(p_Phone.Entity(0xe605d968448d0d0bull)), BoolText(p_Phone.Entity(0xcfe1b11d2360d990ull)),
        SmallPropertiesText(p_Phone.Entity(0x300f762fa67f2ce0ull), 8));
}

void MeetingWatch::LogPhoneState(const char* p_When) {
    if (!Wanted())
        return;

    if (m_Phones.empty()) {
        if (TakeLine(m_PhoneLines, kMaxPhoneLines, "phone"))
            LogTo(fr::LogTopic::PrestigeCards,
                  "meeting watch phone: {}: no burner phone found ({} burner phone pickups seen in ItemPickedUp)",
                  p_When, m_BurnerPickups.load(std::memory_order_relaxed));
        return;
    }

    for (const Phone& s_Phone : m_Phones) {
        if (TakeLine(m_PhoneLines, kMaxPhoneLines, "phone"))
            LogTo(fr::LogTopic::PrestigeCards, "meeting watch phone #{}: {} at {:.1f} s game: {}", s_Phone.number,
                  p_When, m_PlaySeconds.load(std::memory_order_relaxed), PhoneStateText(s_Phone));
    }
}

// The phone to fire: the one whose Started was last set (its pin), else the last picked up whose Started reads
// true, else the last picked up. Null when none was found.
const MeetingWatch::Phone* MeetingWatch::UsedPhone(std::string* p_How) const {
    const uint32_t s_Started = m_LastStarted.load(std::memory_order_relaxed);

    for (const Phone& s_Phone : m_Phones) {
        if (s_Phone.number == s_Started && s_Phone.Entity(fr::kMeetingPhoneEventId)) {
            *p_How = "its Started was set (47 used it)";
            return &s_Phone;
        }
    }

    for (auto s_It = m_Phones.rbegin(); s_It != m_Phones.rend(); ++s_It) {
        if (s_It->Entity(fr::kMeetingPhoneEventId) &&
            BoolText(s_It->Entity(fr::kMeetingPhoneStartedId)) == "m_bValue true") {
            *p_How = "no Started pin seen; its Started reads true";
            return &*s_It;
        }
    }

    for (auto s_It = m_Phones.rbegin(); s_It != m_Phones.rend(); ++s_It) {
        if (s_It->Entity(fr::kMeetingPhoneEventId)) {
            *p_How = "no Started pin seen and no Started reads true; the last one 47 picked up";
            return &*s_It;
        }
    }

    return nullptr;
}

// The showdown leader: the activated actors marked contract target. Alive when one's alive bit is set (a
// knocked-out actor's is not), Down when all are down, Unknown when none is found.
fr::MeetingLeader MeetingWatch::ReadLeader(std::string* p_Text) const {
    std::vector<ActorRef> s_Actors;
    size_t s_Total = 0;

    if (!Globals::ActorManager) {
        *p_Text = "no actor manager";
        return fr::MeetingLeader::Unknown;
    }

    if (const uint32_t s_Code = ReadActivatedActors(Globals::ActorManager, s_Actors, &s_Total)) {
        *p_Text = "the activated actors " + FaultText(s_Code);
        return fr::MeetingLeader::Unknown;
    }

    size_t s_Targets = 0;
    bool s_Alive = false;
    std::string s_Names;

    for (const ActorRef& s_Ref : s_Actors) {
        const ZActor* const s_Actor = s_Ref.second;
        ActorCore s_Core {};

        if (!s_Actor || SafeActorCore(s_Actor, &s_Core) || !s_Core.contractTarget)
            continue;

        ++s_Targets;
        s_Alive = s_Alive || s_Core.alive;
        NameOut s_Name {};
        const bool s_Named = SafeActorName(s_Actor, &s_Name) == 0;

        if (s_Targets <= 4)
            s_Names += fmt::format("{}\"{}\" {}", s_Names.empty() ? "" : ", ", s_Named ? s_Name.text : "?",
                                   s_Core.alive ? "alive" : "down");
    }

    *p_Text = fmt::format("{} contract target(s) of {} activated actors{}{}", s_Targets, s_Total,
                          s_Names.empty() ? "" : ": ", s_Names);

    if (s_Targets == 0)
        return fr::MeetingLeader::Unknown;

    return s_Alive ? fr::MeetingLeader::Alive : fr::MeetingLeader::Down;
}

// --- The fallback (arrange_meeting_fix) ---

void MeetingWatch::FixTick(double p_Now) {
    if (m_MeetingSent.load(std::memory_order_acquire))
        m_Fix.OnMeetingStarted();

    if (m_SuccessPending.exchange(false, std::memory_order_acq_rel)) {
        const bool s_Started = m_Fix.OnSuccessReceiver(p_Now);

        if (s_Started && TakeLine(m_FixLines, kMaxFixLines, "meeting fix"))
            LogTo(fr::LogTopic::PrestigeCards,
                  "meeting fix: Feature_ArrangeMeeting's success receiver fired at {:.1f} s game (the game confirmed "
                  "a meeting); Evergreen_Phone_MeetingStarted {} so far; deciding in {:.0f} s of game time",
                  p_Now, m_Fix.EventSent() ? "sent" : "not sent", fr::kMeetingFixDelaySeconds);

        if (s_Started)
            LogPhoneState("the success receiver fired");
    }

    // A burner phone picked up that no item pin found.
    const uint32_t s_Pickups = m_BurnerPickups.load(std::memory_order_relaxed);

    if (s_Pickups > m_PickupsChecked && m_PickupCheckAt < 0.0)
        m_PickupCheckAt = p_Now + kPickupCheckSeconds;

    if (m_PickupCheckAt >= 0.0 && p_Now >= m_PickupCheckAt) {
        m_PickupCheckAt = -1.0;
        m_PickupsChecked = s_Pickups;

        if (m_Phones.size() < s_Pickups && TakeLine(m_PhoneLines, kMaxPhoneLines, "phone"))
            LogTo(fr::LogTopic::PrestigeCards,
                  "meeting watch phone: {} burner phone pickups (ItemPickedUp) but only {} phones found by their "
                  "item's OwnedByHitman / OnEquip ({} items searched); the fallback has {}",
                  s_Pickups, m_Phones.size(), m_CandidatesTaken,
                  m_Phones.empty() ? "NO phone to fire" : "the phones found");
    }

    if (m_FireCheckAt >= 0.0 && p_Now >= m_FireCheckAt) {
        m_FireCheckAt = -1.0;

        if (TakeLine(m_FixLines, kMaxFixLines, "meeting fix"))
            LogTo(fr::LogTopic::PrestigeCards,
                  "meeting fix: {:.0f} s after the fire, Evergreen_Phone_MeetingStarted {}", kFixCheckSeconds,
                  m_MeetingSent.load(std::memory_order_relaxed)
                      ? "WAS sent (the contract's state machine completes Arrange Meeting on it)"
                      : "was NOT seen: the fire did not reach the contract");
    }

    if (!m_Fix.Due(p_Now))
        return;

    std::string s_LeaderText;
    std::string s_How;
    fr::MeetingFixFacts s_Facts;
    s_Facts.settingOn = m_FixOn.load(std::memory_order_relaxed);
    s_Facts.objective = m_Objective ? m_Objective() : std::nullopt;
    s_Facts.meetingEventSent = m_MeetingSent.load(std::memory_order_acquire);
    s_Facts.leader = ReadLeader(&s_LeaderText);
    s_Facts.escape = static_cast<fr::LeaderEscape>(m_Escape.load(std::memory_order_relaxed));
    const Phone* s_Phone = UsedPhone(&s_How);
    s_Facts.phoneFound = s_Phone != nullptr;

    const std::optional<fr::MeetingFixDecision> s_Decision = m_Fix.Poll(p_Now, s_Facts);

    if (!s_Decision)
        return;

    if (TakeLine(m_FixLines, kMaxFixLines, "meeting fix"))
        LogTo(fr::LogTopic::PrestigeCards,
              "meeting fix: {} at {:.1f} s game: {}; prestige {}; leader: {}; escape {}; {} burner phones found{}",
              fr::MeetingFixActionName(s_Decision->action), p_Now, s_Decision->why,
              fr::MeetingObjectiveText(s_Facts.objective), s_LeaderText, fr::LeaderEscapeName(s_Facts.escape),
              m_Phones.size(), s_Phone ? fmt::format(", using phone #{} ({})", s_Phone->number, s_How) : "");

    if (s_Decision->action == fr::MeetingFixAction::Fire && s_Phone)
        Fire(*s_Phone, s_How, p_Now);
}

// The vanilla path: the phone core's ValueBool_Operation .OnTrue -> Evergreen_Phone_MeetingStarted .Trigger.
void MeetingWatch::Fire(const Phone& p_Phone, const std::string& p_How, double p_Now) {
    ZEntityType** const s_Event = p_Phone.Entity(fr::kMeetingPhoneEventId);
    const uint32_t s_Code = SendInputPin(s_Event, fr::kPinTrigger);
    m_FireCheckAt = p_Now + kFixCheckSeconds;

    if (s_Code) {
        LogError("meeting fix: FIRING phone #{}'s Evergreen_Phone_MeetingStarted {} .Trigger faulted ({})",
                 p_Phone.number, EntityText(s_Event), FaultText(s_Code));
        return;
    }

    LogTo(fr::LogTopic::PrestigeCards,
          "meeting fix: FIRED input pin Trigger ({:08x}) of phone #{}'s Evergreen_Phone_MeetingStarted {} "
          "(ZContractsEventEntity, sub-entity {}) at {:.1f} s game, wall {}; phone chosen because {}; picked up at "
          "{:.1f} s; its state now: {}",
          fr::kPinTrigger, p_Phone.number, EntityText(s_Event), IdText(fr::kMeetingPhoneEventId), p_Now, WallText(),
          p_How, p_Phone.pickedAt, PhoneStateText(p_Phone));
}
