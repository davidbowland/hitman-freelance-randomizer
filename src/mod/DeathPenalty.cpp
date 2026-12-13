// Deaths 47 did not cause take no Merces (see DeathPenalty.h). Every raw
// engine read follows the guard pattern in Guard.h.

#include "DeathPenalty.h"

#include "ActorReads.h"
#include "EngineText.h"
#include "EntityWalk.h" // FindSetupBrickEntities, ReadEngineBytes, ReadEntityClassName
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "ObjectValue.h"
#include "PinIds.h"
#include "Scene.h" // fr::IsFreelancerMission
#include "SceneOf.h"

#include <Glacier/ZObject.h>
#include <Glacier/ZString.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr const char* kTag = "death penalty";
constexpr size_t kMaxKillClass = 31; // characters kept

// The engine type name of a pin's value ("" when unreadable).
std::string PinTypeName(const ZObjectRef& p_Data) {
    ObjectValue s_Value {};
    return SafeReadObjectValue(&p_Data, &s_Value) ? std::string() : std::string(s_Value.typeName);
}

bool ReadPinBytes(const ZObjectRef& p_Data, void* p_Out, size_t p_Size) {
    PinPayload s_Payload;
    return ReadPinPayload(p_Data, &s_Payload) == 0 &&
           ReadEngineBytes(reinterpret_cast<uintptr_t>(s_Payload.data), p_Out, p_Size) == 0;
}

// The engine's layout of a TEntityRef<T>.
struct RawRef {
    ZEntityType** entity;
    const void* interfacePtr;
};

RawRef ReadActorRef(const ZObjectRef& p_Data, const std::string& p_Type) {
    RawRef s_Ref {};

    if (p_Type.starts_with("TEntityRef<") && !ReadPinBytes(p_Data, &s_Ref, sizeof(s_Ref)))
        return {};

    // Another interface than ZActor: the entity alone is known.
    if (p_Type != "TEntityRef<ZActor>")
        s_Ref.interfacePtr = nullptr;

    return s_Ref;
}

std::optional<int32_t> ReadContext(const ZObjectRef& p_Data, const std::string& p_Type) {
    int32_t s_Value = 0;

    if ((p_Type != "int32" && p_Type != "EDeathContext") || !ReadPinBytes(p_Data, &s_Value, sizeof(s_Value)))
        return std::nullopt;

    return s_Value;
}

std::optional<std::string> ReadText(const ZObjectRef& p_Data, const std::string& p_Type) {
    // ZString's layout: the length (its top two bits are flags) and the characters.
    struct {
        uint32_t length;
        const char* chars;
    } s_Raw {};
    static_assert(sizeof(s_Raw) == sizeof(ZString));

    if (p_Type != "ZString" || !ReadPinBytes(p_Data, &s_Raw, sizeof(s_Raw)))
        return std::nullopt;

    std::string s_Text(std::min<size_t>(s_Raw.length & 0x3FFFFFFF, kMaxKillClass), '\0');

    if (!s_Text.empty() && ReadEngineBytes(reinterpret_cast<uintptr_t>(s_Raw.chars), s_Text.data(), s_Text.size()))
        return std::nullopt;

    return s_Text;
}

} // namespace

void DeathPenalty::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    Contained(kTag, "loading stage", [&] {
        if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded)
            Disarm();
        else if (p_Stage == ESceneLoadingStage::eLoading_SceneStarted && p_Context && m_On)
            Arm(p_Context);
    });
}

void DeathPenalty::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] { Disarm(); });
}

void DeathPenalty::Arm(ZEntitySceneContext* p_Context) {
    Disarm();

    if (!fr::IsFreelancerMission(p_Context->m_SceneInitParameters.m_Type.ToStringView(), SceneOf(p_Context)))
        return;

    constexpr std::array<uint64_t, kRoleCount> s_Ids {fr::kDeathListenerId, fr::kDeathActorDataId, fr::kDeathPollId};
    std::vector<ZEntityType**> s_Found;
    const std::string s_Why = FindSetupBrickEntities(p_Context->m_aLoadedBricks, s_Ids, s_Found);

    for (size_t i = 0; i < kRoleCount; ++i) {
        if (i < s_Found.size() && s_Found[i])
            continue;

        LogTo(fr::LogTopic::Money, "death penalty: every non-target death is charged this mission: {}",
              s_Why.empty() ? IdText(s_Ids[i]) + " is not in the evergreen_setup brick" : s_Why);
        return;
    }

    for (size_t i = 0; i < kRoleCount; ++i)
        m_Watch[i].store(s_Found[i], std::memory_order_relaxed);

    m_PinsOn.store(true, std::memory_order_release);
    LogTo(fr::LogTopic::Money, "death penalty: watching; deaths the game says 47 did not cause take no Merces");
}

void DeathPenalty::Disarm() {
    m_PinsOn.store(false, std::memory_order_release);

    for (auto& s_Entity : m_Watch)
        s_Entity.store(nullptr, std::memory_order_relaxed);

    std::lock_guard s_Lock(m_Mutex);
    m_Charge.Reset();
    m_Actor = nullptr;
    m_Unread.clear();
    m_Lines = 0;
}

bool DeathPenalty::OnOutputPin(const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept {
    // Hot: the pin id first.
    if (p_PinId != fr::kPinPollTrue && p_PinId != fr::kPinActor && p_PinId != fr::kPinDeathContext &&
        p_PinId != fr::kPinKillClass)
        return false;

    if (!m_PinsOn.load(std::memory_order_acquire) || !p_Entity.m_pObj)
        return false;

    const auto s_Is = [&](Role p_Role) { return m_Watch[p_Role].load(std::memory_order_relaxed) == p_Entity.m_pObj; };
    bool s_Block = false;

    Contained(kTag, "pin", [&] {
        if (p_PinId == fr::kPinPollTrue) {
            if (s_Is(kPoll)) {
                std::lock_guard s_Lock(m_Mutex);
                s_Block = Charge();
            }

            return;
        }

        if (!s_Is(p_PinId == fr::kPinActor ? kListener : kActorData))
            return;

        const std::string s_Type = PinTypeName(p_Data);

        if (p_PinId == fr::kPinActor) {
            const RawRef s_Ref = ReadActorRef(p_Data, s_Type);
            std::lock_guard s_Lock(m_Mutex);
            m_Charge.OnDeath(reinterpret_cast<uintptr_t>(s_Ref.entity));
            m_Actor = static_cast<const ZActor*>(s_Ref.interfacePtr);
            m_Unread = s_Ref.entity ? std::string() : fmt::format("; the actor's type is \"{}\"", s_Type);
        }
        else if (p_PinId == fr::kPinDeathContext) {
            const std::optional<int32_t> s_Context = ReadContext(p_Data, s_Type);
            std::lock_guard s_Lock(m_Mutex);
            m_Charge.OnContext(s_Context);

            if (!s_Context)
                m_Unread += fmt::format("; DeathContext's type is \"{}\"", s_Type);
        }
        else {
            const std::optional<std::string> s_Class = ReadText(p_Data, s_Type);
            std::lock_guard s_Lock(m_Mutex);
            m_Charge.OnKillClass(s_Class);

            if (!s_Class)
                m_Unread += fmt::format("; KillClass's type is \"{}\"", s_Type);
        }
    });

    return s_Block;
}

bool DeathPenalty::Charge() {
    const fr::DeathRuling s_Ruling = m_Charge.OnCharge();

    if (++m_Lines > kMaxLines)
        return s_Ruling.waive;

    std::string s_Who = "an actor that could not be read";

    if (s_Ruling.actor) {
        std::string s_Class;
        uint64_t s_Id = 0;
        ReadEntityClassName(reinterpret_cast<ZEntityType**>(s_Ruling.actor), s_Class, &s_Id);
        s_Who = (m_Actor ? ReadActor(m_Actor).name : std::string("<no actor>")) + " " + IdText(s_Id);
    }

    LogTo(fr::LogTopic::Money, "death penalty: {}: {} ({}{})", s_Who,
          s_Ruling.waive ? "waived, 47 did not cause it" : "charged", s_Ruling.why, m_Unread);
    return s_Ruling.waive;
}
