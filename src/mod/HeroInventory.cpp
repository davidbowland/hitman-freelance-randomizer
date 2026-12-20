#include "HeroInventory.h"

#include "EngineText.h" // FaultText
#include "EntityWalk.h" // ReadEntityClassName
#include "Guard.h"

#include <Functions.h>

#include <IModSDK.h>

#include <Glacier/ZHitman5.h>
#include <Glacier/ZInventory.h>
#include <Glacier/ZString.h>

#include <fmt/format.h>

#include <algorithm>
#include <cstring>

namespace {

thread_local bool t_InOwnCreate = false;

// Workers and guards follow the pattern in Guard.h.

__declspec(noinline) void HeroOf(HeroOut* p_Out) {
    const TEntityRef<ZHitman5> s_Hero = SDK()->GetLocalPlayer();
    p_Out->entity = s_Hero.m_entityRef.m_pObj;
    p_Out->hitman = s_Hero.m_pInterfaceRef;
}

__declspec(noinline) DWORD GuardedHero(HeroOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        HeroOf(p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

constexpr size_t kMaxControllers = 32;

// 47's ZCharacter subcontrollers (ZCharacterSubcontrollerContainer::
// m_aReferencedControllers; the SDK's Assets and Player mods take index 6 as
// the inventory).
struct ControllersOut {
    size_t count;
    ZEntityType** entity[kMaxControllers];
    void* iface[kMaxControllers];
};

__declspec(noinline) void ControllersOf(ZHitman5* p_Hero, ControllersOut* p_Out) {
    p_Out->count = 0;
    ZCharacter* const s_Character = p_Hero->m_pCharacter.m_pInterfaceRef;

    if (!s_Character)
        return;

    ZCharacterSubcontrollerContainer* const s_Container = s_Character->m_rSubcontrollerContainer.m_pInterfaceRef;

    if (!s_Container)
        return;

    const auto& s_List = s_Container->m_aReferencedControllers;
    p_Out->count = s_List.size();

    for (size_t i = 0; i < std::min(s_List.size(), kMaxControllers); ++i) {
        p_Out->entity[i] = s_List[i].m_entityRef.m_pObj;
        p_Out->iface[i] = s_List[i].m_pInterfaceRef;
    }
}

__declspec(noinline) DWORD SafeControllers(ZHitman5* p_Hero, ControllersOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        ControllersOf(p_Hero, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// ZCharacterSubcontrollerInventory::CreateItem(id, "", {}, type), as the SDK's
// Assets mod calls it for "Add to inventory".
__declspec(noinline) void CreateItemOf(CreateArgs* p_Args) {
    ZRepositoryID s_Id;
    std::memcpy(static_cast<void*>(&s_Id), &p_Args->id, sizeof(p_Args->id));
    const ZString s_Instance("");
    const TArray<ZRepositoryID> s_Modifiers;
    p_Args->result = Functions::ZCharacterSubcontrollerInventory_CreateItem->Call(
        static_cast<ZCharacterSubcontrollerInventory*>(p_Args->inventory), s_Id, s_Instance, s_Modifiers,
        static_cast<ZCharacterSubcontrollerInventory::ECreateItemType>(p_Args->type));
}

__declspec(noinline) DWORD GuardedCreateItem(CreateArgs* p_Args) {
    DWORD s_Code = 0;

    __try {
        CreateItemOf(p_Args);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

} // namespace

uint32_t SafeHero(HeroOut* p_Out) {
    return static_cast<uint32_t>(GuardedHero(p_Out));
}

uint32_t SafeCreateItem(CreateArgs* p_Args) {
    t_InOwnCreate = true;
    const DWORD s_Code = GuardedCreateItem(p_Args);
    t_InOwnCreate = false;
    return static_cast<uint32_t>(s_Code);
}

bool InOwnCreate() {
    return t_InOwnCreate;
}

HeroFind FindHeroInventory(HeroInventoryRef& p_Out, std::string& p_Text) {
    HeroOut s_Hero {};

    if (SafeHero(&s_Hero) || !s_Hero.entity || !s_Hero.hitman)
        return HeroFind::NotYet;

    ControllersOut s_Controllers {};

    if (const DWORD s_Code = SafeControllers(s_Hero.hitman, &s_Controllers)) {
        p_Text = fmt::format("reading 47's subcontrollers faulted ({})", FaultText(s_Code));
        return HeroFind::Failed;
    }

    if (s_Controllers.count == 0)
        return HeroFind::NotYet;

    std::string s_Names;
    std::optional<size_t> s_ByName;

    for (size_t i = 0; i < std::min(s_Controllers.count, kMaxControllers); ++i) {
        std::string s_Class;
        uint64_t s_Id = 0;
        ReadEntityClassName(s_Controllers.entity[i], s_Class, &s_Id);
        s_Names += fmt::format("{}{} {}", s_Names.empty() ? "" : ", ", i, s_Class.empty() ? "?" : s_Class);

        if (!s_ByName && s_Class == "ZCharacterSubcontrollerInventory" && s_Controllers.iface[i])
            s_ByName = i;
    }

    const std::optional<size_t> s_Index = s_ByName                                            ? s_ByName
                                          : s_Controllers.count > 6 && s_Controllers.iface[6] ? std::optional<size_t>(6)
                                                                                              : std::nullopt;
    p_Text = fmt::format("47 {}; {} subcontrollers: {}; inventory: {}", fmt::ptr(s_Hero.entity), s_Controllers.count,
                         s_Names,
                         s_ByName  ? fmt::format("#{} (by class name)", *s_ByName)
                         : s_Index ? std::string("#6 (by position, as the SDK's Assets mod; no class name matched)")
                                   : std::string("NOT FOUND (47's inventory subcontroller)"));

    if (!s_Index)
        return HeroFind::Failed;

    p_Out.hero = s_Hero.entity;
    p_Out.inventory = s_Controllers.iface[*s_Index];
    return HeroFind::Found;
}
