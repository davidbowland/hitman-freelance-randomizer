// Item keys (ItemKeys.h).

#include "ItemKeys.h"

#include "EngineText.h"
#include "EntityWalk.h" // LocateProperty, ReadRepositoryId
#include "Guard.h"
#include "ModLog.h"

#include <Glacier/Hash.h>
#include <Glacier/ZEntity.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZPrimitives.h>
#include <Glacier/ZResource.h>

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

} // namespace

std::optional<fr::Guid> KeyItem(ZEntityType** p_Key) {
    uint32_t s_Code = 0;
    return p_Key ? ReadRepositoryId(ZEntityRef(p_Key), &s_Code) : std::nullopt;
}

bool WriteKeyItem(ZEntityType** p_Key, const fr::Guid& p_Item, std::string* p_How) {
    KeySetArgs s_Args {p_Key, p_Item, false};
    const DWORD s_SetCode = SafeKeySet(&s_Args);

    if (KeyItem(p_Key) == std::optional<fr::Guid>(p_Item)) {
        *p_How = s_SetCode ? "SetProperty read back after " + FaultText(s_SetCode) : std::string(kKeySetProperty);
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

bool ResourceLoaded(int32_t p_Index, uint64_t p_Rid) {
    ResourceState s_State {};
    return p_Index >= 0 && !SafeResourceState(p_Index, &s_State) && s_State.rid == p_Rid &&
           s_State.status == RESOURCE_STATUS_VALID && s_State.data;
}
