// The supplier's sites (see SupplierSites.h). Read only: the walk writes
// nothing to the engine (the zone writes its boxes itself). Raw-pointer steps
// follow the guard pattern in Guard.h.

#include "SupplierSites.h"
#include "EventText.h"

#include "EngineText.h" // ShortSceneName
#include "GameIds.h"    // fr::kSupplierPackageTblu
#include "Guard.h"
#include "JsonScan.h" // fr::JsonEventName
#include "LogTopics.h"
#include "ModLog.h"
#include "Scene.h"
#include "SceneOf.h"

// EntityFactory.h needs ZEntity.h (and through it ZObject.h) first.
#include <Glacier/ZEntity.h>

#include <Glacier/EntityFactory.h>
#include <Glacier/Reflection.h>
#include <Glacier/ZObject.h>

#include <chrono>
#include <vector>

namespace {

constexpr std::string_view kTag = "supplier walk";
constexpr size_t kMaxHelpers = 64;      // supplier package helpers collected by the walk
constexpr size_t kMaxBoxesRaw = 50'000; // box volumes collected by the walk
constexpr std::string_view kBoxVolumeClass = "ZBoxVolumeEntity";

// The supplier's stock is rolled when 47 first reaches the supplier: the game
// sends SupplierVisited then. The Randomizer's fr::IsSupplierVisitEvent
// (core/SupplierRules.h) names the same event.
constexpr std::string_view kSupplierVisitEvent = "SupplierVisited";

// --- Guarded workers ---

template <size_t N>
void CopyPrintable(const char* p_Text, size_t p_Size, char (&p_Out)[N]) {
    size_t i = 0;

    for (; p_Text && i < p_Size && p_Text[i] && i + 1 < N; ++i) {
        if (p_Text[i] < 0x20 || p_Text[i] > 0x7E) {
            p_Out[0] = '\0';
            return;
        }

        p_Out[i] = p_Text[i];
    }

    p_Out[i] = '\0';
}

struct TypeNameOut {
    char name[128];
};

__declspec(noinline) void TypeNameOf(const STypeID* p_TypeId, TypeNameOut* p_Out) {
    p_Out->name[0] = '\0';
    const IType* s_TypeInfo = p_TypeId->GetTypeInfo();
    const char* s_Name = s_TypeInfo ? s_TypeInfo->pszTypeName : nullptr;
    CopyPrintable(s_Name, sizeof(p_Out->name), p_Out->name);
}

__declspec(noinline) DWORD SafeTypeName(const STypeID* p_TypeId, TypeNameOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        TypeNameOf(p_TypeId, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

__declspec(noinline) void ClassTypeOf(const ZEntityType* p_Type, const void** p_Out) {
    *p_Out = nullptr;
    const TArray<SInterfaceData>* s_Interfaces = p_Type->m_pInterfaceData;

    if (s_Interfaces && s_Interfaces->size() > 0)
        *p_Out = (*s_Interfaces)[0].m_Type;
}

__declspec(noinline) DWORD SafeClassType(const ZEntityType* p_Type, const void** p_Out) {
    DWORD s_Code = 0;

    __try {
        ClassTypeOf(p_Type, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

uint64_t FactoryRid(ZEntityBlueprintFactoryBase* p_Factory) {
    uint64_t s_Rid = 0;

    if (!p_Factory || ReadFactoryRid(p_Factory, &s_Rid))
        return 0;

    return s_Rid;
}

} // namespace

const std::string& SupplierSites::ClassNameOf(ZEntityType* p_Type) {
    static const std::string s_None;
    const void* s_TypeId = nullptr;

    if (!p_Type || SafeClassType(p_Type, &s_TypeId) || !s_TypeId)
        return s_None;

    const auto s_Cached = m_ClassNames.find(s_TypeId);

    if (s_Cached != m_ClassNames.end())
        return s_Cached->second;

    TypeNameOut s_Name {};

    if (SafeTypeName(static_cast<const STypeID*>(s_TypeId), &s_Name))
        s_Name.name[0] = '\0';

    return m_ClassNames.emplace(s_TypeId, std::string(s_Name.name)).first->second;
}

// --- Loading ---

bool SupplierSites::On() const {
    return m_Zone.NeedsWalk() || (m_Extension && m_Extension->WantsWalk());
}

void SupplierSites::LoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    if (On())
        Contained(kTag, "loading stage", [&] { Stage(p_Context, p_Stage); });
}

void SupplierSites::Arm(bool p_Mission, std::string_view p_Scene) {
    // A restart may load again without a ClearScene in between.
    Clear();
    m_Scene = std::string(p_Scene);
    m_Mission = p_Mission;
    m_EventsOn.store(p_Mission, std::memory_order_relaxed);
}

void SupplierSites::Stage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
    if (!p_Context)
        return;

    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();
    const std::string s_Scene =
        SceneOf(p_Context); // a full variant (Landslide, The Author) counts as its contract's scene

    if (fr::IsMainMenuScene(p_Context->m_SceneInitParameters.m_SceneResource.ToStringView()))
        m_Zone.ForgetSession();

    if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded ||
        (p_Stage == ESceneLoadingStage::eLoading_SceneStarted && m_Scene != s_Scene))
        Arm(fr::IsFreelancerMission(s_Type, s_Scene), s_Scene);

    if (!m_Mission)
        return;

    if (p_Stage == ESceneLoadingStage::eLoading_SceneStarted && !m_Found) {
        m_Found = true;
        Walk(p_Context->m_aLoadedBricks);
    }
    else if (p_Stage == ESceneLoadingStage::eLoading_ScenePlaying && m_Found && !m_Playing) {
        m_Playing = true;
        m_Play = 0.0;

        if (m_Extension)
            m_Extension->Playing();
    }
}

// --- The walk ---

void SupplierSites::Walk(const TArray<SBrickAllocationInfo>& p_Bricks) {
    std::vector<ZEntityType**> s_Helpers; // supplier package helpers
    std::vector<ZEntityType**> s_Boxes;   // box volumes (a helper's private volume among them)
    const auto s_Start = std::chrono::steady_clock::now();
    const WalkStats s_Stats = VisitAllEntities(p_Bricks, [&](const VisitedEntity& p_Visited) {
        if (!p_Visited.type)
            return false;

        const uint64_t s_Rid = p_Visited.factory ? FactoryRid(p_Visited.factory) : 0;

        if (s_Rid == fr::kSupplierPackageTblu && s_Helpers.size() < kMaxHelpers) {
            s_Helpers.push_back(p_Visited.entity);
            return true;
        }

        const std::string& s_Class = ClassNameOf(p_Visited.type);

        if (s_Class == kBoxVolumeClass && s_Boxes.size() < kMaxBoxesRaw)
            s_Boxes.push_back(p_Visited.entity);

        if (m_Extension)
            m_Extension->Visit(p_Visited, s_Rid, s_Class);

        return false;
    });
    size_t s_Faults = s_Stats.faults;
    std::string s_Counts;

    if (m_Extension)
        s_Counts = m_Extension->Walked(m_Scene, s_Faults);

    if (m_Zone.NeedsWalk())
        m_Zone.Apply(m_Scene, s_Helpers, s_Boxes, s_Stats.bricks.size());

    LogTo(fr::LogTopic::SupplierCrates, "supplier walk: {}: {} bricks, {} entities{}, {:.1f} ms{}{}; {} faults",
          ShortSceneName(m_Scene), s_Stats.bricks.size(), s_Stats.visited,
          s_Stats.capped ? " (stopped at the entity cap)" : "",
          std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count(),
          s_Counts.empty() ? "" : ": ", s_Counts, s_Faults);
}

// --- Per frame ---

void SupplierSites::FrameTick(double p_GameSeconds) noexcept {
    if (On())
        Contained(kTag, "frame update", [&] { Tick(p_GameSeconds); });
}

void SupplierSites::Tick(double p_GameSeconds) {
    if (!m_Found || !m_Playing)
        return;

    m_Play += p_GameSeconds;

    if (m_Extension)
        m_Extension->Tick(m_Play);

    if (m_VisitPending.exchange(false, std::memory_order_relaxed)) {
        if (m_Extension)
            m_Extension->OnSupplierVisited();

        m_Zone.OnSupplierVisited();
    }

    m_Zone.Tick(m_Play);
}

// --- Events (any thread) ---

void SupplierSites::OnEventSent(uint32_t, const EventText& p_Event) noexcept {
    if (On() && m_EventsOn.load(std::memory_order_relaxed))
        Contained(kTag, "event", [&] { EventSent(p_Event); });
}

void SupplierSites::EventSent(const EventText& p_Event) {
    // The next frame tells the zone and the extension.
    if (fr::JsonEventName(p_Event.JsonOrEmpty()) == kSupplierVisitEvent)
        m_VisitPending.store(true, std::memory_order_relaxed);
}

// --- Clear ---

void SupplierSites::SceneClear() noexcept {
    Contained(kTag, "scene clear", [&] { Clear(); });
}

void SupplierSites::Clear() {
    m_EventsOn.store(false, std::memory_order_relaxed);

    if (m_Extension)
        m_Extension->OnSceneClear();

    m_Zone.OnSceneClear();
    Forget();
}

void SupplierSites::Forget() {
    m_VisitPending.store(false, std::memory_order_relaxed);
    m_Scene.clear();
    m_Mission = false;
    m_Found = false;
    m_Playing = false;
    m_Play = 0.0;
}
