// Mission details (see MissionDetails.h). Engine reads and writes only through the guarded helpers of EntityWalk.h,
// EntityReads.h and Guard.h, and SafeSizeSet below.

#include "MissionDetails.h"

#include "Collections.h" // fr::ArrayElements, fr::EntityRefSize
#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "Guard.h"
#include "ModLog.h"
#include "QolGameIds.h" // fr::kSafehouseBrickRid
#include "QolLogTopics.h"
#include "Scene.h"
#include "SceneOf.h"

#include <Glacier/Hash.h>
#include <Glacier/ZMath.h>
#include <Glacier/ZObject.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// In the safehouse brick.
constexpr uint64_t kControllerId = 0x6ca2ddd8c8364699ull; // VisibilityController 2: hides and shows its target
constexpr uint64_t kSharedId = 0xb96c26aa4590d7a3ull;     // UiPrestigeWallContainer: the cards, then the details
constexpr uint64_t kCardsId = 0x2073cbec81187072ull;      // UiContainer 4: the cards
constexpr uint64_t kDetailsId = 0xf31dbe382cfaa93bull;    // UiContainer 1: the details and their black backing

// The details' height, which their black backing stretches to (the game ignores the backing's own). The details start
// 78 units down the screen, scaled by 1.5: the taller backing ends at 78 + 215 x 1.5 = 400.5. That covers the video's
// cut-off row of icons, which ends at about 399.5; the next row starts at about 403.7. The cards start at 400, and half
// a unit is well under a pixel.
constexpr float kGameDetailsHeight = 200.0f;
constexpr float kDetailsHeight = 215.0f;

// Far more children than the shared container has (2).
constexpr size_t kMaxChildren = 256;

// A TEntityRef's 16 bytes: the entity, then its interface.
using RawRef = std::array<uint64_t, 2>;

// Whether a step is done (or was already), and what it found or did.
struct StepResult {
    bool done = false;
    std::string text;
};

// What a property is, for the log.
std::string PropertyText(std::string_view p_Name, const PropertyLocation& p_Location) {
    switch (p_Location.status) {
        case PropertyLocation::Status::Missing: return fmt::format("{} is missing", p_Name);
        case PropertyLocation::Status::HasGetter: return fmt::format("{} has a getter", p_Name);
        case PropertyLocation::Status::Fault: return fmt::format("{}: {}", p_Name, FaultText(p_Location.faultCode));
        case PropertyLocation::Status::Ok: break;
    }

    return fmt::format("{} is {} ({} bytes)", p_Name, p_Location.typeName[0] ? p_Location.typeName : "<unknown type>",
                       p_Location.typeSize);
}

// Finds the reference to the cards among the shared container's children.
StepResult FindCardsRef(ZEntityType** p_Shared, ZEntityType** p_Cards, RawRef* p_Out) {
    const PropertyLocation s_Location = LocateProperty(p_Shared, "m_aChildren");

    if (s_Location.status != PropertyLocation::Status::Ok || !s_Location.isArray ||
        fr::EntityRefSize(s_Location.elementTypeName) != sizeof(RawRef))
        return {false, PropertyText("the shared container's m_aChildren", s_Location)};

    std::array<uint64_t, 3> s_Header {};

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, s_Header.data(), sizeof(s_Header)))
        return {false, "the shared container's m_aChildren: " + FaultText(s_Code)};

    const auto s_Span =
        fr::ArrayElements(s_Location.address, s_Header[0], s_Header[1], s_Header[2], sizeof(RawRef), kMaxChildren);

    if (!s_Span)
        return {false, "the shared container's m_aChildren is implausible"};

    std::vector<RawRef> s_Children(s_Span->count);

    if (!s_Children.empty()) {
        if (const uint32_t s_Code =
                ReadEngineBytes(s_Span->begin, s_Children.data(), s_Children.size() * sizeof(RawRef)))
            return {false, "the shared container's children: " + FaultText(s_Code)};
    }

    for (const RawRef& s_Child : s_Children) {
        if (s_Child[0] == reinterpret_cast<uintptr_t>(p_Cards) && s_Child[1]) {
            *p_Out = s_Child;
            return {true, {}};
        }
    }

    return {false, fmt::format("the cards aren't among the shared container's {} children", s_Children.size())};
}

// Makes the cards the controller's target, in place of the shared container.
StepResult PointAtCards(ZEntityType** p_Controller, ZEntityType** p_Shared, ZEntityType** p_Cards) {
    const PropertyLocation s_Location = LocateProperty(p_Controller, "m_pTargetControl");

    if (s_Location.status != PropertyLocation::Status::Ok || s_Location.typeSize != sizeof(RawRef) ||
        fr::EntityRefSize(s_Location.typeName) != sizeof(RawRef))
        return {false, PropertyText("the controller's m_pTargetControl", s_Location) + "; not changed"};

    RawRef s_Target {};

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, s_Target.data(), sizeof(s_Target)))
        return {false, fmt::format("the controller's target: {}; not changed", FaultText(s_Code))};

    if (s_Target[0] == reinterpret_cast<uintptr_t>(p_Cards))
        return {true, "the controller's target is already the cards"};

    if (s_Target[0] != reinterpret_cast<uintptr_t>(p_Shared))
        return {false, fmt::format("the controller's target is {}, not the shared container; not changed",
                                   EntityText(reinterpret_cast<ZEntityType**>(s_Target[0])))};

    RawRef s_Cards {};

    if (const StepResult s_Found = FindCardsRef(p_Shared, p_Cards, &s_Cards); !s_Found.done)
        return {false, s_Found.text + "; the controller's target isn't changed"};

    if (const uint32_t s_Code = WriteEngineBytes(s_Location.address, s_Cards.data(), sizeof(s_Cards)))
        return {false, "writing the controller's target: " + FaultText(s_Code)};

    RawRef s_Back {};

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, s_Back.data(), sizeof(s_Back)))
        return {false, "reading the controller's target back: " + FaultText(s_Code)};

    if (s_Back != s_Cards)
        return {false, fmt::format("the controller's target reads back as 0x{:X}, 0x{:X}, not the cards", s_Back[0],
                                   s_Back[1])};

    return {true, fmt::format("the controller's target: {} -> {}", EntityText(p_Shared), EntityText(p_Cards))};
}

struct SizeSetArgs {
    ZEntityType** entity;
    float width, height;
    bool ok;
};

// Sets m_vLayoutSize with its change handler, which lays the control and its children out again; a raw write doesn't.
__declspec(noinline) void SizeSetOf(SizeSetArgs* p_Args) {
    const SVector2 s_Value(p_Args->width, p_Args->height);
    p_Args->ok =
        ZEntityRef(p_Args->entity).SetProperty(Hash::Crc32("m_vLayoutSize"), ZObjectRef::From<SVector2>(s_Value));
}

__declspec(noinline) DWORD SafeSizeSet(SizeSetArgs* p_Args) {
    DWORD s_Code = 0;

    __try {
        SizeSetOf(p_Args);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// Makes the details' container taller, and so their black backing. Returns what it did, or why not.
std::string GrowDetails(const SubEntityLookup& p_Details) {
    if (!p_Details.entity)
        return fmt::format("the details {}: {}", IdText(kDetailsId), LookupText(p_Details));

    std::array<float, 2> s_Size {}; // width, height
    const PropertyLocation s_Location = LocateProperty(p_Details.entity, "m_vLayoutSize");

    if (s_Location.status != PropertyLocation::Status::Ok || s_Location.typeSize != sizeof(s_Size))
        return PropertyText("the details' m_vLayoutSize", s_Location) + "; not changed";

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, s_Size.data(), sizeof(s_Size)))
        return fmt::format("the details' size: {}; not changed", FaultText(s_Code));

    if (s_Size[1] == kDetailsHeight)
        return fmt::format("the details' height is already {}", s_Size[1]);

    if (s_Size[1] != kGameDetailsHeight)
        return fmt::format("the details' height is {}, not {}; not changed", s_Size[1], kGameDetailsHeight);

    s_Size[1] = kDetailsHeight;

    SizeSetArgs s_Args {p_Details.entity, s_Size[0], s_Size[1], false};

    if (const DWORD s_Code = SafeSizeSet(&s_Args))
        return "setting the details' height: " + FaultText(s_Code);

    if (!s_Args.ok)
        return "setting the details' height: the game refused it";

    std::array<float, 2> s_Back {};

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, s_Back.data(), sizeof(s_Back)))
        return "reading the details' height back: " + FaultText(s_Code);

    return fmt::format("the details' height: {} -> {}{}", kGameDetailsHeight, s_Back[1],
                       s_Back == s_Size ? "" : " (not what was written)");
}

// The safehouse brick's root; null in any other scene, or (logged) when the brick isn't loaded.
ZEntityType** SafehouseRoot(ZEntitySceneContext* p_Context) {
    if (!p_Context)
        return nullptr;

    const std::string s_Scene = SceneOf(p_Context);
    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();

    if (!fr::IsFreelancerScene(s_Type) || fr::IsFreelancerMission(s_Type, s_Scene))
        return nullptr;

    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    ZEntityType** s_Root = nullptr;

    for (size_t i = 0; i < s_Bricks.size(); ++i) {
        if (s_Bricks[i].m_RuntimeResourceID.GetID() == fr::kSafehouseBrickRid)
            s_Root = s_Bricks[i].m_EntityRef.m_pObj;
    }

    if (!s_Root)
        LogTo(fr::topics::Safehouse, "mission details: safehouse brick {:016X} not loaded", fr::kSafehouseBrickRid);

    return s_Root;
}

// Looks up the controller and the two containers, and points the controller at the cards.
StepResult Redirect(ZEntityType** p_Root) {
    std::string s_Missing;
    const auto s_Find = [&](uint64_t p_Id, std::string_view p_Name) {
        const SubEntityLookup s_Lookup = LookUpSubEntity(p_Root, nullptr, p_Id);

        if (!s_Lookup.entity)
            s_Missing += fmt::format("; {} {}: {}", p_Name, IdText(p_Id), LookupText(s_Lookup));

        return s_Lookup.entity;
    };

    ZEntityType** const s_Controller = s_Find(kControllerId, "the controller");
    ZEntityType** const s_Shared = s_Find(kSharedId, "the shared container");
    ZEntityType** const s_Cards = s_Find(kCardsId, "the cards");

    if (!s_Missing.empty())
        return {false, "not everything was found, so nothing is changed" + s_Missing};

    return PointAtCards(s_Controller, s_Shared, s_Cards);
}

} // namespace

void MissionDetails::OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    Contained("mission details", "loading stage", [&] { LoadingStage(p_Context, p_Stage); });
}

void MissionDetails::LoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
    if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded)
        m_Pointed = false;

    // The controller at no later stage: the game may have hidden the shared container by then, and nothing would show
    // it again.
    if (p_Stage == ESceneLoadingStage::eLoading_SceneAllocated && m_On) {
        if (ZEntityType** const s_Root = SafehouseRoot(p_Context)) {
            const StepResult s_Pointed = Redirect(s_Root);
            m_Pointed = s_Pointed.done;
            LogTo(fr::topics::Safehouse, "mission details: {}", s_Pointed.text);
        }
    }

    // The details' height once the screen's controls are built.
    if (p_Stage == ESceneLoadingStage::eLoading_ScenePlaying && std::exchange(m_Pointed, false)) {
        if (ZEntityType** const s_Root = SafehouseRoot(p_Context))
            LogTo(fr::topics::Safehouse, "mission details: {}",
                  GrowDetails(LookUpSubEntity(s_Root, nullptr, kDetailsId)));
    }
}
