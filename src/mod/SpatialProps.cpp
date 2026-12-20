// Spatial transforms and SVector3 properties (see SpatialProps.h). Raw-pointer
// steps follow the guard pattern in Guard.h.

#include "SpatialProps.h"

#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "Guard.h"
#include "ModLog.h"

#include <Glacier/Hash.h>
#include <Glacier/ZMath.h>
#include <Glacier/ZObject.h>

#include <algorithm>
#include <cmath>
#include <cstring>

std::optional<fr::SpatialTransform> ReadSpatial(ZEntityType** p_Entity) {
    const PositionRead s_Read = ReadPosition(p_Entity, true);

    if (s_Read.faultCode || !s_Read.at || !s_Read.axes)
        return std::nullopt;

    return fr::SpatialTransform {*s_Read.axes, {s_Read.at->x, s_Read.at->y, s_Read.at->z}};
}

namespace {

std::array<float, 12> RowsOf(const fr::SpatialTransform& p_Transform) {
    std::array<float, 12> s_Rows {};
    std::copy(p_Transform.axes.begin(), p_Transform.axes.end(), s_Rows.begin());
    std::copy(p_Transform.at.begin(), p_Transform.at.end(), s_Rows.begin() + 9);
    return s_Rows;
}

// The world transform from the cache, never refreshed through the engine (off the game thread); empty when unread.
std::optional<fr::SpatialTransform> ReadCachedSpatial(ZEntityType** p_Entity) {
    const PositionRead s_Read = ReadPosition(p_Entity, false);

    if (s_Read.faultCode || !s_Read.at || !s_Read.axes)
        return std::nullopt;

    return fr::SpatialTransform {*s_Read.axes, {s_Read.at->x, s_Read.at->y, s_Read.at->z}};
}

} // namespace

bool WriteSpatialTransform(ZEntityType** p_Entity, const fr::SpatialTransform& p_Want, std::string* p_How,
                           bool p_GameThread) {
    // Off the game thread a write that reports success is taken at its word: a read-back would need a refresh.
    const auto s_ReadsBack = [&] {
        if (!p_GameThread)
            return true;

        const std::optional<fr::SpatialTransform> s_Back = ReadSpatial(p_Entity);
        return s_Back && fr::SameTransform(*s_Back, p_Want);
    };

    std::string s_Local;
    const RefRead s_Parent = ReadEntityRefProperty(p_Entity, "m_eidParent");
    std::optional<fr::SpatialTransform> s_ParentWorld;

    if (!s_Parent.why.empty())
        s_Local = "m_eidParent unread: " + s_Parent.why;
    else if (!s_Parent.entity)
        s_ParentWorld = fr::SpatialTransform {}; // no parent: under the world
    else {
        s_ParentWorld = p_GameThread ? ReadSpatial(s_Parent.entity) : ReadCachedSpatial(s_Parent.entity);

        if (!s_ParentWorld)
            s_Local = "m_eidParent's transform unread";
    }

    if (s_ParentWorld) {
        bool s_Ok = false;
        const uint32_t s_Code =
            WriteLocalTransform(p_Entity, RowsOf(fr::LocalTransform(*s_ParentWorld, p_Want)), &s_Ok);

        if (!s_Code && (p_GameThread ? s_ReadsBack() : s_Ok)) {
            *p_How = p_GameThread ? "m_mTransform written" : "m_mTransform written (not read back)";
            return true;
        }

        s_Local = s_Code ? "m_mTransform " + FaultText(s_Code)
                  : s_Ok ? std::string("m_mTransform set, did not read back")
                         : std::string("m_mTransform SetProperty failed");
    }

    bool s_Found = false;
    const uint32_t s_Code = WriteWorldTransform(p_Entity, RowsOf(p_Want), &s_Found);

    if (!s_Code && s_Found && s_ReadsBack()) {
        *p_How = s_Local + (p_GameThread ? "; SetObjectToWorldMatrixFromEditor written"
                                         : "; SetObjectToWorldMatrixFromEditor written (not read back)");
        return true;
    }

    *p_How = s_Local + "; SetObjectToWorldMatrixFromEditor " +
             (s_Code     ? FaultText(s_Code)
              : !s_Found ? std::string("not spatial")
                         : std::string("did not read back"));
    return false;
}

std::optional<std::array<double, 3>> ReadVector3Property(ZEntityType** p_Entity, std::string_view p_Name) {
    if (!p_Entity)
        return std::nullopt;

    const PropertyLocation s_Location = LocateProperty(p_Entity, p_Name);
    std::array<float, 3> s_Value {};

    if (s_Location.status != PropertyLocation::Status::Ok || s_Location.typeSize != sizeof(s_Value) ||
        std::strcmp(s_Location.typeName, "SVector3") != 0 ||
        ReadEngineBytes(s_Location.address, s_Value.data(), sizeof(s_Value)))
        return std::nullopt;

    return std::array<double, 3> {s_Value[0], s_Value[1], s_Value[2]};
}

namespace {

struct Vector3SetArgs {
    ZEntityType** entity;
    uint32_t propertyId;
    float x, y, z;
    bool ok;
};

__declspec(noinline) void Vector3SetOf(Vector3SetArgs* p_Args) {
    const SVector3 s_Value(p_Args->x, p_Args->y, p_Args->z);
    p_Args->ok = ZEntityRef(p_Args->entity).SetProperty(p_Args->propertyId, ZObjectRef::From<SVector3>(s_Value));
}

__declspec(noinline) DWORD SafeVector3Set(Vector3SetArgs* p_Args) {
    DWORD s_Code = 0;

    __try {
        Vector3SetOf(p_Args);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

} // namespace

bool WriteVector3Property(ZEntityType** p_Entity, std::string_view p_Name, const std::array<double, 3>& p_Value,
                          std::string* p_How) {
    Vector3SetArgs s_Args {p_Entity,
                           Hash::Crc32(p_Name.data(), p_Name.size()),
                           static_cast<float>(p_Value[0]),
                           static_cast<float>(p_Value[1]),
                           static_cast<float>(p_Value[2]),
                           false};
    const DWORD s_Code = p_Entity ? SafeVector3Set(&s_Args) : 0xC0000005;
    const std::optional<std::array<double, 3>> s_Back = ReadVector3Property(p_Entity, p_Name);
    bool s_Same = s_Back.has_value();

    for (size_t k = 0; s_Back && k < 3; ++k)
        s_Same = s_Same && std::fabs((*s_Back)[k] - p_Value[k]) <= 0.001;

    if (s_Same)
        return true;

    *p_How = fmt::format("{} SetProperty {}{}", p_Name,
                         s_Code      ? FaultText(s_Code)
                         : s_Args.ok ? "true"
                                     : "false",
                         s_Back ? ", did not read back" : ", unreadable");
    return false;
}
