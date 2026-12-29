// Item resources (ItemResources.h).

#include "ItemResources.h"

#include "EngineText.h"
#include "Guard.h"
#include "ModLog.h"

#include <Globals.h>

#include <Glacier/ZResource.h>
#include <Glacier/ZResourceID.h>

namespace {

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
    p_Out->data = s_Info.resourceData;
    p_Out->refs = s_Info.refCount;
}

} // namespace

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
