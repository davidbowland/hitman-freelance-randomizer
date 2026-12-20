// Item keys and item resources (ItemKeys.h).

#include "ItemKeys.h"

#include "EngineText.h"
#include "EntityWalk.h" // LocateProperty, ReadRepositoryId
#include "Guard.h"
#include "ModLog.h"

#include <Globals.h>

#include <Glacier/Hash.h>
#include <Glacier/ZEntity.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZPrimitives.h>
#include <Glacier/ZResource.h>
#include <Glacier/ZResourceID.h>

#include <cstring>
#include <string_view>

namespace {

constexpr std::string_view kKeyProperty = "m_RepositoryId"; // ZItemRepositoryKeyEntity's item

// A key's item through the engine (its change handlers run, as for a value set in the editor).
struct KeySetArgs {
    ZEntityType** entity;
    fr::Guid id;
    bool ok;
};

__declspec(noinline) void KeySetOf(KeySetArgs* p_Args) {
    ZRepositoryID s_Id;
    std::memcpy(static_cast<void*>(&s_Id), &p_Args->id, sizeof(p_Args->id));
    p_Args->ok =
        ZEntityRef(p_Args->entity)
            .SetProperty(Hash::Crc32(kKeyProperty.data(), kKeyProperty.size()), ZObjectRef::From<ZRepositoryID>(s_Id));
}

__declspec(noinline) DWORD SafeKeySet(KeySetArgs* p_Args) {
    DWORD s_Code = 0;

    __try {
        KeySetOf(p_Args);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// GetResourcePtr for the item's runtime resource id; the reference it takes is
// kept (the pointer's index is taken out before it is destroyed).
__declspec(noinline) void AcquireOf(uint64_t p_Rid, int32_t* p_Index) {
    ZResourcePtr s_Ptr;
    Globals::ResourceManager->GetResourcePtr(s_Ptr, ZRuntimeResourceID(p_Rid), 0);
    *p_Index = s_Ptr.m_nResourceIndex.val;
    s_Ptr.m_nResourceIndex.val = -1;
}

// Drops the kept reference (a pointer holding the index, destroyed).
__declspec(noinline) void ReleaseOf(int32_t p_Index) {
    ZResourcePtr s_Ptr;
    s_Ptr.m_nResourceIndex.val = p_Index;
}

__declspec(noinline) void ResourceStateOf(int32_t p_Index, ResourceState* p_Out) {
    const auto& s_Info = (*Globals::ResourceContainer)->m_resources[p_Index];
    p_Out->rid = s_Info.rid.GetID();
    p_Out->status = static_cast<int32_t>(s_Info.status);
    p_Out->data = s_Info.resourceData != nullptr;
    p_Out->refs = s_Info.refCount;
}

} // namespace

std::optional<fr::Guid> KeyItem(ZEntityType** p_Key) {
    uint32_t s_Code = 0;
    return p_Key ? ReadRepositoryId(ZEntityRef(p_Key), &s_Code) : std::nullopt;
}

bool WriteKeyItem(ZEntityType** p_Key, const fr::Guid& p_Item, std::string* p_How) {
    KeySetArgs s_Args {p_Key, p_Item, false};
    const DWORD s_SetCode = SafeKeySet(&s_Args);

    if (KeyItem(p_Key) == std::optional<fr::Guid>(p_Item)) {
        *p_How = "SetProperty";
        return true;
    }

    const PropertyLocation s_Location = LocateProperty(p_Key, kKeyProperty);

    if (s_Location.status != PropertyLocation::Status::Ok || s_Location.typeSize != sizeof(fr::Guid)) {
        *p_How = fmt::format("SetProperty {}{}, no raw {} to write", s_Args.ok ? "returned true" : "failed",
                             s_SetCode ? " " + FaultText(s_SetCode) : std::string(), kKeyProperty);
        return false;
    }

    const bool s_Ok = !WriteEngineBytes(s_Location.address, &p_Item, sizeof(p_Item)) &&
                      KeyItem(p_Key) == std::optional<fr::Guid>(p_Item);
    *p_How = s_Ok ? "raw write" : "raw write did not read back";
    return s_Ok;
}

DWORD SafeAcquire(uint64_t p_Rid, int32_t* p_Index) {
    DWORD s_Code = 0;

    __try {
        AcquireOf(p_Rid, p_Index);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

DWORD SafeRelease(int32_t p_Index) {
    DWORD s_Code = 0;

    __try {
        ReleaseOf(p_Index);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

DWORD SafeResourceState(int32_t p_Index, ResourceState* p_Out) {
    DWORD s_Code = 0;

    __try {
        ResourceStateOf(p_Index, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

namespace {

const char* ResourceStatusName(int32_t p_Status) {
    switch (p_Status) {
        case RESOURCE_STATUS_UNKNOWN: return "unknown";
        case RESOURCE_STATUS_LOADING: return "loading";
        case RESOURCE_STATUS_INSTALLING: return "installing";
        case RESOURCE_STATUS_FAILED: return "FAILED";
        case RESOURCE_STATUS_VALID: return "valid (loaded)";
        default: return "?";
    }
}

} // namespace

std::string ResourceText(int32_t p_Index) {
    if (p_Index < 0)
        return "not known to the resource manager (no index)";

    ResourceState s_State {};

    if (const DWORD s_Code = SafeResourceState(p_Index, &s_State))
        return fmt::format("index {}, state unreadable {}", p_Index, FaultText(s_Code));

    return fmt::format("index {}, {}, data {}, {} references", p_Index, ResourceStatusName(s_State.status),
                       s_State.data ? "present" : "none", s_State.refs);
}

bool ResourceLoaded(int32_t p_Index, uint64_t p_Rid) {
    ResourceState s_State {};
    return p_Index >= 0 && !SafeResourceState(p_Index, &s_State) && s_State.rid == p_Rid &&
           s_State.status == RESOURCE_STATUS_VALID && s_State.data;
}
