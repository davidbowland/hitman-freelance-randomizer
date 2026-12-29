#include "InventoryList.h"

#include "EngineText.h" // FaultText
#include "EntityWalk.h" // ReadEngineBytes
#include "Guard.h"      // ReadPinPayload

#include <Glacier/ZEntity.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZPrimitives.h>

#include <atomic>
#include <cstring>

namespace {

std::atomic<int> g_OwnSignals {0};

// Workers and guards follow the pattern in Guard.h.

__declspec(noinline) void SignalRepoIdOf(const RepoIdSignal* p_Args) {
    ZRepositoryID s_Id;
    std::memcpy(static_cast<void*>(&s_Id), &p_Args->id, sizeof(p_Args->id));
    ZEntityRef(p_Args->entity).SignalInputPin(p_Args->pin, ZObjectRef::From<ZRepositoryID>(s_Id));
}

__declspec(noinline) DWORD GuardedSignalRepoId(const RepoIdSignal* p_Args) {
    DWORD s_Code = 0;

    __try {
        SignalRepoIdOf(p_Args);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

} // namespace

uint32_t SafeSignalRepoId(const RepoIdSignal* p_Args) {
    return static_cast<uint32_t>(GuardedSignalRepoId(p_Args));
}

std::optional<fr::Guid> RepoIdPayload(const ZObjectRef& p_Data, const void* p_Type, std::string* p_Why) {
    PinPayload s_Payload;
    fr::Guid s_Id;

    if (const uint32_t s_Code = ReadPinPayload(p_Data, &s_Payload)) {
        *p_Why = FaultText(s_Code);
        return std::nullopt;
    }

    if (!s_Payload.type || s_Payload.type != p_Type || !s_Payload.data) {
        *p_Why = "not a ZRepositoryID";
        return std::nullopt;
    }

    if (const uint32_t s_Code = ReadEngineBytes(reinterpret_cast<uintptr_t>(s_Payload.data), &s_Id, sizeof(s_Id))) {
        *p_Why = FaultText(s_Code);
        return std::nullopt;
    }

    return s_Id;
}

OwnListSignal::OwnListSignal() {
    g_OwnSignals.fetch_add(1, std::memory_order_acq_rel);
}

OwnListSignal::~OwnListSignal() {
    g_OwnSignals.fetch_sub(1, std::memory_order_acq_rel);
}

bool OwnListSignal::Active() {
    return g_OwnSignals.load(std::memory_order_relaxed) > 0;
}
