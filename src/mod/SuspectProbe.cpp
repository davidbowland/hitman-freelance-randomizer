// The showdown suspect probe (see SuspectProbe.h). Reads and logs only; every raw engine read follows the guard
// pattern in Guard.h.

#include "SuspectProbe.h"

#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "EventText.h"
#include "GameIds.h"
#include "Guard.h"
#include "JsonScan.h" // fr::RedactJson
#include "KeywordReads.h"
#include "Merces.h" // fr::JsonEventName
#include "ModLog.h"
#include "SceneKinds.h" // fr::IsShowdownScene
#include "SceneOf.h"
#include "TextNoCase.h"

#include "../core/RolesProbe.h" // fr::GuidValues

#include "ObjectValue.h"

#include <Functions.h>
#include <Globals.h>
#include <IModSDK.h>

#include <Glacier/Hash.h>
#include <Glacier/ZActor.h>
#include <Glacier/ZBehavior.h>
#include <Glacier/ZCameraEntity.h>
#include <Glacier/ZCollision.h>
#include <Glacier/ZTypeRegistry.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace {

constexpr const char* kTag = "suspect probe";
constexpr double kDumpAt[] {10.0, 30.0}; // s of play
constexpr double kSightRepeat = 2.0;     // s between lines about a suspect whose sight did not change
constexpr float kHeadHeight = 1.7f;      // m above the actor's origin
constexpr float kControlRayLength = 50.0f;
constexpr size_t kMaxPendingEvents = 64;
constexpr size_t kMaxSuspects = 12;
constexpr size_t kMaxTargets = 96;         // entities whose keywords one dump looks up
constexpr size_t kMaxIdsPerTarget = 48;    // keywords of one entity
constexpr size_t kMaxSuspectKeywords = 64; // registered keywords with SUSPECT in them
constexpr size_t kMaxHoldersShown = 12;    // holders of one keyword
constexpr size_t kBrickWalkCap = 100'000;  // entities of one brick
constexpr size_t kWalkCap = 600'000;       // entities of the whole descriptor walk
constexpr size_t kMaxDescriptorProperties = 32;
constexpr size_t kMaxPendingPins = 256; // per frame
constexpr size_t kMaxHandItems = 8;     // attached items written out
constexpr int32_t kBehaviorSlots = 500; // ZBehaviorService::m_aBehaviorStates
constexpr double kEmptyScanGap = 1.0;   // s between outfit scans while none is found
constexpr double kNameReadGap = 10.0;   // s between keyword name reads for an unknown keyword
constexpr size_t kMaxNameReads = 6;     // such reads per scene
constexpr size_t kMaxWatchedProperties = 32;

struct NamedId {
    uint64_t id;
    const char* name;
};

// In the evergreen_setup brick.
constexpr NamedId kSignals[] {
    {0x6c7e3b1d473caa51ull, "IsPhotoModeActive"},
    {0xeaf760029632021bull, "Camera equipped"},
    {0x42ad4e65392b6909ull, "Camera gracefully equipped"},
};

// In the evergreen_setup brick: the entities that handle tells and agendas (g_evergreen_setup.txt). Their pins
// and values are logged; which of them reacts when 47 watches a tell is what the probe is for.
constexpr NamedId kTellEntities[] {
    {0xfaa2ed1fcbe7bf2eull, "Intelknowledge_Tells_SimultaneousReveal"},
    {0x8bb7233970b8509eull, "IntelKnowledge_Agenda_SimultaneousReveal"},
    {0xcc6b8ff66b426960ull, "_AllFound_Tells"},
    {0xdaa2f8cf9afb678aull, "_NoneFound_Tells"},
    {0xded0483e27e34493ull, "VBO_NoneActiveTells"},
    {0x41ed909a9436f292ull, "_AllFound_Agenda"},
    {0x03323194e28649a2ull, "_NoneFound_Agenda"},
    {0xda03612bbc41753eull, "IntelKnowledge_Transmitter"},
    {0x930087c8d5e2308full, "IntelPreKnowledge_Transmitter"},
    {0x81a2f7083c371802ull, "CPD_Knowledge_Tells01"},
    {0xe369bc97f14f2ef8ull, "CPD_Knowledge_Tells02"},
    {0x875a023825b382e4ull, "Helper_Evergreen_CPD_Knowledge_Tells01"},
    {0xd4cbcce523507754ull, "Helper_Evergreen_CPD_Knowledge_Tells02"},
    {0x12fd61b0b675806cull, "CPD_Knowledge_Agenda"},
    {0x88e4b5659da377d5ull, "Helper_Evergreen_CPD_Knowledge_Agenda"},
    {0xddb9d01edacf0c2aull, "CPD_Knowledge_TraitAllergic"},
    {0x3b0fe275cd464004ull, "CPD_Knowledge_TraitBookworm"},
    {0x733e8c6a6e2ef231ull, "CPD_Knowledge_TraitHungry"},
    {0x1091cb64134a9b8bull, "CPD_Knowledge_TraitNervous"},
    {0x2a199de9e73760ccull, "CPD_Knowledge_TraitSmoker"},
    {0x2e839fc2400086cbull, "CPD_Knowledge_TraitSweettooth"},
    {0x22a539b683bf92c5ull, "CPD_Knowledge_TraitThirsty"},
    {0xeeb99bb0829404e0ull, "CPD_Knowledge_AgendaBusiness"},
    {0x9a7bd67cf6da3411ull, "CPD_Knowledge_AgendaCollect"},
    {0x271db474d851cfe6ull, "CPD_Knowledge_AgendaNoMeeting"},
    {0x68320536954dd0daull, "CPD_Knowledge_AgendaSocial"},
    {0xfe7193a133b2aee3ull, "HUD_SetTell_Bookworm"},
    {0x9a05fa6468e6c027ull, "HUD_SetTell_Foodie"},
    {0x2d337d42aa6ab7e5ull, "HUD_SetTell_Nervous"},
    {0x57440589d73cd545ull, "HUD_SetTell_Dehydrated"},
    {0x398723877429d49eull, "HUD_SetTell_Allergic"},
    {0x94437f8de1fc6debull, "HUD_SetTell_Smoker"},
    {0xec2a565cb596aaacull, "HUD_SetTell_Sweettooth"},
    {0xd04da6142d6fef76ull, "HUD_SetAgenda_Social"},
    {0xb772b51cf3f9e4fcull, "HUD_SetAgenda_Handover"},
    {0xef7c459b9f1e25d5ull, "HUD_SetAgenda_Business"},
    {0x894e90a32166e42dull, "ev_tells"},
    {0x3504e3c95176b42full, "ev_meeting"},
    {0x75e36a8c7ee4bcc6ull, "Tell First"},
    {0xab48336584d93f0bull, "Tell Final"},
    {0xc00e1fdb14adb4aeull, "Agenda"},
    {0x2da303bfb1667c85ull, "Helper_Evergreen_CPD_PreKnowledgeStorer"},
    {0x2f6271cdefd9e477ull, "EventChannelReceiver_void_01"},
};

// Pin names the log spells out; any other pin is written as its id.
constexpr const char* kPinNames[] {
    "Activate",
    "Add",
    "AddKeyword",
    "CheckKnowledge",
    "Clear",
    "Completed",
    "Deactivate",
    "Decrement",
    "DIALOGUE_ALLERGIC",
    "DIALOGUE_BOOKWORM",
    "DIALOGUE_BUSINESS",
    "DIALOGUE_HANDOVER",
    "DIALOGUE_HUNGRY",
    "DIALOGUE_NERVOUS",
    "DIALOGUE_SECRET",
    "DIALOGUE_SMOKER",
    "DIALOGUE_SWEETTOOTH",
    "DIALOGUE_THIRSTY",
    "Disable",
    "Done",
    "done",
    "Enable",
    "Ended",
    "Evaluate",
    "EventReceived",
    "Fire",
    "Get",
    "GetKeyword",
    "Hide",
    "In",
    "Increment",
    "Keyword",
    "MainEventEnded",
    "OnChange",
    "OnChanged",
    "OnDisabled",
    "OnEnabled",
    "OnFalse",
    "OnTrue",
    "OnValue",
    "Out",
    "Out1",
    "Out2",
    "Poll",
    "Poll_OnCampaignActivated",
    "PollFalse",
    "PollTrue",
    "Refresh",
    "Remove",
    "RemoveKeyword",
    "Request",
    "Reset",
    "Send",
    "Set",
    "SetAllAgendasFound",
    "SetAllLooksFound",
    "SetAllTellsFound",
    "SetFalse",
    "SetTrue",
    "SetValue",
    "Show",
    "Signal",
    "Start",
    "Started",
    "Stop",
    "Transmit",
    "Trigger",
    "Update",
    "Value",
};

std::string PinName(uint32_t p_Id) {
    for (const char* s_Name : kPinNames) {
        if (Hash::Crc32(s_Name, std::strlen(s_Name)) == p_Id)
            return s_Name;
    }

    return fmt::format("pin {:08X}", p_Id);
}

struct DescriptorClass {
    const char* name;
    size_t shown; // entities written out
};

constexpr DescriptorClass kDescriptors[] {
    {"ZEverGreenSuspectDescriptor", 6},
    {"ZEverGreenTraitDescriptor", 4},
    {"ZEverGreenTraitCollection", 3},
};

using Clock = std::chrono::steady_clock;

double UsSince(Clock::time_point p_Start) {
    return std::chrono::duration<double, std::micro>(Clock::now() - p_Start).count();
}

double SteadySeconds() {
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

const STypeID* SpatialType() {
    static const STypeID* s_Type = nullptr;

    if (!s_Type && Globals::TypeRegistry && *Globals::TypeRegistry)
        s_Type = (*Globals::TypeRegistry)->GetTypeID(ZString(std::string_view("ZSpatialEntity")));

    return s_Type;
}

// --- An actor's own fields that ActorReads.h does not read ---

struct LooksOut {
    int32_t charset;
    int32_t variation;
    bool aiIcon;
    ZEntityType** outfit;
    ZEntityType** character;
    ZEntityType** costume;
    ZEntityType** accessories;
};

__declspec(noinline) void LooksOf(const ZActor* p_Actor, LooksOut* p_Out) {
    p_Out->charset = p_Actor->m_nOutfitCharset;
    p_Out->variation = p_Actor->m_nOutfitVariation;
    p_Out->aiIcon = p_Actor->m_bHasAIIcon;
    p_Out->outfit = p_Actor->m_rOutfit.m_entityRef.m_pObj;
    p_Out->character = p_Actor->m_rCharacter.m_entityRef.m_pObj;
    p_Out->costume = p_Actor->m_pCostumeFeatures.m_entityRef.m_pObj;
    p_Out->accessories = p_Actor->m_pAccessoryItemPool.m_entityRef.m_pObj;
}

__declspec(noinline) DWORD SafeLooks(const ZActor* p_Actor, LooksOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        LooksOf(p_Actor, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// --- What a suspect does: its behavior, and what it holds ---

struct BehaviorOut {
    bool hasBehavior;
    int32_t type;
};

__declspec(noinline) void BehaviorOf(const ZBehaviorService* p_Service, int32_t p_RuntimeId, BehaviorOut* p_Out) {
    const SBehaviorBase* s_Behavior = p_Service->m_aBehaviorStates[static_cast<size_t>(p_RuntimeId)].m_pCurrentBehavior;
    p_Out->hasBehavior = s_Behavior != nullptr;
    p_Out->type = s_Behavior ? static_cast<int32_t>(s_Behavior->eBehaviorType) : 0;
}

__declspec(noinline) DWORD SafeBehavior(const ZBehaviorService* p_Service, int32_t p_RuntimeId, BehaviorOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        BehaviorOf(p_Service, p_RuntimeId, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// The inventory handler's hands: ZActor::m_pInventoryHandler (ZActorInventoryHandler), its carried item, main weapon
// and attached items (props an act puts in a hand are expected there).
struct HandsOut {
    bool hasHandler;
    bool unholstered; // ZActor::m_bWeaponUnholstered
    ZEntityType** carried;
    ZEntityType** main;
    size_t attachedTotal;
    size_t attachedCount;
    ZEntityType** attached[kMaxHandItems];
};

__declspec(noinline) void HandsOf(const ZActor* p_Actor, HandsOut* p_Out) {
    p_Out->unholstered = p_Actor->m_bWeaponUnholstered;
    const ZActorInventoryHandler* s_Handler = p_Actor->m_pInventoryHandler;
    p_Out->hasHandler = s_Handler != nullptr;

    if (!s_Handler)
        return;

    p_Out->carried = s_Handler->m_rCarriedItem.m_entityRef.m_pObj;
    p_Out->main = s_Handler->m_rMainWeapon.m_entityRef.m_pObj;
    p_Out->attachedTotal = s_Handler->m_aActorAttachedItems.size();
    p_Out->attachedCount = std::min(p_Out->attachedTotal, kMaxHandItems);

    for (size_t i = 0; i < p_Out->attachedCount; ++i)
        p_Out->attached[i] = s_Handler->m_aActorAttachedItems[i].m_entityRef.m_pObj;
}

__declspec(noinline) DWORD SafeHands(const ZActor* p_Actor, HandsOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        HandsOf(p_Actor, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// --- Positions: the cached transform, a stale one included (at most some frames old), never refreshed ---

struct PlaceOut {
    float x, y, z;
    bool dirty;
};

__declspec(noinline) void PlaceOf(const ZSpatialEntity* p_Spatial, PlaceOut* p_Out) {
    p_Out->x = p_Spatial->m_mTransform.Trans.x;
    p_Out->y = p_Spatial->m_mTransform.Trans.y;
    p_Out->z = p_Spatial->m_mTransform.Trans.z;
    p_Out->dirty = p_Spatial->m_bWorldTransformDirty;
}

__declspec(noinline) DWORD SafePlace(const ZSpatialEntity* p_Spatial, PlaceOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        PlaceOf(p_Spatial, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

std::optional<PlaceOut> ReadPlace(ZEntityType** p_Entity) {
    void* s_Spatial = nullptr;
    PlaceOut s_Out {};

    if (!p_Entity || !SpatialType() || SafeInterface(p_Entity, SpatialType(), &s_Spatial) || !s_Spatial ||
        SafePlace(static_cast<const ZSpatialEntity*>(s_Spatial), &s_Out))
        return std::nullopt;

    if (!std::isfinite(s_Out.x) || !std::isfinite(s_Out.y) || !std::isfinite(s_Out.z))
        return std::nullopt;

    return s_Out;
}

// --- The game's keywords ---

struct HeldKeywordsOut {
    bool noManager;
    bool capped;
    size_t targetCount;
    ZEntityType** targets[kMaxTargets];
    uint32_t counts[kMaxTargets]; // the entity's own count
    int32_t ids[kMaxTargets][kMaxIdsPerTarget];
};

// The keywords each of p_Out's targets holds, by one walk of the holder map.
__declspec(noinline) void HeldKeywordsOf(HeldKeywordsOut* p_Out) {
    const ZGameKeywordManager* s_Manager = Globals::GameKeywordManager;

    if (!s_Manager) {
        p_Out->noManager = true;
        return;
    }

    p_Out->capped = !WalkNodes(s_Manager->m_HolderToKeywordMap.m_info, [p_Out](const auto& p_Pair) {
        for (size_t i = 0; i < p_Out->targetCount; ++i) {
            if (p_Out->targets[i] != p_Pair.first.m_pObj)
                continue;

            WalkNodes(p_Pair.second.m_info, [p_Out, i](const int32_t& p_Id) {
                if (p_Out->counts[i] < kMaxIdsPerTarget)
                    p_Out->ids[i][p_Out->counts[i]] = p_Id;

                ++p_Out->counts[i];
            });
        }
    });
}

__declspec(noinline) DWORD SafeHeldKeywords(HeldKeywordsOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        HeldKeywordsOf(p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

struct KeywordHoldersOut {
    bool noManager;
    bool capped;
    size_t idCount;
    int32_t ids[kMaxSuspectKeywords];
    uint32_t counts[kMaxSuspectKeywords]; // the keyword's own count
    ZEntityType** holders[kMaxSuspectKeywords][kMaxHoldersShown];
};

// The entities that hold each of p_Out's keywords.
__declspec(noinline) void KeywordHoldersOf(KeywordHoldersOut* p_Out) {
    const ZGameKeywordManager* s_Manager = Globals::GameKeywordManager;

    if (!s_Manager) {
        p_Out->noManager = true;
        return;
    }

    p_Out->capped = !WalkNodes(s_Manager->m_KeywordToHolderMap.m_info, [p_Out](const auto& p_Pair) {
        for (size_t i = 0; i < p_Out->idCount; ++i) {
            if (p_Out->ids[i] != p_Pair.first)
                continue;

            WalkNodes(p_Pair.second.m_info, [p_Out, i](const ZEntityRef& p_Holder) {
                if (p_Out->counts[i] < kMaxHoldersShown)
                    p_Out->holders[i][p_Out->counts[i]] = p_Holder.m_pObj;

                ++p_Out->counts[i];
            });
        }
    });
}

__declspec(noinline) DWORD SafeKeywordHolders(KeywordHoldersOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        KeywordHoldersOf(p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// --- The camera ---

struct CameraOut {
    ZEntityType** entity;
    float fov;
};

__declspec(noinline) void CameraOf(CameraOut* p_Out) {
    ZCameraEntity* const s_Camera = Functions::GetCurrentCamera->Call();

    if (!s_Camera)
        return;

    p_Out->entity = &static_cast<ZEntityImpl*>(s_Camera)->m_pEntityType;
    p_Out->fov = s_Camera->GetFovYDeg();
}

__declspec(noinline) DWORD SafeCamera(CameraOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        CameraOf(p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

struct ScreenOut {
    float x, y;
    bool ok;
};

__declspec(noinline) void ScreenOf(const float* p_World, ScreenOut* p_Out) {
    SVector2 s_Screen;
    p_Out->ok = SDK()->WorldToScreen(SVector3(p_World[0], p_World[1], p_World[2]), s_Screen);
    p_Out->x = s_Screen.x;
    p_Out->y = s_Screen.y;
}

__declspec(noinline) DWORD SafeScreen(const float* p_World, ScreenOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        ScreenOf(p_World, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// Where p_World is on screen, when it is; and the screen's center.
struct ScreenPoint {
    float x, y;
    float centerX, centerY;
};

std::optional<ScreenPoint> OnScreen(const std::array<float, 3>& p_World) {
    ScreenOut s_Out {};

    if (!ImGui::GetCurrentContext() || SafeScreen(p_World.data(), &s_Out) || !s_Out.ok)
        return std::nullopt;

    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();

    if (s_Out.x < s_Viewport->Pos.x || s_Out.y < s_Viewport->Pos.y ||
        s_Out.x > s_Viewport->Pos.x + s_Viewport->Size.x || s_Out.y > s_Viewport->Pos.y + s_Viewport->Size.y)
        return std::nullopt;

    return ScreenPoint {s_Out.x, s_Out.y, s_Viewport->Pos.x + s_Viewport->Size.x / 2.0f,
                        s_Viewport->Pos.y + s_Viewport->Size.y / 2.0f};
}

// --- The ray ---

struct RayCall {
    const ZRayQueryInput* input;
    ZRayQueryOutput* output;
    bool noManager;
    bool returned; // RayCastClosestHit's result
};

__declspec(noinline) void CastRayOf(RayCall* p_Call) {
    ZCollisionManager* const s_Manager = Globals::CollisionManager ? *Globals::CollisionManager : nullptr;

    if (!s_Manager) {
        p_Call->noManager = true;
        return;
    }

    p_Call->returned = s_Manager->RayCastClosestHit(*p_Call->input, p_Call->output);
}

__declspec(noinline) DWORD SafeCastRay(RayCall* p_Call) {
    DWORD s_Code = 0;

    __try {
        CastRayOf(p_Call);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// p_Entity or one of its logical parents is p_Ancestor.
bool IsPartOf(ZEntityType** p_Entity, ZEntityType** p_Ancestor) {
    for (int i = 0; p_Entity && p_Ancestor && i < 10; ++i) {
        if (p_Entity == p_Ancestor)
            return true;

        ZEntityType** s_Parent = nullptr;

        if (ReadLogicalParent(p_Entity, &s_Parent))
            return false;

        p_Entity = s_Parent;
    }

    return false;
}

// "EVERGREEN_X (12), ...": the keywords of one target.
std::string KeywordsText(const HeldKeywordsOut& p_Held, size_t p_Target,
                         const std::map<int32_t, std::string>& p_Names) {
    std::string s_Out;

    for (size_t i = 0; i < std::min<size_t>(p_Held.counts[p_Target], kMaxIdsPerTarget); ++i) {
        const int32_t s_Id = p_Held.ids[p_Target][i];
        const auto s_Name = p_Names.find(s_Id);
        s_Out += fmt::format("{}{} ({})", s_Out.empty() ? "" : ", ",
                             s_Name == p_Names.end() ? std::string("<unregistered>") : s_Name->second, s_Id);
    }

    if (p_Held.counts[p_Target] > kMaxIdsPerTarget)
        s_Out += fmt::format(", +{} more", p_Held.counts[p_Target] - kMaxIdsPerTarget);

    return s_Out;
}

// A property for the log: "name (type) = value", entity references and strings followed.
std::string PropertyText(ZEntityType** p_Entity, const TableProperty& p_Property, const StringProperties& p_Strings) {
    std::string s_Value;

    if (p_Property.typeName == "ZString") {
        s_Value = "<not read>";

        for (const NamedString& s_String : p_Strings.strings) {
            if (s_String.id == p_Property.id && s_String.read)
                s_Value = "\"" + s_String.value + "\"";
        }
    }
    else if (p_Property.hasGetter) {
        s_Value = "<has a getter>";
    }
    else if (p_Property.typeName.starts_with("TArray<") && p_Property.typeName.find("EntityRef") != std::string::npos) {
        const RefArrayRead s_Array = ReadEntityRefArray(p_Entity, p_Property.name);
        s_Value = s_Array.why.empty() ? fmt::format("{} [", s_Array.entities.size()) : s_Array.why;

        if (s_Array.why.empty()) {
            for (size_t i = 0; i < std::min<size_t>(s_Array.entities.size(), 4); ++i)
                s_Value += (i ? ", " : "") + EntityText(s_Array.entities[i]);

            s_Value += s_Array.entities.size() > 4 ? ", ...]" : "]";
        }
    }
    else if (p_Property.typeName == "ZEntityRef" || p_Property.typeName.starts_with("TEntityRef<")) {
        const RefRead s_Ref = ReadEntityRefProperty(p_Entity, p_Property.name);
        s_Value = s_Ref.why.empty() ? EntityText(s_Ref.entity) : s_Ref.why;
    }
    else {
        s_Value = fr::RawValueText(p_Property.typeName, {p_Property.bytes, p_Property.byteCount});
    }

    return fmt::format("{} ({}) = {}", p_Property.name, p_Property.typeName, s_Value);
}

} // namespace

// --- Entry points ---

void SuspectProbe::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    if (!m_On || !p_Context)
        return;

    Contained(kTag, "loading stage", [&] {
        const bool s_Begins = p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded;

        // A restart may come without a scene clear.
        if (s_Begins)
            OnSceneClear();

        const bool s_Showdown = fr::IsShowdownScene(SceneOf(p_Context));
        m_SceneOn.store(s_Showdown, std::memory_order_relaxed);

        if (!s_Showdown || m_Playing || p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
            return;

        m_Scene = Scene();
        m_Scene.summary.Restart(0.0);
        m_Playing = true;
        LogIf(m_On, "suspect probe: {}: recording from the start of play{}{}",
              SceneLabelOf(p_Context->m_SceneInitParameters.m_SceneResource.ToStringView()),
              m_RaysOff ? "; no rays (one faulted earlier this session)" : "",
              m_CameraOff ? "; camera not read (it faulted earlier this session)" : "");
        FindSignals();
        FindTellEntities();
    });
}

void SuspectProbe::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        if (m_Playing) {
            DrainEvents();
            DrainPins();
            LogCost(true);
        }
    });

    // Whatever was thrown above: no entity outlives its scene here.
    m_SceneOn.store(false, std::memory_order_relaxed);
    m_PinsOn.store(false, std::memory_order_release);
    m_Playing = false;
    Contained(kTag, "forget", [&] {
        {
            std::lock_guard s_Lock(m_PinMutex);
            m_PinWatch.Clear();
            m_Pins.clear();
            m_PinsDropped = 0;
        }

        m_Scene = Scene();
        std::lock_guard s_Lock(m_EventMutex);
        m_Events.clear();
        m_EventsDropped = 0;
    });
}

void SuspectProbe::Tick(double p_GameSeconds) noexcept {
    if (m_On && m_Playing)
        Contained(kTag, "tick", [&] { FrameTick(p_GameSeconds); });
}

void SuspectProbe::OnEventSent(const EventText& p_Event) noexcept {
    if (!EventsWanted())
        return;

    Contained(kTag, "event", [&] {
        const std::string_view s_Json = p_Event.JsonOrEmpty();
        const std::string_view s_Name = fr::JsonEventName(s_Json);

        if (s_Name.empty())
            return;

        Event s_Event {std::string(s_Name), {}, std::nullopt};

        // Every other event by name only.
        if (fr::IsSuspectProbeEvent(s_Name) || fr::IsTellProbeEvent(s_Name)) {
            s_Event.json = fr::RedactJson(s_Json);

            for (const fr::GuidValue& s_Value : fr::GuidValues(s_Json, 16)) {
                if (s_Value.key == "Event_ContactID")
                    s_Event.contact = s_Value.guid;
            }
        }

        std::lock_guard s_Lock(m_EventMutex);

        if (m_Events.size() < kMaxPendingEvents)
            m_Events.push_back(std::move(s_Event));
        else
            ++m_EventsDropped;
    });
}

void SuspectProbe::OnPin(const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data,
                         bool p_Input) noexcept {
    if (!PinsOn() || !p_Entity.m_pObj)
        return;

    const std::optional<uint32_t> s_Index = m_PinWatch.Lookup(p_Entity.m_pObj);

    if (!s_Index || *s_Index == 0)
        return;

    Contained(kTag, "pin", [&] {
        ObjectValue s_Object {};
        std::string s_Value = SafeReadObjectValue(&p_Data, &s_Object) ? "<unreadable>" : FormatObjectValue(s_Object);
        const std::string_view s_Type = s_Object.typeName;

        // An entity or a repository id: which suspect or item the signal is about, if any.
        if (s_Type == "ZEntityRef" || s_Type.starts_with("TEntityRef<")) {
            PinPayload s_Payload;
            ZEntityType** s_Entity = nullptr;

            if (!ReadPinPayload(p_Data, &s_Payload) &&
                !ReadEngineBytes(reinterpret_cast<uintptr_t>(s_Payload.data), &s_Entity, sizeof(s_Entity)))
                s_Value += " " + EntityText(s_Entity);
        }
        else if (s_Type == "ZRepositoryID") {
            PinPayload s_Payload;
            fr::Guid s_Id {};

            if (!ReadPinPayload(p_Data, &s_Payload) &&
                !ReadEngineBytes(reinterpret_cast<uintptr_t>(s_Payload.data), &s_Id, sizeof(s_Id)))
                s_Value += " " + fr::FormatGuid(s_Id);
        }

        std::lock_guard s_Lock(m_PinMutex);

        if (m_Pins.size() < kMaxPendingPins)
            m_Pins.push_back({*s_Index - 1, p_PinId, p_Input, std::move(s_Value)});
        else
            ++m_PinsDropped;
    });
}

void SuspectProbe::Fault(const char* p_Step, uint32_t p_Code) {
    if (m_Scene.faults.insert(p_Step).second)
        LogIf(m_On, "suspect probe: {} {}; logged once per scene", p_Step, FaultText(p_Code));
}

void SuspectProbe::FrameTick(double p_GameSeconds) {
    const auto s_Start = Clock::now();
    m_RayUsThisTick = 0.0;
    m_SlowUsThisTick = 0.0;
    m_Scene.elapsed += std::max(0.0, p_GameSeconds);
    DrainEvents();

    if (m_Scene.dumps < static_cast<int>(std::size(kDumpAt)) && m_Scene.elapsed >= kDumpAt[m_Scene.dumps]) {
        ++m_Scene.dumps;
        const auto s_DumpStart = Clock::now();
        Dump();
        m_SlowUsThisTick += UsSince(s_DumpStart);
        LogIf(m_On, "suspect probe: that dump took {:.1f} ms", m_SlowUsThisTick / 1'000.0);
        // The descriptors follow the last dump.
        m_Scene.walking = m_Scene.dumps == static_cast<int>(std::size(kDumpAt));
    }
    else if (m_Scene.walking) {
        const auto s_WalkStart = Clock::now();
        WalkNextBrick();
        m_SlowUsThisTick += UsSince(s_WalkStart);
    }

    DrainPins();

    const double s_Now = SteadySeconds();
    const bool s_Poll = m_Scene.poll.Due(s_Now);

    if (s_Poll) {
        const CameraState s_Camera = PollCamera(s_Now);

        if (!s_Camera.why.empty() && s_Camera.entity)
            PollSight(s_Now, s_Camera);

        // The camera lowered: the next look through it names the suspect in view again.
        if (!s_Camera.photo && m_Scene.inViewShown)
            LogInView("none (camera lowered)");

        PollDoing();
    }

    double s_SlowPollUs = 0.0;

    if (m_Scene.slowPoll.Due(s_Now)) {
        const auto s_SlowStart = Clock::now();
        PollKeywords(s_Now);
        PollWatchedValues();
        s_SlowPollUs = UsSince(s_SlowStart);
        m_Scene.slowPolls.Add(s_SlowPollUs);
        m_Scene.slowPollsAll.Add(s_SlowPollUs);
    }

    const double s_Own = UsSince(s_Start) - m_RayUsThisTick - m_SlowUsThisTick - s_SlowPollUs;
    m_Scene.frames.Add(s_Own);
    m_Scene.framesAll.Add(s_Own);

    if (s_Poll) {
        m_Scene.polls.Add(s_Own);
        m_Scene.pollsAll.Add(s_Own);
    }

    if (m_Scene.summary.Due(m_Scene.elapsed))
        LogCost(false);
}

// --- Events ---

void SuspectProbe::DrainEvents() {
    std::vector<Event> s_Events;
    size_t s_Dropped = 0;
    {
        std::lock_guard s_Lock(m_EventMutex);

        if (m_Events.empty() && !m_EventsDropped)
            return;

        s_Events.swap(m_Events);
        std::swap(s_Dropped, m_EventsDropped);
    }

    for (const Event& s_Event : s_Events) {
        if (s_Event.contact && s_Event.name == "AddSuspectGlow")
            m_Scene.glow.insert(*s_Event.contact);

        if (s_Event.json.empty()) {
            if (m_Scene.eventNameLines.Take())
                LogIf(m_On, "suspect probe: event at {:.2f} s: {}", m_Scene.elapsed, s_Event.name);
        }
        else if (m_Scene.eventLines.Take()) {
            LogIf(m_On, "suspect probe: event at {:.2f} s: {} contact {}: {}", m_Scene.elapsed, s_Event.name,
                  s_Event.contact ? fr::FormatGuid(*s_Event.contact) : std::string("none"), s_Event.json);
        }
    }

    if (s_Dropped)
        LogIf(m_On, "suspect probe: {} events dropped (over {} in one frame)", s_Dropped, kMaxPendingEvents);
}

// --- The suspects and their keywords ---

// The suspects the engine lists as activated actors right now.
std::vector<SuspectProbe::Suspect> SuspectProbe::Suspects(std::vector<ActorRef>* p_Actors) {
    std::vector<Suspect> s_Out;
    std::vector<ActorRef> s_Actors;
    size_t s_Total = 0;

    if (!Globals::ActorManager)
        return s_Out;

    if (const uint32_t s_Code = ReadActivatedActors(Globals::ActorManager, s_Actors, &s_Total)) {
        Fault("reading the activated actors", s_Code);
        return s_Out;
    }

    for (const auto& [s_Entity, s_Actor] : s_Actors) {
        if (!s_Entity || !s_Actor)
            continue;

        ActorCore s_Core {};

        if (const DWORD s_Code = SafeActorCore(s_Actor, &s_Core)) {
            Fault("reading an actor", s_Code);
            continue;
        }

        if (!fr::IsSuspectOutfit(s_Core.outfit) || s_Out.size() >= kMaxSuspects)
            continue;

        NameOut s_Name {};
        s_Out.push_back(
            {s_Entity, s_Actor, s_Core, SafeActorName(s_Actor, &s_Name) ? std::string("?") : std::string(s_Name.text)});
    }

    if (p_Actors)
        *p_Actors = std::move(s_Actors);

    return s_Out;
}

// The suspects of the last outfit scan while every one of them is still an activated actor (their bits read again);
// a new scan when one left, or (at most once a second) while none was found.
const std::vector<SuspectProbe::Suspect>& SuspectProbe::CachedSuspects() {
    std::vector<Suspect>& s_Cache = m_Scene.cache;
    const double s_Now = SteadySeconds();

    if (!s_Cache.empty()) {
        std::vector<ActorRef> s_Live;
        size_t s_Total = 0;
        const uint32_t s_Code = Globals::ActorManager ? ReadActivatedActors(Globals::ActorManager, s_Live, &s_Total)
                                                      : static_cast<uint32_t>(EXCEPTION_ACCESS_VIOLATION);

        if (s_Code) {
            Fault("reading the activated actors", s_Code);
            s_Cache.clear();
            return s_Cache;
        }

        std::vector<const ZActor*> s_CachedActors;
        std::vector<const ZActor*> s_LiveActors;

        for (const Suspect& s_Suspect : s_Cache)
            s_CachedActors.push_back(s_Suspect.actor);

        for (const ActorRef& s_Ref : s_Live)
            s_LiveActors.push_back(s_Ref.second);

        const std::vector<bool> s_Listed = fr::StillListed<const ZActor*>(s_CachedActors, s_LiveActors);
        size_t s_Gone = 0;

        for (size_t i = 0; i < s_Cache.size(); ++i) {
            ActorCore s_Core {};

            if (!s_Listed[i] || SafeActorCore(s_Cache[i].actor, &s_Core) || !fr::IsSuspectOutfit(s_Core.outfit))
                ++s_Gone;
            else
                s_Cache[i].core = s_Core;
        }

        if (!s_Gone)
            return s_Cache;

        if (m_Scene.cacheLines.Take())
            LogIf(m_On, "suspect probe: suspect cache at {:.2f} s: {} of {} no longer activated; scanning again",
                  m_Scene.elapsed, s_Gone, s_Cache.size());
    }
    else if (m_Scene.scans && s_Now - m_Scene.lastScanAt < kEmptyScanGap) {
        return s_Cache;
    }

    m_Scene.lastScanAt = s_Now;
    ++m_Scene.scans;
    s_Cache = Suspects();

    if (!s_Cache.empty() && m_Scene.cacheLines.Take()) {
        std::string s_Names;

        for (const Suspect& s_Suspect : s_Cache)
            s_Names +=
                fmt::format("{}\"{}\" {}", s_Names.empty() ? "" : ", ", s_Suspect.name, EntityText(s_Suspect.entity));

        LogIf(m_On, "suspect probe: suspect cache at {:.2f} s (scan {}): {} suspects: {}", m_Scene.elapsed,
              m_Scene.scans, s_Cache.size(), s_Names);
    }

    return s_Cache;
}

// --- Probe 2: keywords, behavior, hands ---

void SuspectProbe::ReadKeywordNames() {
    auto s_Read = std::make_unique<KeywordNamesOut>();
    std::memset(s_Read.get(), 0, sizeof(KeywordNamesOut));

    if (const DWORD s_Code = SafeKeywordNames(s_Read.get())) {
        Fault("reading the keyword names", s_Code);
        return;
    }

    m_Scene.keywordNames.clear();

    for (uint32_t i = 0; i < s_Read->count; ++i)
        m_Scene.keywordNames[s_Read->entries[i].id] = s_Read->entries[i].text;

    m_Scene.namesReadAt = SteadySeconds();
}

// Each suspect's keywords: the whole set the first time, then what was added and removed.
void SuspectProbe::PollKeywords(double p_Now) {
    const std::vector<Suspect>& s_Suspects = CachedSuspects();

    if (s_Suspects.empty())
        return;

    auto s_Held = std::make_unique<HeldKeywordsOut>();
    std::memset(s_Held.get(), 0, sizeof(HeldKeywordsOut));

    for (const Suspect& s_Suspect : s_Suspects) {
        if (s_Held->targetCount < kMaxTargets)
            s_Held->targets[s_Held->targetCount++] = s_Suspect.entity;
    }

    if (const DWORD s_Code = SafeHeldKeywords(s_Held.get())) {
        Fault("reading the suspects' keywords", s_Code);
        return;
    }

    if (s_Held->noManager || s_Held->capped) {
        if (m_Scene.faults.insert("keywords cut short").second)
            LogIf(m_On, "suspect probe: the suspects' keywords {}; logged once per scene",
                  s_Held->noManager ? "have no keyword manager" : "were cut short");

        if (s_Held->noManager)
            return;
    }

    bool s_Unknown = false;
    std::vector<std::vector<int32_t>> s_Now(s_Held->targetCount);

    for (size_t i = 0; i < s_Held->targetCount; ++i) {
        s_Now[i].assign(s_Held->ids[i], s_Held->ids[i] + std::min<size_t>(s_Held->counts[i], kMaxIdsPerTarget));

        for (const int32_t s_Id : s_Now[i])
            s_Unknown = s_Unknown || !m_Scene.keywordNames.contains(s_Id);
    }

    if (s_Unknown && m_Scene.nameReads < kMaxNameReads && p_Now - m_Scene.namesReadAt >= kNameReadGap) {
        ++m_Scene.nameReads;
        ReadKeywordNames();
    }

    const auto s_Text = [&](const std::vector<int32_t>& p_Ids, const char* p_Sign) {
        std::string s_Out;

        for (const int32_t s_Id : p_Ids) {
            const auto s_Name = m_Scene.keywordNames.find(s_Id);
            s_Out += fmt::format("{}{}{}", s_Out.empty() ? "" : ", ", p_Sign,
                                 s_Name == m_Scene.keywordNames.end() ? fmt::format("<unregistered {}>", s_Id)
                                                                      : s_Name->second);
        }

        return s_Out;
    };

    for (size_t i = 0; i < s_Held->targetCount; ++i) {
        const Suspect& s_Suspect = s_Suspects[i];
        const auto s_Last = m_Scene.keywords.find(s_Suspect.entity);

        if (s_Last == m_Scene.keywords.end()) {
            std::vector<int32_t> s_Sorted = s_Now[i];
            const auto s_NameOf = [&](int32_t p_Id) {
                const auto s_Name = m_Scene.keywordNames.find(p_Id);
                return s_Name == m_Scene.keywordNames.end() ? std::string() : s_Name->second;
            };
            std::sort(s_Sorted.begin(), s_Sorted.end(),
                      [&](int32_t p_A, int32_t p_B) { return s_NameOf(p_A) < s_NameOf(p_B); });

            if (m_Scene.keywordChangeLines.Take())
                LogIf(m_On, "suspect probe: keywords at {:.2f} s: \"{}\" holds {}{}: {}", m_Scene.elapsed,
                      s_Suspect.name, s_Held->counts[i], s_Held->counts[i] > kMaxIdsPerTarget ? " (list cut)" : "",
                      s_Text(s_Sorted, ""));

            m_Scene.keywords.emplace(s_Suspect.entity, std::move(s_Now[i]));
            continue;
        }

        const fr::KeywordChange s_Change = fr::DiffKeywords(s_Last->second, s_Now[i]);

        if (!s_Change.Empty() && m_Scene.keywordChangeLines.Take()) {
            const std::string s_Added = s_Text(s_Change.added, "+");
            const std::string s_Removed = s_Text(s_Change.removed, "-");
            LogIf(m_On, "suspect probe: keywords at {:.2f} s: \"{}\": {}{}{}", m_Scene.elapsed, s_Suspect.name, s_Added,
                  s_Added.empty() || s_Removed.empty() ? "" : ", ", s_Removed);
        }

        s_Last->second = std::move(s_Now[i]);
    }
}

// Each living suspect's behavior and hands, on change.
void SuspectProbe::PollDoing() {
    for (const Suspect& s_Suspect : CachedSuspects()) {
        const Doing s_Doing = ReadDoing(s_Suspect);

        if (m_Scene.behaviorGate[s_Suspect.entity].Accept(0.0, s_Doing.behavior) && m_Scene.doingLines.Take())
            LogIf(m_On, "suspect probe: behavior at {:.2f} s: \"{}\"{}: {}", m_Scene.elapsed, s_Suspect.name,
                  s_Suspect.core.alive ? "" : " (dead)", s_Doing.behavior);

        if (m_Scene.handsGate[s_Suspect.entity].Accept(0.0, s_Doing.hands) && m_Scene.doingLines.Take())
            LogIf(m_On, "suspect probe: hands at {:.2f} s: \"{}\": {}", m_Scene.elapsed, s_Suspect.name, s_Doing.hands);
    }
}

SuspectProbe::Doing SuspectProbe::ReadDoing(const Suspect& p_Suspect) {
    Doing s_Doing;
    const ZBehaviorService* s_Service = Globals::BehaviorService;
    const int32_t s_Runtime = p_Suspect.core.runtimeId;

    if (!s_Service) {
        s_Doing.behavior = "no behavior service";
    }
    else if (s_Runtime < 0 || s_Runtime >= kBehaviorSlots) {
        s_Doing.behavior = fmt::format("runtime id {} out of range", s_Runtime);
    }
    else {
        BehaviorOut s_Behavior {};

        if (const DWORD s_Code = SafeBehavior(s_Service, s_Runtime, &s_Behavior)) {
            Fault("reading a suspect's behavior", s_Code);
            s_Doing.behavior = "?";
        }
        else {
            s_Doing.behavior = s_Behavior.hasBehavior
                                   ? fmt::format("{} ({})", fr::BehaviorName(s_Behavior.type), s_Behavior.type)
                                   : std::string("none");
        }
    }

    HandsOut s_Hands {};

    if (const DWORD s_Code = SafeHands(p_Suspect.actor, &s_Hands)) {
        Fault("reading a suspect's hands", s_Code);
        s_Doing.hands = "?";
        return s_Doing;
    }

    if (!s_Hands.hasHandler) {
        s_Doing.hands = "no inventory handler";
        return s_Doing;
    }

    // The pointers decide whether anything changed; the names are looked up only then.
    std::string s_Key = fmt::format("{} {} {} {}", fmt::ptr(s_Hands.carried), fmt::ptr(s_Hands.main),
                                    s_Hands.unholstered, s_Hands.attachedTotal);

    for (size_t i = 0; i < s_Hands.attachedCount; ++i)
        s_Key += fmt::format(" {}", fmt::ptr(s_Hands.attached[i]));

    std::string& s_Last = m_Scene.handsKey[p_Suspect.entity];

    if (s_Key == s_Last) {
        s_Doing.hands = m_Scene.handsText[p_Suspect.entity];
        return s_Doing;
    }

    s_Last = s_Key;

    const auto s_Item = [&](ZEntityType** p_Item) {
        if (!p_Item)
            return std::string("none");

        std::string s_Text = EntityText(p_Item);

        if (const std::optional<fr::Guid> s_Id = ReadItemRepositoryId(p_Item)) {
            const std::string s_Name = m_ItemName ? m_ItemName(*s_Id) : std::string();
            s_Text += fmt::format(" {}{}", fr::FormatGuid(*s_Id), s_Name.empty() ? "" : " \"" + s_Name + "\"");
        }

        return s_Text;
    };

    s_Doing.hands =
        fmt::format("carried {}; main weapon {}{}; {} attached", s_Item(s_Hands.carried), s_Item(s_Hands.main),
                    s_Hands.unholstered ? " (unholstered)" : "", s_Hands.attachedTotal);

    for (size_t i = 0; i < s_Hands.attachedCount; ++i)
        s_Doing.hands += (i ? ", " : ": ") + s_Item(s_Hands.attached[i]);

    if (s_Hands.attachedTotal > s_Hands.attachedCount)
        s_Doing.hands += ", ...";

    m_Scene.handsText[p_Suspect.entity] = s_Doing.hands;
    return s_Doing;
}

void SuspectProbe::Dump() {
    std::vector<ActorRef> s_Actors;
    const std::vector<Suspect> s_Suspects = Suspects(&s_Actors);

    if (!s_Suspects.empty())
        m_Scene.cache = s_Suspects;

    LogIf(m_On, "suspect probe: dump at {:.1f} s: {} suspects among {} activated actors", m_Scene.elapsed,
          s_Suspects.size(), s_Actors.size());

    std::map<int32_t, std::string> s_Names;
    auto s_Read = std::make_unique<KeywordNamesOut>();
    std::memset(s_Read.get(), 0, sizeof(KeywordNamesOut));

    if (const DWORD s_Code = SafeKeywordNames(s_Read.get()))
        Fault("reading the keyword names", s_Code);

    for (uint32_t i = 0; i < s_Read->count; ++i)
        s_Names[s_Read->entries[i].id] = s_Read->entries[i].text;

    if (!s_Names.empty()) {
        m_Scene.keywordNames = s_Names;
        m_Scene.namesReadAt = SteadySeconds();
    }

    LogIf(m_On, "suspect probe: {} keywords registered{}{}", s_Names.size(),
          s_Read->noManager ? " (no keyword manager)" : "", s_Read->capped ? " (cut short)" : "");
    LogSuspects(s_Suspects, s_Names);
    LogKeywords(s_Names);
    LogGlow(s_Suspects, s_Actors);
}

void SuspectProbe::LogSuspects(const std::vector<Suspect>& p_Suspects, const std::map<int32_t, std::string>& p_Names) {
    auto s_Held = std::make_unique<HeldKeywordsOut>();
    std::memset(s_Held.get(), 0, sizeof(HeldKeywordsOut));

    // Where each suspect's entities are among the targets: its role, and its index.
    std::vector<std::vector<std::pair<const char*, size_t>>> s_Holders;
    std::vector<std::optional<LooksOut>> s_Looks;

    for (const Suspect& s_Suspect : p_Suspects) {
        LooksOut s_Look {};
        const DWORD s_Code = SafeLooks(s_Suspect.actor, &s_Look);

        if (s_Code)
            Fault("reading a suspect's outfit fields", s_Code);

        ZEntityType** s_Owner = nullptr;
        ZEntityType** s_Parent = nullptr;

        if (SafeOwning(s_Suspect.entity, &s_Owner))
            s_Owner = nullptr;

        if (ReadLogicalParent(s_Suspect.entity, &s_Parent))
            s_Parent = nullptr;

        auto& s_Mine = s_Holders.emplace_back();

        for (const auto& [s_Role, s_Entity] :
             std::initializer_list<std::pair<const char*, ZEntityType**>> {{"actor", s_Suspect.entity},
                                                                           {"owner", s_Owner},
                                                                           {"parent", s_Parent},
                                                                           {"outfit kit", s_Look.outfit},
                                                                           {"character", s_Look.character},
                                                                           {"costume features", s_Look.costume},
                                                                           {"accessory pool", s_Look.accessories}}) {
            if (!s_Entity || s_Held->targetCount >= kMaxTargets)
                continue;

            s_Mine.emplace_back(s_Role, s_Held->targetCount);
            s_Held->targets[s_Held->targetCount++] = s_Entity;
        }

        s_Looks.push_back(s_Code ? std::nullopt : std::optional(s_Look));
    }

    const DWORD s_HeldCode = SafeHeldKeywords(s_Held.get());

    if (s_HeldCode)
        Fault("reading the keyword holders", s_HeldCode);

    for (size_t i = 0; i < p_Suspects.size(); ++i) {
        const Suspect& s_Suspect = p_Suspects[i];

        if (!m_Scene.suspectLines.Take())
            return;

        const std::optional<fr::Guid> s_Repo = ReadActorRepo(s_Suspect.entity);
        LogIf(m_On,
              "suspect probe: suspect \"{}\" repo {} entity {}: alive {}, contract target {}, outfit {}, charset {}, "
              "variation {}, AI icon {}, {}",
              s_Suspect.name, s_Repo ? fr::FormatGuid(*s_Repo) : std::string("<unknown>"), EntityText(s_Suspect.entity),
              s_Suspect.core.alive, s_Suspect.core.contractTarget, fr::FormatGuid(s_Suspect.core.outfit),
              s_Looks[i] ? std::to_string(s_Looks[i]->charset) : "?",
              s_Looks[i] ? std::to_string(s_Looks[i]->variation) : "?",
              s_Looks[i] ? (s_Looks[i]->aiIcon ? "true" : "false") : "?", PositionText(s_Suspect.entity));

        for (const auto& [s_Role, s_Target] : s_Holders[i]) {
            if (m_Scene.keywordLines.Take())
                LogIf(m_On, "suspect probe: \"{}\" {} {} holds {} keywords{}: {}", s_Suspect.name, s_Role,
                      EntityText(s_Held->targets[s_Target]), s_Held->counts[s_Target],
                      s_HeldCode || s_Held->capped ? " (read cut short)" : "",
                      KeywordsText(*s_Held, s_Target, p_Names));
        }
    }
}

void SuspectProbe::LogKeywords(const std::map<int32_t, std::string>& p_Names) {
    auto s_Out = std::make_unique<KeywordHoldersOut>();
    std::memset(s_Out.get(), 0, sizeof(KeywordHoldersOut));
    size_t s_Matching = 0;

    for (const auto& [s_Id, s_Name] : p_Names) {
        if (!fr::ContainsNoCase(s_Name, "SUSPECT"))
            continue;

        ++s_Matching;

        if (s_Out->idCount < kMaxSuspectKeywords)
            s_Out->ids[s_Out->idCount++] = s_Id;
    }

    const DWORD s_Code = SafeKeywordHolders(s_Out.get());

    if (s_Code)
        Fault("reading the keywords' holders", s_Code);

    LogIf(m_On, "suspect probe: {} registered keywords have SUSPECT in them{}", s_Matching,
          s_Matching > s_Out->idCount ? fmt::format(" (the first {} follow)", s_Out->idCount) : std::string());

    for (size_t i = 0; i < s_Out->idCount; ++i) {
        if (!m_Scene.keywordLines.Take())
            return;

        std::string s_Holders;

        for (size_t k = 0; k < std::min<size_t>(s_Out->counts[i], kMaxHoldersShown); ++k)
            s_Holders += (k ? ", " : "") + EntityText(s_Out->holders[i][k]);

        LogIf(m_On, "suspect probe: keyword {} ({}): {} holders{}: {}{}", p_Names.at(s_Out->ids[i]), s_Out->ids[i],
              s_Out->counts[i], s_Code || s_Out->capped ? " (read cut short)" : "", s_Holders,
              s_Out->counts[i] > kMaxHoldersShown ? ", ..." : "");
    }
}

// Whether the outfit rule and the AddSuspectGlow events name the same actors.
void SuspectProbe::LogGlow(const std::vector<Suspect>& p_Suspects, const std::vector<ActorRef>& p_Actors) {
    std::set<fr::Guid> s_ByOutfit;

    for (const Suspect& s_Suspect : p_Suspects) {
        if (const auto s_Repo = ReadActorRepo(s_Suspect.entity))
            s_ByOutfit.insert(*s_Repo);
    }

    std::string s_GlowOnly;
    std::string s_OutfitOnly;

    for (const fr::Guid& s_Id : m_Scene.glow) {
        if (s_ByOutfit.contains(s_Id))
            continue;

        std::string s_Who = "not an activated actor";

        for (const auto& [s_Entity, s_Actor] : p_Actors) {
            ActorCore s_Core {};

            if (s_Entity && s_Actor && ReadActorRepo(s_Entity) == s_Id && !SafeActorCore(s_Actor, &s_Core))
                s_Who = fmt::format("{} outfit {}", EntityText(s_Entity), fr::FormatGuid(s_Core.outfit));
        }

        s_GlowOnly += fmt::format("{}{} ({})", s_GlowOnly.empty() ? "" : ", ", fr::FormatGuid(s_Id), s_Who);
    }

    for (const fr::Guid& s_Id : s_ByOutfit) {
        if (!m_Scene.glow.contains(s_Id))
            s_OutfitOnly += (s_OutfitOnly.empty() ? "" : ", ") + fr::FormatGuid(s_Id);
    }

    LogIf(m_On,
          "suspect probe: outfit rule: {} suspects by outfit, {} by AddSuspectGlow; glow only [{}]; outfit only [{}]",
          s_ByOutfit.size(), m_Scene.glow.size(), s_GlowOnly, s_OutfitOnly);
}

// --- The descriptors ---

// One loaded brick a frame, the likely ones first: the whole scene at once takes seconds.
void SuspectProbe::WalkNextBrick() {
    ZEntitySceneContext* const s_Context = CurrentSceneContext();

    if (!s_Context) {
        m_Scene.walking = false;
        return;
    }

    const auto& s_Bricks = s_Context->m_aLoadedBricks;
    uint64_t s_MissionRid = 0;

    if (const auto s_Path = MissionBrickOf(s_Context->m_SceneInitParameters.m_SceneResource.ToStringView()))
        s_MissionRid = ZRuntimeResourceID::FromString(fmt::format("[{}].pc_entitytype", *s_Path)).GetID();

    std::vector<size_t> s_Order(s_Bricks.size());

    for (size_t i = 0; i < s_Order.size(); ++i)
        s_Order[i] = i;

    std::stable_partition(s_Order.begin(), s_Order.end(), [&](size_t p_Brick) {
        const uint64_t s_Rid = s_Bricks[p_Brick].m_RuntimeResourceID.GetID();
        return s_Rid == fr::kEvergreenSetupBrick || s_Rid == s_MissionRid;
    });

    if (m_Scene.nextBrick < s_Order.size() && m_Scene.walked < kWalkCap) {
        const size_t s_Brick = s_Order[m_Scene.nextBrick++];
        const auto s_Start = Clock::now();
        std::string s_Class;
        const WalkStats s_Stats = VisitEntitiesInOrder(s_Bricks, std::span(&s_Brick, 1),
                                                       [&](const VisitedEntity& p_Visit) {
                                                           uint64_t s_Id = 0;

                                                           if (ReadEntityClassName(p_Visit.entity, s_Class, &s_Id))
                                                               return false;

                                                           for (size_t i = 0; i < std::size(kDescriptors); ++i) {
                                                               if (s_Class != kDescriptors[i].name)
                                                                   continue;

                                                               if (m_Scene.found[i]++ < kDescriptors[i].shown)
                                                                   LogDescriptor(p_Visit.entity, i, p_Visit.brickRid);

                                                               return true;
                                                           }

                                                           return false;
                                                       },
                                                       kBrickWalkCap, {});
        m_Scene.walked += s_Stats.visited;
        const double s_Ms = UsSince(s_Start) / 1'000.0;
        m_Scene.walkMs += s_Ms;

        if (m_Scene.descriptorLines.Take())
            LogIf(m_On, "suspect probe: descriptors in brick {:016X}: {} of {} entities{}, {} faults, {:.1f} ms",
                  s_Bricks[s_Brick].m_RuntimeResourceID.GetID(), s_Stats.matched, s_Stats.visited,
                  s_Stats.capped ? " (cut short)" : "", s_Stats.faults, s_Ms);

        return;
    }

    m_Scene.walking = false;
    LogIf(m_On, "suspect probe: descriptors: {} {}, {} {}, {} {}; {} of {} bricks, {} entities, {:.1f} ms in all",
          kDescriptors[0].name, m_Scene.found[0], kDescriptors[1].name, m_Scene.found[1], kDescriptors[2].name,
          m_Scene.found[2], m_Scene.nextBrick, s_Order.size(), m_Scene.walked, m_Scene.walkMs);
}

void SuspectProbe::LogDescriptor(ZEntityType** p_Entity, size_t p_Class, uint64_t p_Brick) {
    if (!m_Scene.descriptorLines.Take())
        return;

    const EntityPropertyTable s_Table = ListEntityProperties(p_Entity, kMaxDescriptorProperties);
    const StringProperties s_Strings = ReadStringProperties(p_Entity, kMaxDescriptorProperties);
    ZEntityType** s_Parent = nullptr;
    std::string s_Text;

    if (ReadLogicalParent(p_Entity, &s_Parent))
        s_Parent = nullptr;

    for (const TableProperty& s_Property : s_Table.properties)
        s_Text += (s_Text.empty() ? "" : "; ") + PropertyText(p_Entity, s_Property, s_Strings);

    LogIf(m_On, "suspect probe: {} #{} {} in brick {:016X}, parent {}: {} properties{}: {}", kDescriptors[p_Class].name,
          m_Scene.found[p_Class], EntityText(p_Entity), p_Brick, EntityText(s_Parent), s_Table.total,
          s_Table.faultCode ? " " + FaultText(s_Table.faultCode) : std::string(), s_Text);
}

// --- The camera signals ---

// At the start of play: the three signal entities, all their properties, and which bool ones are polled.
void SuspectProbe::FindSignals() {
    ZEntitySceneContext* const s_Context = CurrentSceneContext();

    if (!s_Context)
        return;

    std::array<uint64_t, std::size(kSignals)> s_Ids {};

    for (size_t i = 0; i < s_Ids.size(); ++i)
        s_Ids[i] = kSignals[i].id;

    std::vector<ZEntityType**> s_Found;

    if (const std::string s_Why = FindSetupBrickEntities(s_Context->m_aLoadedBricks, s_Ids, s_Found); !s_Why.empty())
        LogIf(m_On, "suspect probe: camera signals: {}", s_Why);

    for (size_t i = 0; i < s_Ids.size(); ++i) {
        ZEntityType** const s_Entity = i < s_Found.size() ? s_Found[i] : nullptr;

        if (!s_Entity) {
            LogIf(m_On, "suspect probe: camera signal \"{}\" {}: not found", kSignals[i].name, IdText(s_Ids[i]));
            continue;
        }

        const EntityPropertyTable s_Table = ListEntityProperties(s_Entity, 64);
        const StringProperties s_Strings = ReadStringProperties(s_Entity, 64);
        std::string s_Text;
        size_t s_Polled = 0;

        for (const TableProperty& s_Property : s_Table.properties) {
            s_Text += (s_Text.empty() ? "" : "; ") + PropertyText(s_Entity, s_Property, s_Strings);

            if (s_Property.typeName != "bool" || (s_Property.hasGetter && !s_Property.hasName))
                continue;

            m_Scene.signals.push_back({i, s_Entity, s_Property.id, s_Property.name, s_Property.hasGetter, {}});
            ++s_Polled;
        }

        LogIf(m_On, "suspect probe: camera signal \"{}\" {}: {} bool properties polled; all {}: {}", kSignals[i].name,
              EntityText(s_Entity), s_Polled, s_Table.total, s_Text);
    }
}

// --- The tell and agenda entities ---

namespace {

// A watched bool or int32 property's value as text, or empty when unread.
std::string ReadValueText(ZEntityType** p_Entity, uint32_t p_Id, const std::string& p_Name, const std::string& p_Type,
                          bool p_Getter) {
    if (p_Getter) {
        const std::optional<bool> s_Value = ReadProperty<bool>(ZEntityRef(p_Entity), p_Name);
        return s_Value ? (*s_Value ? "true" : "false") : std::string();
    }

    const PropertyLocation s_Location = LocatePropertyById(p_Entity, p_Id);
    const size_t s_Size = p_Type == "bool" ? 1 : 4;
    uint8_t s_Bytes[4] {};

    if (s_Location.status != PropertyLocation::Status::Ok || s_Location.typeSize != s_Size ||
        ReadEngineBytes(s_Location.address, s_Bytes, s_Size))
        return {};

    return fr::RawValueText(p_Type, {s_Bytes, s_Size});
}

} // namespace

// At the start of play: the tell and agenda entities, all their properties once, their pins watched from now on and
// their bool and int32 values polled.
void SuspectProbe::FindTellEntities() {
    ZEntitySceneContext* const s_Context = CurrentSceneContext();

    if (!s_Context)
        return;

    std::array<uint64_t, std::size(kTellEntities)> s_Ids {};

    for (size_t i = 0; i < s_Ids.size(); ++i)
        s_Ids[i] = kTellEntities[i].id;

    std::vector<ZEntityType**> s_Found;

    if (const std::string s_Why = FindSetupBrickEntities(s_Context->m_aLoadedBricks, s_Ids, s_Found); !s_Why.empty()) {
        LogIf(m_On, "suspect probe: tell entities: {}", s_Why);
        return;
    }

    std::string s_Missing;

    for (size_t i = 0; i < s_Ids.size(); ++i) {
        ZEntityType** const s_Entity = i < s_Found.size() ? s_Found[i] : nullptr;

        if (!s_Entity) {
            s_Missing += fmt::format("{}\"{}\"", s_Missing.empty() ? "" : ", ", kTellEntities[i].name);
            continue;
        }

        const uint32_t s_Index = static_cast<uint32_t>(m_Scene.watched.size());
        bool s_Watched = false;
        {
            std::lock_guard s_Lock(m_PinMutex);
            s_Watched = m_PinWatch.Watch(s_Entity, s_Index + 1);
        }

        m_Scene.watched.push_back({i, s_Entity});

        const EntityPropertyTable s_Table = ListEntityProperties(s_Entity, kMaxWatchedProperties);
        const StringProperties s_Strings = ReadStringProperties(s_Entity, kMaxWatchedProperties);
        std::string s_Text;
        size_t s_Polled = 0;

        for (const TableProperty& s_Property : s_Table.properties) {
            s_Text += (s_Text.empty() ? "" : "; ") + PropertyText(s_Entity, s_Property, s_Strings);

            const bool s_Bool = s_Property.typeName == "bool" && (!s_Property.hasGetter || s_Property.hasName);
            const bool s_Int = s_Property.typeName == "int32" && !s_Property.hasGetter;

            if (!s_Bool && !s_Int)
                continue;

            WatchedValue s_Value {s_Index, s_Property.id, s_Property.name, s_Property.typeName, s_Property.hasGetter,
                                  {}};
            s_Value.last = ReadValueText(s_Entity, s_Value.id, s_Value.name, s_Value.type, s_Value.getter);
            m_Scene.watchedValues.push_back(std::move(s_Value));
            ++s_Polled;
        }

        if (m_Scene.tellEntityLines.Take())
            LogIf(m_On, "suspect probe: tell entity \"{}\" {}: pins {}, {} values polled; all {}: {}",
                  kTellEntities[i].name, EntityText(s_Entity), s_Watched ? "watched" : "not watched (table full)",
                  s_Polled, s_Table.total, s_Text);
    }

    LogIf(m_On, "suspect probe: tell entities: {} of {} found, {} values polled{}{}", m_Scene.watched.size(),
          s_Ids.size(), m_Scene.watchedValues.size(), s_Missing.empty() ? "" : "; not found: ", s_Missing);
    m_PinsOn.store(!m_Scene.watched.empty(), std::memory_order_release);
}

void SuspectProbe::PollWatchedValues() {
    for (WatchedValue& s_Value : m_Scene.watchedValues) {
        const Watched& s_Watched = m_Scene.watched[s_Value.watched];
        std::string s_Now = ReadValueText(s_Watched.entity, s_Value.id, s_Value.name, s_Value.type, s_Value.getter);

        if (s_Now.empty() || s_Now == s_Value.last)
            continue;

        if (m_Scene.valueLines.Take())
            LogIf(m_On, "suspect probe: value at {:.2f} s: \"{}\".{} {} -> {}", m_Scene.elapsed,
                  kTellEntities[s_Watched.source].name, s_Value.name, s_Value.last.empty() ? "?" : s_Value.last, s_Now);

        s_Value.last = std::move(s_Now);
    }
}

void SuspectProbe::DrainPins() {
    std::vector<Pin> s_Pins;
    size_t s_Dropped = 0;
    {
        std::lock_guard s_Lock(m_PinMutex);

        if (m_Pins.empty() && !m_PinsDropped)
            return;

        s_Pins.swap(m_Pins);
        std::swap(s_Dropped, m_PinsDropped);
    }

    for (const Pin& s_Pin : s_Pins) {
        if (s_Pin.watched >= m_Scene.watched.size() || !m_Scene.pinLines.Take())
            continue;

        LogIf(m_On, "suspect probe: pin at {:.2f} s: \"{}\" {} {}: {}", m_Scene.elapsed,
              kTellEntities[m_Scene.watched[s_Pin.watched].source].name, s_Pin.input ? "input" : "output",
              PinName(s_Pin.pinId), s_Pin.value);
    }

    if (s_Dropped)
        LogIf(m_On, "suspect probe: {} pins dropped (over {} in one frame)", s_Dropped, kMaxPendingPins);
}

void SuspectProbe::LogInView(const std::string& p_Text) {
    if (!m_Scene.inView.Accept(0.0, p_Text))
        return;

    m_Scene.inViewShown = !p_Text.starts_with("none");

    if (m_Scene.inViewLines.Take())
        LogIf(m_On, "suspect probe: in view at {:.2f} s: {}", m_Scene.elapsed, p_Text);
}

SuspectProbe::CameraState SuspectProbe::PollCamera(double p_Now) {
    CameraState s_State;
    const auto s_Because = [&](const std::string& p_Why) { s_State.why += (s_State.why.empty() ? "" : ", ") + p_Why; };
    std::string s_Values;

    for (Signal& s_Signal : m_Scene.signals) {
        std::optional<bool> s_Value;

        if (s_Signal.getter) {
            s_Value = ReadProperty<bool>(ZEntityRef(s_Signal.entity), s_Signal.name);
        }
        else {
            const PropertyLocation s_Location = LocatePropertyById(s_Signal.entity, s_Signal.id);
            uint8_t s_Byte = 0;

            if (s_Location.status == PropertyLocation::Status::Ok && s_Location.typeSize == 1 &&
                !ReadEngineBytes(s_Location.address, &s_Byte, 1))
                s_Value = s_Byte != 0;
        }

        s_Values += fmt::format("{}{}.{} {}", s_Values.empty() ? "" : ", ", kSignals[s_Signal.source].name,
                                s_Signal.name, s_Value ? (*s_Value ? "true" : "false") : "unread");

        if (s_Value && s_Signal.watch.On(*s_Value))
            s_Because(fmt::format("{}.{}", kSignals[s_Signal.source].name, s_Signal.name));

        // D-7: looking through the camera.
        if (s_Signal.source == 0 && s_Signal.name == "m_bValue" && s_Value)
            s_State.photo = *s_Value;
    }

    if (!s_Values.empty() && m_Scene.signalGate.Accept(p_Now, s_Values) && m_Scene.signalLines.Take())
        LogIf(m_On, "suspect probe: signals at {:.2f} s: {}", m_Scene.elapsed, s_Values);

    CameraOut s_Camera {};

    if (!m_CameraOff && Functions::GetCurrentCamera) {
        if (const DWORD s_Code = SafeCamera(&s_Camera)) {
            m_CameraOff = true;
            s_Camera = {};
            LogIf(m_On, "suspect probe: reading the current camera {}; not read again this session", FaultText(s_Code));
        }
    }

    if (s_Camera.entity) {
        s_State.entity = s_Camera.entity;
        m_Scene.usualCamera.Add(s_Camera.entity);

        if (m_Scene.cameraGate.Accept(p_Now, s_Camera.entity) && m_Scene.cameraLines.Take())
            LogIf(m_On, "suspect probe: camera at {:.2f} s: {} {}, FOV {:.2f}", m_Scene.elapsed,
                  fmt::ptr(s_Camera.entity), EntityText(s_Camera.entity), s_Camera.fov);

        if (m_Scene.usualCamera.Usual() != s_Camera.entity)
            s_Because("another camera than usual");

        // A value outside this range is not a field of view.
        if (std::isfinite(s_Camera.fov) && s_Camera.fov > 0.0f && s_Camera.fov < 180.0f) {
            if (m_Scene.fov.Add(s_Camera.fov) && m_Scene.cameraLines.Take())
                LogIf(m_On, "suspect probe: FOV at {:.2f} s: {:.2f} (usually {})", m_Scene.elapsed, s_Camera.fov,
                      m_Scene.fov.Usual().value_or(0));

            if (m_Scene.fov.Zoomed())
                s_Because("narrow FOV");
        }
        else if (m_Scene.faults.insert("fov").second) {
            LogIf(m_On, "suspect probe: GetFovYDeg gave {}: not a field of view, left out", s_Camera.fov);
        }
    }

    if (m_Scene.whyGate.Accept(p_Now, s_State.why) && m_Scene.cameraLines.Take())
        LogIf(m_On, "suspect probe: camera-like at {:.2f} s: {}", m_Scene.elapsed,
              s_State.why.empty() ? std::string("no") : "yes (" + s_State.why + ")");

    return s_State;
}

// --- Line of sight ---

void SuspectProbe::PollSight(double p_Now, const CameraState& p_Camera) {
    const std::optional<PlaceOut> s_Eye = ReadPlace(p_Camera.entity);

    if (!s_Eye) {
        if (m_Scene.faults.insert("camera position").second)
            LogIf(m_On, "suspect probe: the camera's position is not readable; no rays with it");

        return;
    }

    const std::array<float, 3> s_From {s_Eye->x, s_Eye->y, s_Eye->z};

    // One ray that must hit the ground: without it, "clear" below could also mean the ray setup hits nothing.
    if (!m_Scene.controlRay) {
        m_Scene.controlRay = true;
        std::string s_State;
        std::string s_Detail;
        CastRay(s_From, {s_From[0], s_From[1], s_From[2] - kControlRayLength}, nullptr, false, &s_State, &s_Detail);
        LogIf(m_On, "suspect probe: control ray {:.0f} m straight down from the camera (should hit): {}{}",
              kControlRayLength, s_State, s_Detail);
    }

    const std::vector<Suspect>& s_Suspects = CachedSuspects();
    std::vector<fr::ScreenSuspect> s_OnScreen;
    std::vector<float> s_Distances(s_Suspects.size(), 0.0f);
    float s_CenterX = 0.0f;
    float s_CenterY = 0.0f;

    for (size_t s_Index = 0; s_Index < s_Suspects.size(); ++s_Index) {
        const Suspect& s_Suspect = s_Suspects[s_Index];

        if (!s_Suspect.core.alive)
            continue;

        const std::optional<PlaceOut> s_At = ReadPlace(s_Suspect.entity);

        if (!s_At)
            continue;

        const std::array<float, 3> s_Head {s_At->x, s_At->y, s_At->z + kHeadHeight};
        const std::optional<ScreenPoint> s_Point = OnScreen(s_Head);

        if (!s_Point)
            continue;

        s_CenterX = s_Point->centerX;
        s_CenterY = s_Point->centerY;

        if (s_At->dirty)
            ++m_Scene.staleActors;

        LooksOut s_Look {};
        const bool s_LookRead = !SafeLooks(s_Suspect.actor, &s_Look);
        std::string s_State;
        std::string s_Detail;
        CastRay(s_From, s_Head, s_Suspect.entity, true, &s_State, &s_Detail);
        s_Distances[s_Index] = std::hypot(s_Head[0] - s_From[0], s_Head[1] - s_From[1], s_Head[2] - s_From[2]);
        s_OnScreen.push_back({s_Index, s_Point->x, s_Point->y, s_State == "hit the suspect" || s_State == "clear"});

        const auto s_Gate = m_Scene.sight.try_emplace(s_Suspect.entity, kSightRepeat).first;

        if (!s_Gate->second.Accept(p_Now, s_State) || !m_Scene.sightLines.Take())
            continue;

        LogIf(m_On, "suspect probe: sight at {:.2f} s: \"{}\" {} at {:.1f} m, AI icon {}: {}{}{}{}", m_Scene.elapsed,
              s_Suspect.name, EntityText(s_Suspect.entity),
              std::hypot(s_Head[0] - s_From[0], s_Head[1] - s_From[1], s_Head[2] - s_From[2]),
              s_LookRead ? (s_Look.aiIcon ? "true" : "false") : "?", s_State, s_Detail,
              s_Eye->dirty ? "; camera position stale" : "", s_At->dirty ? "; suspect position stale" : "");
    }

    if (!p_Camera.photo)
        return;

    // 47 looks through the camera: the visible suspect nearest the center.
    const std::optional<size_t> s_Nearest = fr::NearestToCenter(s_OnScreen, s_CenterX, s_CenterY);

    if (!s_Nearest) {
        LogInView("none");
        return;
    }

    const Suspect& s_Seen = s_Suspects[*s_Nearest];
    std::string s_Others;

    for (const fr::ScreenSuspect& s_Other : s_OnScreen) {
        if (s_Other.index != *s_Nearest)
            s_Others += fmt::format("{}\"{}\" {}", s_Others.empty() ? "" : ", ", s_Suspects[s_Other.index].name,
                                    s_Other.visible ? "visible" : "hidden");
    }

    // The line changes with the suspect only; the distances are as they were then.
    if (m_Scene.inView.Accept(0.0, s_Seen.name)) {
        m_Scene.inViewShown = true;

        if (m_Scene.inViewLines.Take())
            LogIf(m_On, "suspect probe: in view at {:.2f} s: \"{}\" {} at {:.1f} m{}{}", m_Scene.elapsed, s_Seen.name,
                  EntityText(s_Seen.entity), s_Distances[*s_Nearest],
                  s_Others.empty() ? "" : "; also on screen: ", s_Others);
    }
}

// One closest-hit ray. The DevPkg has no sample of the call, so every option keeps its zero value: ray filter 0
// (eRayLayer_COLLIDE_WITH_ALL by the enum's name), static and dynamic colliders, RAYDETAILS_NONE, no filter callback,
// transparent materials and decals not ignored. *p_State is what a change is told by; *p_Detail the rest.
void SuspectProbe::CastRay(const std::array<float, 3>& p_From, const std::array<float, 3>& p_To, ZEntityType** p_Target,
                           bool p_Timed, std::string* p_State, std::string* p_Detail) {
    if (m_RaysOff) {
        *p_State = "no ray";
        return;
    }

    ZRayQueryInput s_Input {};
    s_Input.m_vFrom = float4(p_From[0], p_From[1], p_From[2], 1.0f);
    s_Input.m_vTo = float4(p_To[0], p_To[1], p_To[2], 1.0f);
    s_Input.m_nRayFilter = 0;
    s_Input.m_eType = ECollidablesType::ECST_STATIC_AND_DYNAMIC;
    s_Input.m_eRayDetailLevel = ERayDetailLevel::RAYDETAILS_NONE;
    s_Input.m_bIgnoreTransparentMaterials = false;
    s_Input.m_bIgnoreDecalMaterials = false;
    auto s_Output = std::make_unique<ZRayQueryOutput>();
    RayCall s_Call {&s_Input, s_Output.get(), false, false};

    const auto s_Start = Clock::now();
    const DWORD s_Code = SafeCastRay(&s_Call);
    const double s_Us = UsSince(s_Start);
    m_RayUsThisTick += s_Us;

    if (s_Code) {
        m_RaysOff = true;
        // Half-written output: its destructor would release whatever is in it.
        (void)s_Output.release();
        *p_State = "no ray";
        LogIf(m_On, "suspect probe: RayCastClosestHit {}; no more rays this session", FaultText(s_Code));
        return;
    }

    if (s_Call.noManager) {
        *p_State = "no collision manager";
        return;
    }

    if (p_Timed) {
        m_Scene.rays.Add(s_Us);
        m_Scene.raysAll.Add(s_Us);
    }

    if (!s_Call.returned && !s_Output->m_bHasHit) {
        *p_State = "clear";
        return;
    }

    ZEntityType** const s_Blocker = s_Output->m_BlockingEntity.m_pObj;
    ZEntityType** const s_Spatial = s_Output->m_pBlockingSpatialEntity.m_entityRef.m_pObj;

    if (IsPartOf(s_Blocker, p_Target) || IsPartOf(s_Spatial, p_Target))
        *p_State = "hit the suspect";
    else if (ZEntityType** const s_Hero = ReadHeroEntity(); IsPartOf(s_Blocker, s_Hero) || IsPartOf(s_Spatial, s_Hero))
        *p_State = "hit 47";
    else
        *p_State = "hit something else";

    *p_Detail = fmt::format(
        " (returned {}, has hit {}, t {:.4f}, layer {}, blocker {}, spatial {}, at ({:.2f}, {:.2f}, "
        "{:.2f}))",
        s_Call.returned, s_Output->m_bHasHit, s_Output->m_nT, s_Output->m_nHitCollisionLayer, EntityText(s_Blocker),
        EntityText(s_Spatial), s_Output->m_vPosition.x, s_Output->m_vPosition.y, s_Output->m_vPosition.z);
}

// --- Cost ---

void SuspectProbe::LogCost(bool p_Final) {
    if (p_Final || m_Scene.costLines.Take())
        LogIf(m_On,
              "suspect probe: cost {} {:.0f} s of play: each ray {}; the rest of the probe (no rays, dumps, walk or "
              "keyword polls) per frame {}; per polling frame {}; each keyword and value poll {}",
              p_Final ? "over the whole" : "of the last 30 s at", m_Scene.elapsed,
              (p_Final ? m_Scene.raysAll : m_Scene.rays).Text(), (p_Final ? m_Scene.framesAll : m_Scene.frames).Text(),
              (p_Final ? m_Scene.pollsAll : m_Scene.polls).Text(),
              (p_Final ? m_Scene.slowPollsAll : m_Scene.slowPolls).Text());

    m_Scene.rays.Reset();
    m_Scene.frames.Reset();
    m_Scene.polls.Reset();
    m_Scene.slowPolls.Reset();

    if (p_Final)
        LogIf(m_On,
              "suspect probe: end of scene: {} dumps, {} outfit scans, rays {}, {} stale suspect positions used; lines "
              "over their caps: suspects {}, keywords {}, events {}, event names {}, descriptors {}, signals {}, "
              "camera {}, sight {}, cost {}, cache {}, keyword changes {}, behavior and hands {}, tell entities {}, "
              "pins {}, values {}, in view {}",
              m_Scene.dumps, m_Scene.scans, m_RaysOff ? "off after a fault" : "on", m_Scene.staleActors,
              m_Scene.suspectLines.Suppressed(), m_Scene.keywordLines.Suppressed(), m_Scene.eventLines.Suppressed(),
              m_Scene.eventNameLines.Suppressed(), m_Scene.descriptorLines.Suppressed(),
              m_Scene.signalLines.Suppressed(), m_Scene.cameraLines.Suppressed(), m_Scene.sightLines.Suppressed(),
              m_Scene.costLines.Suppressed(), m_Scene.cacheLines.Suppressed(), m_Scene.keywordChangeLines.Suppressed(),
              m_Scene.doingLines.Suppressed(), m_Scene.tellEntityLines.Suppressed(), m_Scene.pinLines.Suppressed(),
              m_Scene.valueLines.Suppressed(), m_Scene.inViewLines.Suppressed());
}
