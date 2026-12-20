#include "TemplateBlueprint.h"

#include "ActorReads.h" // SafeOwning
#include "EngineText.h"
#include "Guard.h"

// EntityFactory.h needs ZEntity.h (and through it ZObject.h) first.
#include <Glacier/ZEntity.h>

#include <Glacier/CompileReflection.h>
#include <Glacier/EntityFactory.h>

#include <fmt/format.h>

#include <algorithm>
#include <cstring>

namespace {

constexpr size_t kMaxConstants = 64;

std::string FaultWhy(const char* p_Step, DWORD p_Code) {
    return fmt::format("{}: {}", p_Step, FaultText(p_Code));
}

// Workers and guards follow the pattern in Guard.h.

__declspec(noinline) void FactoryOf(ZEntityType** p_Entity, ZEntityBlueprintFactoryBase** p_Out) {
    *p_Out = ZEntityRef(p_Entity).GetBlueprintFactory();
}

__declspec(noinline) DWORD SafeFactory(ZEntityType** p_Entity, ZEntityBlueprintFactoryBase** p_Out) {
    DWORD s_Code = 0;

    __try {
        FactoryOf(p_Entity, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

struct BlueprintCheck {
    const STemplateEntityBlueprint* blueprint;
    size_t blueprintSubs;
    size_t factorySubs;
    int32_t blueprintRoot;
    int32_t factoryRoot;
};

__declspec(noinline) void BlueprintCheckOf(ZEntityBlueprintFactoryBase* p_Factory, BlueprintCheck* p_Out) {
    *p_Out = {};
    const auto* s_Template = static_cast<const ZTemplateEntityBlueprintFactory*>(p_Factory);
    p_Out->blueprint = s_Template->m_pTemplateEntityBlueprint;
    p_Out->factorySubs = s_Template->m_aSubEntityOffsets.size();
    p_Out->factoryRoot = s_Template->m_rootEntityIndex;

    if (!p_Out->blueprint)
        return;

    p_Out->blueprintSubs = p_Out->blueprint->subEntities.size();
    p_Out->blueprintRoot = p_Out->blueprint->rootEntityIndex;
}

__declspec(noinline) DWORD SafeBlueprintCheck(ZEntityBlueprintFactoryBase* p_Factory, BlueprintCheck* p_Out) {
    DWORD s_Code = 0;

    __try {
        BlueprintCheckOf(p_Factory, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

__declspec(noinline) void IndexOf(ZEntityBlueprintFactoryBase* p_Factory, uint64_t p_Id, int* p_Out) {
    *p_Out = p_Factory->GetSubEntityIndex(p_Id);
}

__declspec(noinline) DWORD SafeIndex(ZEntityBlueprintFactoryBase* p_Factory, uint64_t p_Id, int* p_Out) {
    DWORD s_Code = 0;

    __try {
        IndexOf(p_Factory, p_Id, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

__declspec(noinline) void SubNameOf(const STemplateEntityBlueprint* p_Blueprint, size_t p_Index,
                                    BlueprintSubName* p_Out) {
    const STemplateBlueprintSubEntity& s_Sub = p_Blueprint->subEntities[p_Index];
    p_Out->id = s_Sub.entityId;
    const size_t s_Length = std::min<size_t>(s_Sub.entityName.size(), sizeof(p_Out->name) - 1);

    if (s_Length > 0)
        std::memcpy(p_Out->name, s_Sub.entityName.c_str(), s_Length);

    p_Out->name[s_Length] = '\0';
}

__declspec(noinline) DWORD SafeSubName(const STemplateEntityBlueprint* p_Blueprint, size_t p_Index,
                                       BlueprintSubName* p_Out) {
    DWORD s_Code = 0;

    __try {
        SubNameOf(p_Blueprint, p_Index, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

struct ConstantsOut {
    size_t count;
    int32_t values[kMaxConstants];
};

// The int32 constants of the pin connections (and pin forwardings) from or to p_Index.
__declspec(noinline) void ConstantsOf(const STemplateEntityBlueprint* p_Blueprint, int32_t p_Index,
                                      ConstantsOut* p_Out) {
    p_Out->count = 0;
    const STypeID* s_Int32 = nullptr;

    for (const TArray<SEntityTemplatePinConnection>* s_Array :
         {&p_Blueprint->pinConnections, &p_Blueprint->inputPinForwardings, &p_Blueprint->outputPinForwardings}) {
        const size_t s_Size = s_Array->size();

        if (s_Size > kMaxBlueprintElements)
            continue;

        for (size_t i = 0; i < s_Size && p_Out->count < kMaxConstants; ++i) {
            const SEntityTemplatePinConnection& s_Connection = (*s_Array)[i];

            if (s_Connection.fromID != p_Index && s_Connection.toID != p_Index)
                continue;

            const STypeID* s_Type = s_Connection.constantPinValue.GetTypeID();

            if (!s_Type)
                continue;

            if (!s_Int32) {
                const IType* s_Info = s_Type->GetTypeInfo();
                const char* s_Name = s_Info ? s_Info->pszTypeName : nullptr;

                if (!s_Name || std::strcmp(s_Name, "int32") != 0)
                    continue;

                s_Int32 = s_Type;
            }
            else if (s_Type != s_Int32) {
                continue;
            }

            const void* s_Data = s_Connection.constantPinValue.GetData();

            if (s_Data)
                std::memcpy(&p_Out->values[p_Out->count++], s_Data, sizeof(int32_t));
        }
    }
}

__declspec(noinline) DWORD SafeConstants(const STemplateEntityBlueprint* p_Blueprint, int32_t p_Index,
                                         ConstantsOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        ConstantsOf(p_Blueprint, p_Index, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

} // namespace

const STemplateEntityBlueprint* TemplateBlueprintOfFactory(ZEntityBlueprintFactoryBase* p_Factory, std::string* p_Why) {
    BlueprintCheck s_Check {};

    if (!p_Factory) {
        *p_Why = "no blueprint factory";
        return nullptr;
    }

    if (const DWORD s_Code = SafeBlueprintCheck(p_Factory, &s_Check)) {
        *p_Why = FaultWhy("reading the template blueprint", s_Code);
        return nullptr;
    }

    if (!s_Check.blueprint) {
        *p_Why = "no template blueprint";
        return nullptr;
    }

    if (s_Check.blueprintSubs != s_Check.factorySubs || s_Check.blueprintSubs > kMaxBlueprintElements ||
        s_Check.blueprintRoot != s_Check.factoryRoot) {
        *p_Why = fmt::format("not a template factory (blueprint {} sub-entities, root {}; factory {}, root {})",
                             s_Check.blueprintSubs, s_Check.blueprintRoot, s_Check.factorySubs, s_Check.factoryRoot);
        return nullptr;
    }

    return s_Check.blueprint;
}

const STemplateEntityBlueprint* TemplateBlueprintOf(ZEntityType** p_Root, std::string* p_Why) {
    ZEntityBlueprintFactoryBase* s_Factory = nullptr;

    if (const DWORD s_Code = SafeFactory(p_Root, &s_Factory)) {
        *p_Why = FaultWhy("reading the blueprint factory", s_Code);
        return nullptr;
    }

    if (!s_Factory) {
        *p_Why = "not a template instance root (no blueprint factory)";
        return nullptr;
    }

    return TemplateBlueprintOfFactory(s_Factory, p_Why);
}

std::optional<OwnedSubEntity> ReadOwnedSubEntity(ZEntityType** p_Entity, uint64_t p_Id, std::string* p_Why) {
    OwnedSubEntity s_Out;

    if (const DWORD s_Code = SafeOwning(p_Entity, &s_Out.owner)) {
        *p_Why = FaultWhy("reading the owning entity", s_Code);
        return std::nullopt;
    }

    if (!s_Out.owner || s_Out.owner == p_Entity) {
        *p_Why = "no owning entity";
        return std::nullopt;
    }

    ZEntityBlueprintFactoryBase* s_Factory = nullptr;

    if (const DWORD s_Code = SafeFactory(s_Out.owner, &s_Factory)) {
        *p_Why = FaultWhy("reading the owning entity's factory", s_Code);
        return std::nullopt;
    }

    if (!s_Factory) {
        *p_Why = "the owning entity has no blueprint factory";
        return std::nullopt;
    }

    s_Out.blueprint = TemplateBlueprintOfFactory(s_Factory, p_Why);

    if (!s_Out.blueprint)
        return std::nullopt;

    if (const DWORD s_Code = SafeIndex(s_Factory, p_Id, &s_Out.index)) {
        *p_Why = FaultWhy("looking up the sub-entity index", s_Code);
        return std::nullopt;
    }

    if (s_Out.index < 0) {
        *p_Why = fmt::format("{:016x} is not a sub-entity of the owning template", p_Id);
        return std::nullopt;
    }

    BlueprintSubName s_Name {};

    if (const DWORD s_Code = SafeSubName(s_Out.blueprint, static_cast<size_t>(s_Out.index), &s_Name)) {
        *p_Why = FaultWhy("reading the sub-entity's name", s_Code);
        return std::nullopt;
    }

    if (s_Name.id != p_Id) {
        *p_Why = fmt::format("blueprint entry {} has id {:016x}, not {:016x}", s_Out.index, s_Name.id, p_Id);
        return std::nullopt;
    }

    s_Out.name = s_Name.name;
    ConstantsOut s_Constants {};

    if (!SafeConstants(s_Out.blueprint, s_Out.index, &s_Constants))
        s_Out.connectionConstants.assign(s_Constants.values, s_Constants.values + s_Constants.count);

    return s_Out;
}

uint32_t ReadBlueprintSubName(const STemplateEntityBlueprint* p_Blueprint, size_t p_Index, BlueprintSubName* p_Out) {
    return static_cast<uint32_t>(SafeSubName(p_Blueprint, p_Index, p_Out));
}
