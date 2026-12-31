// The engine reads behind the camera's own view of the suspects (see SuspectView.h). Every raw engine read follows the
// guard pattern in Guard.h.

#include "SuspectView.h"

#include "EngineText.h"  // FaultText
#include "EntityReads.h" // ReadEntityRefProperty, SafeEntityPayload
#include "EntityWalk.h"
#include "Guard.h"
#include "PinIds.h"

#include <chrono>

namespace {

constexpr std::chrono::microseconds kSlice {1'000}; // of a frame the lookups may take
constexpr int kMaxHops = 6;                         // stand-ins followed to an actor

// The helpers in the suspects logic, and in each its bool and the stand-in its suspect's actor is set on.
constexpr std::array<uint64_t, kViewHelpers> kHelperIds {
    0xb1d0bcc389fed46eull, 0xff7204995ef02698ull, 0xa8f425da345ee58dull, 0xf9eec4ad1692bdf5ull,
    0xbdd745a8209aa4d0ull, 0xfe9299e80ab101f4ull, 0x428d4ece3690aa80ull, 0x0a6787c4d2bcc3d8ull,
    0x1487fc84138da8c7ull, 0x268d4113eac50cfbull, 0xcf3c0bac3762770dull, 0x7bae4a976d1591fcull,
};
constexpr uint64_t kAnyLookAt = 0x0d472a4cb1583ef2ull;
constexpr uint64_t kHelperActor = 0x104b06a8dcfee281ull;

// In the camera item.
constexpr uint64_t kBoxProvider = 0x3d646f1ef6749404ull;
constexpr const char* kProviderClass = "ZActorReferenceProvider";

constexpr const char* kStandInClass = "ZActorStandIn";

// The actor at the end of a chain of stand-ins, each pointing to the next through m_rActor; null when one points to
// nothing, or when a read fails (why). Any thread; logs nothing.
RefRead FollowStandIns(ZEntityType** p_Entity) {
    for (int i = 0; p_Entity && i < kMaxHops; ++i) {
        EntityClassCheck s_Check {};

        if (const uint32_t s_Code = CheckEntityClass(p_Entity, kStandInClass, &s_Check))
            return {nullptr, FaultText(s_Code)};

        if (!s_Check.matches)
            return {p_Entity, {}};

        const RefRead s_Next = ReadEntityRefProperty(p_Entity, "m_rActor");

        if (!s_Next.why.empty())
            return {nullptr, "m_rActor: " + s_Next.why};

        p_Entity = s_Next.entity;
    }

    return {nullptr, p_Entity ? std::string("more stand-ins in a row than expected") : std::string()};
}

} // namespace

// --- The helpers ---

bool SuspectView::FindSlice(const TellReads::SuspectsLogic& p_Logic) {
    const auto s_Until = std::chrono::steady_clock::now() + kSlice;

    while (m_Found < kHelperIds.size()) {
        if (!Find(p_Logic, kHelperIds[m_Found], &m_Parts[m_Found]))
            return true; // not usable

        ++m_Found;

        if (std::chrono::steady_clock::now() >= s_Until)
            break;
    }

    m_Usable = m_Found == kHelperIds.size();
    return m_Usable;
}

// False when a part is missing or not readable (m_Why).
bool SuspectView::Find(const TellReads::SuspectsLogic& p_Logic, uint64_t p_Id, Parts* p_Out) {
    const auto s_Find = [&](ZEntityType** p_Parent, ZEntityBlueprintFactoryBase* p_Factory, uint64_t p_Sub,
                            const char* p_What) {
        const SubEntityLookup s_Sub = LookUpSubEntity(p_Parent, p_Factory, p_Sub);

        if (!s_Sub.entity)
            m_Why = fmt::format("{}: {}", p_What, s_Sub.faultStep ? FaultText(s_Sub.faultCode) : "not there");

        return s_Sub;
    };

    const SubEntityLookup s_Helper = s_Find(p_Logic.entity, p_Logic.factory, p_Id, "a tagging helper");

    if (!s_Helper.entity)
        return false;

    p_Out->lookAt = s_Find(s_Helper.entity, s_Helper.factory, kAnyLookAt, "a helper's AnyLookAt").entity;
    p_Out->actor = s_Find(s_Helper.entity, s_Helper.factory, kHelperActor, "a helper's actor").entity;

    if (!p_Out->lookAt || !p_Out->actor)
        return false;

    const PropertyLocation s_Value = LocateProperty(p_Out->lookAt, "m_bValue");

    if (s_Value.status == PropertyLocation::Status::Ok && s_Value.typeSize == 1) {
        p_Out->lookAtAddress = s_Value.address;
        return true;
    }

    if (s_Value.status == PropertyLocation::Status::HasGetter && ReadLookAt(*p_Out))
        return true;

    m_Why = s_Value.status == PropertyLocation::Status::Fault ? "AnyLookAt: " + FaultText(s_Value.faultCode)
                                                              : std::string("AnyLookAt is not a readable bool");
    return false;
}

std::optional<bool> SuspectView::ReadLookAt(const Parts& p_Parts) {
    // Its fault is logged by ReadProperty.
    if (!p_Parts.lookAtAddress) {
        const std::optional<bool> s_Value = ReadProperty<bool>(ZEntityRef(p_Parts.lookAt), "m_bValue");

        if (!s_Value)
            m_Why = "AnyLookAt's getter gave nothing";

        return s_Value;
    }

    uint8_t s_Byte = 0;

    if (const uint32_t s_Code = ReadEngineBytes(p_Parts.lookAtAddress, &s_Byte, 1)) {
        m_Why = "reading AnyLookAt: " + FaultText(s_Code);
        return std::nullopt;
    }

    return s_Byte != 0;
}

std::optional<SuspectView::Helpers> SuspectView::Read() {
    if (!m_Usable)
        return std::nullopt;

    m_Usable = false; // until every read is good
    Helpers s_Helpers {};

    for (size_t i = 0; i < m_Parts.size(); ++i) {
        const std::optional<bool> s_LookAt = ReadLookAt(m_Parts[i]);

        if (!s_LookAt)
            return std::nullopt;

        s_Helpers[i].looking = *s_LookAt;

        if (!*s_LookAt)
            continue;

        const RefRead s_Actor = FollowStandIns(m_Parts[i].actor);

        if (!s_Actor.why.empty()) {
            m_Why = "reading a helper's actor: " + s_Actor.why;
            return std::nullopt;
        }

        s_Helpers[i].actor = s_Actor.entity;
    }

    m_Usable = true;
    return s_Helpers;
}

// --- The pin ---

bool IsBoxActorPin(uint32_t p_PinId) {
    return p_PinId == fr::kPinOnGetIActor;
}

BoxActorRead ReadBoxActor(ZEntityRef p_Entity, const ZObjectRef& p_Data) {
    BoxActorRead s_Read;
    EntityClassCheck s_Check {};
    s_Read.fault = CheckEntityClass(p_Entity.m_pObj, kProviderClass, &s_Check);

    if (s_Read.fault || !s_Check.matches || s_Check.id != kBoxProvider)
        return s_Read;

    EntityPayloadOut s_Payload {};
    s_Read.sent = true;
    s_Read.fault = static_cast<uint32_t>(SafeEntityPayload(&p_Data, &s_Payload));

    if (s_Read.fault)
        return s_Read;

    if (!s_Payload.entity) {
        s_Read.why = fmt::format("a payload of type \"{}\" with no entity", s_Payload.typeName);
        return s_Read;
    }

    RefRead s_Actor = FollowStandIns(s_Payload.entity);
    s_Read.actor = s_Actor.entity;
    s_Read.why = std::move(s_Actor.why);
    return s_Read;
}
