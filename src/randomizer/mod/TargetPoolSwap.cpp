// Target pool shuffle (see TargetPoolSwap.h). Every raw engine read and
// write follows the guard pattern in Guard.h.

#include "TargetPoolSwap.h"

#include "ActorTypes.h"          // fr::ActorTypeName
#include "../core/FullVariant.h" // fr::FullVariant
#include "../core/MoverTable.h"  // the scene's movers
#include "SceneKinds.h"          // mild scenes, mission brick, known helper ids, role names
#include "../core/Variants.h"    // fr::TargetPoolExclusions, fr::MoverTableVariants
#include "ActorReads.h"
#include "Collections.h" // fr::ArrayElements
#include "EngineText.h"
#include "EntityWalk.h"
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "Scene.h"
#include "SceneOf.h"

#include <Globals.h>

#include <Glacier/ZActor.h>
#include <Glacier/ZOutfit.h>
#include <Glacier/ZResourceID.h>
#include <Glacier/ZTypeRegistry.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <span>

namespace {

constexpr size_t kMaxPoolElements = 4'096;
constexpr size_t kElementSize = 16; // TEntityRef<ZActor>: the entity, then the interface
struct ActorBits {
    bool startEnabled;
    bool crowd;
    bool hasKit;
    int32_t actorType;
};

std::optional<ActorBits> ReadActorBits(const ZActor* p_Actor) {
    ActorCore s_Core {};
    KitTypeOut s_Kit {};

    if (SafeActorCore(p_Actor, &s_Core) || SafeKitType(p_Actor, &s_Kit))
        return std::nullopt;

    return ActorBits {s_Core.startEnabled, s_Core.crowd, s_Kit.hasKit, s_Kit.actorType};
}

// What the shuffle knows about one actor entity.
struct ActorInfo {
    ZEntityType** entity = nullptr;
    const ZActor* actor = nullptr;
    uint64_t id = 0;
    uint64_t brickRid = 0;
    std::optional<std::string> name; // empty when unreadable
    std::optional<ActorBits> bits;
    std::optional<fr::Guid> repo;
};

ActorInfo ReadActorInfo(ZEntityType** p_Entity, const ZActor* p_Actor, uint64_t p_Id, uint64_t p_BrickRid) {
    ActorInfo s_Out {p_Entity, p_Actor, p_Id, p_BrickRid, {}, {}, {}};
    NameOut s_Name {};

    if (!SafeActorName(p_Actor, &s_Name))
        s_Out.name = s_Name.text;

    s_Out.bits = ReadActorBits(p_Actor);
    s_Out.repo = ReadActorRepo(p_Entity);
    return s_Out;
}

int32_t KindOf(const ActorInfo& p_Info) {
    return p_Info.bits && p_Info.bits->hasKit ? p_Info.bits->actorType : fr::kUnknownActorKind;
}

std::string KindText(int32_t p_Kind) {
    return p_Kind == fr::kUnknownActorKind ? std::string("kind unknown") : fr::ActorTypeName(p_Kind);
}

// "\"Name\" 0123456789abcdef repo <guid> [eAT_Guard]"
std::string ActorLine(const ActorInfo& p_Info) {
    return fmt::format("{} {} repo {} [{}]", p_Info.name ? fmt::format("\"{}\"", *p_Info.name) : "<name unreadable>",
                       IdText(p_Info.id), p_Info.repo ? fr::FormatGuid(*p_Info.repo) : std::string("<none>"),
                       KindText(KindOf(p_Info)));
}

// "mission brick (dedicated target)", "scene NPC brick 00CDEB..." or "brick unknown".
std::string BrickText(uint64_t p_Brick, uint64_t p_MissionBrick) {
    return fr::PoolBrickText(p_Brick, p_MissionBrick);
}

// "start disabled, mission brick (dedicated target)"
std::string PlaceText(const ActorInfo& p_Info, uint64_t p_MissionBrick) {
    const char* s_Start = !p_Info.bits                ? "start enabled unread"
                          : p_Info.bits->startEnabled ? "start enabled"
                                                      : "start disabled";
    return fmt::format("{}, {}", s_Start, BrickText(p_Info.brickRid, p_MissionBrick));
}

// Why the TArray header at p_Header cannot be shortened to fewer elements,
// or empty: it must hold p_Count elements in one of the pool's storages, not inline.
std::optional<std::string> HeaderProblem(uintptr_t p_Header, const std::vector<uintptr_t>& p_Storages, size_t p_Count) {
    struct {
        uintptr_t begin;
        uintptr_t end;
        uint64_t flags;
    } s_Array {};

    if (const uint32_t s_Code = ReadEngineBytes(p_Header, &s_Array, sizeof(s_Array)))
        return "m_aActors " + FaultText(s_Code);

    if (s_Array.flags & (uint64_t {1} << 62))
        return std::string("m_aActors is stored inline");

    if (std::find(p_Storages.begin(), p_Storages.end(), s_Array.begin) == p_Storages.end())
        return fmt::format("m_aActors at 0x{:X} holds elements at 0x{:X}, not the pool's", p_Header, s_Array.begin);

    if (s_Array.end != s_Array.begin + p_Count * kElementSize)
        return fmt::format("m_aActors at 0x{:X} ends at 0x{:X}, not after {} elements", p_Header, s_Array.end, p_Count);

    return std::nullopt;
}

constexpr std::string_view kTag = "target pool";

} // namespace

void TargetPoolSwap::Configure(bool p_On, double p_ShareMin, double p_ShareMax, bool p_AnyGuard) {
    m_On = p_On;
    m_AnyGuard = p_AnyGuard;
    m_Shares =
        fr::ClampShareRange(p_ShareMin, p_ShareMax, {fr::kDefaultTargetPoolSwapMin, fr::kDefaultTargetPoolSwapMax});
}

void TargetPoolSwap::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                                    const std::optional<fr::SeedResolution>& p_Seed) noexcept {
    // Off, it still takes the people who can never be targets out of a mild
    // pool (the main story mission's targets, a map variant's own targets,
    // the NPCs it strands or shuts in).
    Contained(kTag, "loading stage", [&] { LoadingStage(p_Stage, p_Context, p_Seed); });
}

void TargetPoolSwap::OnSceneClear() noexcept {
    m_Done = false;
    m_ExclusionsOnly = false;
    m_Book.Reset();
}

void TargetPoolSwap::LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                                  const std::optional<fr::SeedResolution>& p_Seed) {
    if (!p_Context)
        return;

    const char* s_Stage = nullptr;

    switch (p_Stage) {
        case ESceneLoadingStage::eLoading_AssetsLoaded: {
            m_Done = false;
            m_ExclusionsOnly = false;
            m_Book.Reset();
            return;
        }
        case ESceneLoadingStage::eLoading_SceneAllocated: s_Stage = "eLoading_SceneAllocated"; break;
        // Only when the bricks had no entities at eLoading_SceneAllocated.
        case ESceneLoadingStage::eLoading_SceneStarted: s_Stage = "eLoading_SceneStarted"; break;
        default: return;
    }

    if (m_Done)
        return;

    const std::string s_Scene =
        SceneOf(p_Context); // a full variant (Landslide, The Author) counts as its contract's scene
    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();

    if (!fr::IsFreelancerMission(s_Type, s_Scene)) {
        m_Done = true;
        return;
    }

    // Hot (alerted) missions and showdowns: log every picker's pool, never swap (off: nothing).
    if (!fr::IsMildMissionScene(s_Scene)) {
        m_Done = m_On ? LogOtherPools(p_Context, s_Stage) : true;
        return;
    }

    // Rolls follow the dials' scene seed; an unknown one would give every
    // campaign the same pool: no swaps then, only the people who can never be
    // targets are taken out.
    const bool s_KnownSeed = p_Seed && p_Seed->source != fr::SeedSource::Fallback && p_Seed->seed != 0;

    if (m_On && !s_KnownSeed)
        LogTo(fr::LogTopic::Targets, "target pool: {}: {}; no swaps", s_Scene,
              p_Seed ? fmt::format("seed {} ({}) is unknown", p_Seed->seed, fr::SeedSourceName(p_Seed->source))
                     : std::string("no seed resolved for this mission"));

    const bool s_Swaps = m_On && s_KnownSeed;
    m_ExclusionsOnly = !s_Swaps;
    m_Done = Run(p_Context, p_Seed ? *p_Seed : fr::SeedResolution {fr::SeedSource::Fallback, 0}, s_Stage, s_Swaps);
}

bool TargetPoolSwap::LogOtherPools(ZEntitySceneContext* p_Context, const char* p_Stage) {
    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    const std::string s_Scene = SceneOf(p_Context);
    std::vector<uint64_t> s_All;

    for (size_t i = 0; i < s_Bricks.size(); ++i)
        s_All.push_back(s_Bricks[i].m_RuntimeResourceID.GetID());

    std::vector<ClassEntity> s_Pickers;
    const WalkStats s_Walk = FindEntitiesOfClass(s_Bricks, s_All, kTargetPickerClass, s_Pickers);

    if (s_Walk.visited == 0 && std::string_view(p_Stage) != "eLoading_SceneStarted")
        return false;

    LogTo(fr::LogTopic::Targets,
          "target pool (log only, not a mild mission): {} at {}: {} bricks, {} entities, {} faults: {} {}", s_Scene,
          p_Stage, s_Bricks.size(), s_Walk.visited, s_Walk.faults, s_Pickers.size(), kTargetPickerClass);

    if (!*Globals::TypeRegistry)
        return true;

    const STypeID* s_ActorType = (*Globals::TypeRegistry)->GetTypeID(ZString(std::string_view("ZActor")));
    constexpr size_t kMaxLogged = 128;

    for (const ClassEntity& s_Picker : s_Pickers) {
        const RawPool s_Pool = ReadPool(s_Picker.entity);
        LogTo(fr::LogTopic::Targets, "target pool (log only): {} {} in brick {:016X}: {} elements{}",
              kTargetPickerClass, IdText(s_Pool.ownerId), s_Picker.brickRid, s_Pool.items.size(),
              s_Pool.why.empty() ? std::string() : " <" + s_Pool.why + ">");

        for (size_t i = 0; i < s_Pool.items.size() && i < kMaxLogged; ++i) {
            const RawElement& s_Element = s_Pool.items[i];
            void* s_Actor = nullptr;

            if (!s_Element.entity || !s_ActorType || SafeInterface(s_Element.entity, s_ActorType, &s_Actor) ||
                !s_Actor) {
                LogTo(fr::LogTopic::Targets, "target pool (log only): [{}] unreadable", i);
                continue;
            }

            std::string s_Class;
            uint64_t s_Id = 0;
            ReadEntityClassName(s_Element.entity, s_Class, &s_Id);
            const ActorInfo s_Info = ReadActorInfo(s_Element.entity, static_cast<const ZActor*>(s_Actor), s_Id, 0);
            LogTo(fr::LogTopic::Targets, "target pool (log only): [{}] {} ({})", i, ActorLine(s_Info),
                  PlaceText(s_Info, s_Picker.brickRid));
        }
    }

    return true;
}

TargetPoolSwap::RawPool TargetPoolSwap::ReadPool(ZEntityType** p_Owner) const {
    RawPool s_Out;
    s_Out.owner = p_Owner;

    if (const uint32_t s_Code = ReadEntityClassName(p_Owner, s_Out.ownerClass, &s_Out.ownerId)) {
        s_Out.why = "owner " + FaultText(s_Code);
        return s_Out;
    }

    const PropertyLocation s_Location = LocateProperty(p_Owner, "m_aActors");

    switch (s_Location.status) {
        case PropertyLocation::Status::Ok: break;
        case PropertyLocation::Status::Missing: s_Out.why = "no m_aActors"; return s_Out;
        case PropertyLocation::Status::HasGetter: s_Out.why = "m_aActors has a getter"; return s_Out;
        case PropertyLocation::Status::Fault: s_Out.why = "m_aActors " + FaultText(s_Location.faultCode); return s_Out;
    }

    if (!s_Location.isArray || s_Location.elementSize != kElementSize ||
        std::string_view(s_Location.elementTypeName) != "TEntityRef<ZActor>") {
        s_Out.why = fmt::format("m_aActors is {} (element {}, {} bytes), not TArray<TEntityRef<ZActor>>",
                                s_Location.typeName[0] ? s_Location.typeName : "<unknown>",
                                s_Location.elementTypeName[0] ? s_Location.elementTypeName : "<unknown>",
                                s_Location.elementSize);
        return s_Out;
    }

    struct {
        uintptr_t begin;
        uintptr_t end;
        uint64_t flags;
    } s_Array {};

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, &s_Array, sizeof(s_Array))) {
        s_Out.why = "array " + FaultText(s_Code);
        return s_Out;
    }

    const auto s_Span = fr::ArrayElements(s_Location.address, s_Array.begin, s_Array.end, s_Array.flags, kElementSize,
                                          kMaxPoolElements);

    if (!s_Span) {
        s_Out.why = fmt::format("implausible array (begin 0x{:X}, end 0x{:X}, flags 0x{:X})", s_Array.begin,
                                s_Array.end, s_Array.flags);
        return s_Out;
    }

    s_Out.property = s_Location.address;
    s_Out.elements = s_Span->begin;

    for (size_t i = 0; i < s_Span->count; ++i) {
        RawElement s_Element;
        static_assert(sizeof(RawElement) == kElementSize);

        if (const uint32_t s_Code = ReadEngineBytes(s_Span->begin + i * kElementSize, &s_Element, kElementSize)) {
            s_Out.why = fmt::format("element {} {}", i, FaultText(s_Code));
            s_Out.items.clear();
            return s_Out;
        }

        s_Out.items.push_back(s_Element);
    }

    return s_Out;
}

bool TargetPoolSwap::Run(ZEntitySceneContext* p_Context, const fr::SeedResolution& p_Seed, const char* p_Stage,
                         bool p_Swaps) {
    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    const std::string s_Scene = SceneOf(p_Context);
    const auto s_Untouched = [&](const std::string& p_Why) {
        LogTo(fr::LogTopic::Targets, "target pool: {} at {}: {}; pool left untouched", s_Scene, p_Stage, p_Why);
        return true;
    };

    // The mover table lists the repository ids of the NPCs recorded moving in
    // the scene as loaded, plus the people the user prefers there by hand
    // (TargetDecisions.inc). The full Landslide's crowd is not mild Sapienza's
    // (mission01's day crowd is not loaded there), so it is looked up by
    // Landslide's own scene (its _scene_mamba.entity rows; any case). The full
    // Author keeps mild Sapienza's day crowd bricks: its own scene's rows once
    // recorded, mild Sapienza's until then (fr::MoverTableScene).
    const std::string s_Loaded(p_Context->m_SceneInitParameters.m_SceneResource.ToStringView());
    const bool s_Swapped = IsSwappedScene(s_Loaded);
    const std::optional<fr::SceneAlias> s_Alias = CurrentSceneAlias();
    // By the alias's key: the full Icon and the full Bad Boy share a scene, as
    // do the full Marrakesh night and the full Entertainer.
    const fr::FullVariant* s_Full =
        s_Swapped ? fr::FullVariantOfLoad(s_Alias ? std::string_view(s_Alias->fullKey) : std::string_view(), s_Loaded)
                  : nullptr;
    const std::string s_TableScene =
        s_Swapped ? fr::MoverTableScene(s_Alias ? &*s_Alias : nullptr, s_Loaded, fr::SceneMovers(s_Loaded).has_value())
                  : s_Scene;
    const std::string s_FullName = s_Full ? std::string(s_Full->fullName) : std::string("the swapped scene");

    std::vector<uint64_t> s_LoadedRids;

    for (size_t i = 0; i < s_Bricks.size(); ++i)
        s_LoadedRids.push_back(s_Bricks[i].m_RuntimeResourceID.GetID());

    // The main story mission's targets at this location (fr::StoryTargets:
    // the Washington twins at Sgail, ...), always; a loaded map variant's own
    // story targets (VariantOption::notTargets: its elusive target, ...), the
    // actors it strands (removed) or shuts in (fr::SealedActors: the Garden
    // Show's closed mansion) and, under a full variant, its own target
    // (fr::FullVariant::neverTargets: Marco Abiatti, Craig Black, Bartholomew
    // Argus): never targets. Without swaps (the shuffle off, or no known seed)
    // they are only taken out of the pool.
    const std::set<fr::Guid> s_Excluded = fr::TargetPoolExclusions(s_Scene, s_LoadedRids, s_Full);
    const std::string s_NoSwapsWhy = m_On ? "the campaign seed is not known" : "the target shuffle is off";

    if (!p_Swaps && s_Excluded.empty()) {
        LogTo(fr::LogTopic::Targets, "target pool: {}: {} and no one here is ruled out as a target; pool left as it is",
              s_Scene, s_NoSwapsWhy);
        return true;
    }

    if (!p_Swaps)
        LogTo(fr::LogTopic::Targets,
              "target pool: {}: {}: nothing is swapped in, only the {} people who can never be "
              "targets here are taken out of the pool",
              s_Scene, s_NoSwapsWhy, s_Excluded.size());

    // Swaps only: unlisted guards of the pool's bricks as candidates.
    const bool s_AnyGuard = p_Swaps && m_AnyGuard;

    // A loaded map variant brings its own crowd: its own rows when it was
    // recorded (The Drop), otherwise the normal map's. A lighting-only
    // variant (Night, The Icon's lighting) has the normal map's crowd and rows.
    // A layer full variant (the full Bad Boy) has its base's scene plus its own
    // people: its rows are tagged with its key, the scene's untagged rows being
    // its base's (the full Icon's).
    const std::vector<std::string_view> s_Variants = fr::MoverTableVariants(s_LoadedRids, s_Full);
    const fr::MoverTableChoice s_Choice = fr::ChooseMoverTable(s_TableScene, s_Variants);

    // Civilians must be known walkers (stationary ones may be real crowds: party
    // guests in groups); guards need no table with target_pool_any_guard.
    // The GoodWalker and Walker rows are the walkers (fr::TargetPoolWalkers;
    // the draw takes the good walkers first): a MoverTier::Stopper row walks
    // somewhere early and then stands, so its civilian never joins the pool
    // and its guard is a stationary guard, eligible only with
    // target_pool_any_guard (in another brick too: the table vouches for it at
    // any tier, s_ListedMovers). None without swaps: no candidate, no
    // stationary entry.
    const auto s_MoverTiers = p_Swaps ? fr::SceneMovers(s_TableScene, s_Choice.variant) : std::nullopt;
    const std::optional<fr::TargetPoolWalkerSets> s_Walkers =
        s_MoverTiers ? std::optional<fr::TargetPoolWalkerSets>(fr::TargetPoolWalkers(*s_MoverTiers)) : std::nullopt;
    std::set<fr::Guid> s_ListedMovers;

    if (s_MoverTiers) {
        for (const auto& [s_Repo, s_Tier] : *s_MoverTiers)
            s_ListedMovers.insert(s_Repo);
    }

    const std::string s_Listed =
        s_MoverTiers ? fmt::format("{} movers listed", s_MoverTiers->size()) : std::string("none recorded yet");

    if (p_Swaps) {
        if (!s_Choice.variant.empty() && s_Choice.variant == s_Choice.loaded)
            LogTo(fr::LogTopic::Targets, "target pool: {}: map variant {} loaded: its own mover table is used ({})",
                  s_Scene, s_Choice.variant, s_Listed);
        // A layer with no rows of its own (or another loaded variant first): the rows of a
        // variant loaded with it, such as the one whose bricks its wrapper loads.
        else if (!s_Choice.variant.empty())
            LogTo(fr::LogTopic::Targets,
                  "target pool: {}: map variant {} loaded, but no mover table was recorded for it: the mover table "
                  "of {} (also loaded) is used ({})",
                  s_Scene, s_Choice.loaded, s_Choice.variant, s_Listed);
        else if (s_Choice.fallback)
            LogTo(fr::LogTopic::Targets,
                  "target pool: {}: map variant {} loaded, but no mover table was recorded for it: the normal map's is "
                  "used "
                  "({}); its own crowd is not listed yet",
                  s_Scene, s_Choice.loaded, s_Listed);
        else if (s_Choice.lightingOnly)
            LogTo(fr::LogTopic::Targets,
                  "target pool: {}: map variant {} loaded (lighting only: the normal map's crowd): the normal map's "
                  "mover "
                  "table is used ({})",
                  s_Scene, s_Choice.loaded, s_Listed);
        else if (!s_Swapped)
            LogTo(fr::LogTopic::Targets, "target pool: {}: normal map: the normal map's mover table is used ({})",
                  s_Scene, s_Listed);
    }

    // "mild Sapienza's", "mild Marrakesh's": the contract scene's table.
    const std::string s_ContractTable =
        s_Full ? fmt::format("mild {}'s", s_Full->location) : std::string("the contract scene's");

    if (p_Swaps) {
        if (s_Swapped && s_TableScene != s_Loaded)
            LogTo(fr::LogTopic::Targets,
                  "target pool: {}: {}: {} mover table is used ({} keeps its day crowd; {}); no table recorded for {} "
                  "yet",
                  s_Scene, s_FullName, s_ContractTable, s_Full ? s_Full->display : std::string_view("it"), s_Listed,
                  s_Loaded);
        else if (s_Swapped)
            LogTo(fr::LogTopic::Targets, "target pool: {}: {}: {} mover table is not used ({}); {}", s_Scene,
                  s_FullName, s_ContractTable,
                  s_Full && s_Full->sharesCrowd ? "its own was recorded" : "its NPCs are not loaded here",
                  s_MoverTiers ? fmt::format("the table recorded for {} is used ({} movers listed)", s_Loaded,
                                             s_MoverTiers->size())
                               : fmt::format("no table recorded for {} yet", s_Loaded));
    }

    // No candidate then, but the people who can never be targets here are still taken out.
    if (p_Swaps && !s_Walkers && !m_AnyGuard)
        LogTo(fr::LogTopic::Targets,
              "target pool: {}: no mover table for this scene and target_pool_any_guard is off: nothing is swapped in",
              s_Scene);
    else if (p_Swaps && !s_Walkers)
        LogTo(fr::LogTopic::Targets, "target pool: {}: no mover table for this scene: guards only", s_Scene);

    // A full variant's is its package's copy of the contract's mission brick (SceneOf.h).
    const auto s_BrickPath = MildMissionBrickOf(s_Scene);

    if (!s_BrickPath)
        return s_Untouched("no mission brick path");

    const uint64_t s_BrickRid = ZRuntimeResourceID::FromString(fmt::format("[{}].pc_entitytype", *s_BrickPath)).GetID();
    ZEntityType** s_Root = nullptr;
    size_t s_BrickIndex = 0;

    for (size_t i = 0; i < s_Bricks.size(); ++i) {
        if (s_Bricks[i].m_RuntimeResourceID.GetID() == s_BrickRid) {
            s_Root = s_Bricks[i].m_EntityRef.m_pObj;
            s_BrickIndex = i;
        }
    }

    const bool s_LastChance = std::string_view(p_Stage) == "eLoading_SceneStarted";

    if (!s_Root) {
        if (s_LastChance)
            return s_Untouched(fmt::format("mission brick {} not loaded", *s_BrickPath));

        LogTo(fr::LogTopic::Targets,
              "target pool: {} at {}: mission brick {} not loaded yet; tried again at eLoading_SceneStarted", s_Scene,
              p_Stage, *s_BrickPath);
        return false;
    }

    if (!*Globals::TypeRegistry)
        return s_Untouched("no type registry");

    const STypeID* s_ActorType = (*Globals::TypeRegistry)->GetTypeID(ZString(std::string_view("ZActor")));

    if (!s_ActorType)
        return s_Untouched("ZActor is not in the type registry");

    // The picker(s) in the mission brick.
    const TargetPickers s_Found = FindTargetPickers(s_Bricks, std::span<const size_t>(&s_BrickIndex, 1));
    const WalkStats& s_PickerWalk = s_Found.walk;

    if (s_PickerWalk.visited == 0) {
        if (s_LastChance)
            return s_Untouched("the mission brick has no entities");

        LogTo(fr::LogTopic::Targets,
              "target pool: {} at {}: mission brick has no entities yet; tried again at eLoading_SceneStarted", s_Scene,
              p_Stage);
        return false;
    }

    // Drawn from the scene seed, so a restart gets the same share (and the same swaps).
    const double s_Share = !p_Swaps ? 0.0 : fr::ShareAt(m_Shares, fr::DrawSwapShare(p_Seed.seed, s_Scene));
    LogTo(
        fr::LogTopic::Targets,
        "target pool: {} at {}: seed {} ({}); mover table {}; any guard {}; mission brick {} ({} entities, {} faults): "
        "{} {}",
        s_Scene, p_Stage, p_Seed.seed, fr::SeedSourceName(p_Seed.source),
        s_Walkers
            ? fmt::format("{} actors, {} of them walkers ({} good walkers, {} others; the {} stoppers stand)",
                          s_MoverTiers->size(), s_Walkers->all.size(), s_Walkers->good.size(),
                          s_Walkers->all.size() - s_Walkers->good.size(), s_MoverTiers->size() - s_Walkers->all.size())
            : std::string("none"),
        s_AnyGuard, *s_BrickPath, s_PickerWalk.visited, s_PickerWalk.faults, s_Found.pickers.size(),
        kTargetPickerClass);

    if (p_Swaps)
        LogTo(fr::LogTopic::Targets, "target pool: share {:.3f} of the pool (random in [{}, {}])", s_Share,
              m_Shares.min, m_Shares.max);

    // The template helper, by its known id, as a cross-check.
    std::optional<RawPool> s_Helper;

    if (const auto s_HelperId = fr::KnownTargetPoolHelper(s_BrickRid)) {
        const SubEntityLookup s_Lookup = LookUpSubEntity(s_Root, nullptr, *s_HelperId);

        if (s_Lookup.faultStep && !s_Lookup.entity)
            LogTo(fr::LogTopic::Targets, "target pool: helper {}: lookup ({}) {}", IdText(*s_HelperId),
                  s_Lookup.faultStep, FaultText(s_Lookup.faultCode));
        else if (!s_Lookup.entity)
            LogTo(fr::LogTopic::Targets, "target pool: helper {}: not in the mission brick", IdText(*s_HelperId));
        else
            s_Helper = ReadPool(s_Lookup.entity);

        if (s_Helper && !s_Helper->why.empty()) {
            LogTo(fr::LogTopic::Targets, "target pool: helper {}: {}", IdText(*s_HelperId), s_Helper->why);
            s_Helper.reset();
        }
    }
    else {
        LogTo(fr::LogTopic::Targets,
              "target pool: no known helper id for this mission brick; the picker alone decides");
    }

    std::vector<RawPool> s_Pickers;

    for (ZEntityType** s_Entity : s_Found.pickers) {
        RawPool s_Pool = ReadPool(s_Entity);
        LogTo(fr::LogTopic::Targets, "target pool: {} {}: m_aActors at 0x{:X}, elements at 0x{:X}, {} elements{}",
              kTargetPickerClass, IdText(s_Pool.ownerId), s_Pool.property, s_Pool.elements, s_Pool.items.size(),
              s_Pool.why.empty() ? std::string() : " <" + s_Pool.why + ">");

        if (!s_Pool.why.empty())
            continue;

        if (s_Helper && s_Pool.items != s_Helper->items) {
            LogTo(fr::LogTopic::Targets, "target pool: {} {}: its list differs from the helper's; not the target pool",
                  kTargetPickerClass, IdText(s_Pool.ownerId));
            continue;
        }

        s_Pickers.push_back(std::move(s_Pool));
    }

    if (s_Pickers.empty())
        return s_Untouched(fmt::format("no readable {} {}", kTargetPickerClass,
                                       s_Helper ? "holding the helper's list" : "in the mission brick"));

    if (!s_Helper && s_Pickers.size() > 1)
        return s_Untouched(fmt::format("{} readable {} and no helper to tell which is the target pool",
                                       s_Pickers.size(), kTargetPickerClass));

    const std::vector<RawElement> s_Original = s_Pickers.front().items;

    // Every place the list is stored: each picker, and the helper when it is a separate copy.
    std::vector<uintptr_t> s_Storages;

    for (const RawPool& s_Pool : s_Pickers)
        s_Storages.push_back(s_Pool.elements);

    if (s_Helper) {
        const bool s_Shared = std::find(s_Storages.begin(), s_Storages.end(), s_Helper->elements) != s_Storages.end();
        LogTo(fr::LogTopic::Targets, "target pool: helper {}: m_aActors at 0x{:X}, elements at 0x{:X}, {} elements: {}",
              IdText(s_Helper->ownerId), s_Helper->property, s_Helper->elements, s_Helper->items.size(),
              s_Shared ? "the picker's own storage" : "a separate copy (written too)");

        if (!s_Shared)
            s_Storages.push_back(s_Helper->elements);
    }

    std::sort(s_Storages.begin(), s_Storages.end());
    s_Storages.erase(std::unique(s_Storages.begin(), s_Storages.end()), s_Storages.end());

    // Not rebuilt since this mod wrote it: leave it alone.
    if (!m_LastWritten.empty()) {
        std::vector<ZEntityType**> s_Now;

        for (const RawElement& s_Element : s_Original)
            s_Now.push_back(s_Element.entity);

        if (s_Now == m_LastWritten) {
            // The same entities as then: the book written with them still describes the pool.
            m_Book = m_LastWrittenBook;
            return s_Untouched("it still holds the list this mod wrote at an earlier load (not rebuilt)");
        }
    }

    // The m_aVolumes beside the actors: a list as long as the pool may run
    // parallel to it (then each swapped slot's volume is logged).
    std::vector<uint64_t> s_VolumeIds; // per slot, when as long as the pool
    bool s_VolumesEmpty = false;       // read, and no volumes: nothing runs parallel to the pool
    {
        const PropertyLocation s_Volumes = LocateProperty(s_Pickers.front().owner, "m_aVolumes");
        struct {
            uintptr_t begin;
            uintptr_t end;
            uint64_t flags;
        } s_Array {};

        if (s_Volumes.status == PropertyLocation::Status::Ok && s_Volumes.isArray && s_Volumes.elementSize > 0 &&
            !ReadEngineBytes(s_Volumes.address, &s_Array, sizeof(s_Array))) {
            const auto s_Span = fr::ArrayElements(s_Volumes.address, s_Array.begin, s_Array.end, s_Array.flags,
                                                  s_Volumes.elementSize, kMaxPoolElements);
            const bool s_Parallel = s_Span && s_Span->count == s_Original.size() && s_Volumes.elementSize >= 8;
            s_VolumesEmpty = s_Span && s_Span->count == 0;
            LogTo(fr::LogTopic::Targets, "target pool: VOLUMES: {} m_aVolumes {} vs m_aActors {}: {}",
                  kTargetPickerClass,
                  s_Span ? fmt::format("{} elements", s_Span->count) : std::string("implausible array"),
                  s_Original.size(),
                  s_Parallel ? "EQUAL LENGTH, may be paired by index (each swap logs its slot's volume)"
                             : "different lengths, not paired by index");

            for (size_t i = 0; s_Parallel && i < s_Span->count; ++i) {
                ZEntityType** s_Volume = nullptr;
                uint64_t s_Id = 0;
                std::string s_VolumeClass;

                if (!ReadEngineBytes(s_Span->begin + i * s_Volumes.elementSize, &s_Volume, sizeof(s_Volume)) &&
                    s_Volume)
                    ReadEntityClassName(s_Volume, s_VolumeClass, &s_Id);

                s_VolumeIds.push_back(s_Id);
            }
        }
        else {
            LogTo(fr::LogTopic::Targets, "target pool: VOLUMES: {} m_aVolumes not read (m_aActors {} elements)",
                  kTargetPickerClass, s_Original.size());
        }
    }

    // Every TArray header holding the pool (each picker's, the helper's): a
    // trim shortens each one (its end only: no allocation, the storage stays).
    std::vector<uintptr_t> s_Headers;

    for (const RawPool& s_Pool : s_Pickers)
        s_Headers.push_back(s_Pool.property);

    if (s_Helper)
        s_Headers.push_back(s_Helper->property);

    std::sort(s_Headers.begin(), s_Headers.end());
    s_Headers.erase(std::unique(s_Headers.begin(), s_Headers.end()), s_Headers.end());

    // Why the pool cannot be shortened, or empty when it can.
    std::string s_NoTrim;

    if (!s_VolumesEmpty)
        s_NoTrim = "the picker's m_aVolumes is not known to be empty";

    for (const uintptr_t s_Header : s_Headers) {
        if (!s_NoTrim.empty())
            break;

        if (const auto s_Why = HeaderProblem(s_Header, s_Storages, s_Original.size()))
            s_NoTrim = *s_Why;
    }

    // Every actor in the scene.
    const auto s_Start = std::chrono::steady_clock::now();
    std::vector<ActorInfo> s_Actors;
    std::map<ZEntityType**, size_t> s_ByEntity;
    std::string s_Class;
    size_t s_InterfaceFaults = 0;

    // Without swaps no candidate is needed: no walk (the pool's own actors are read below).
    const WalkStats s_Walk = !p_Swaps ? WalkStats {} : VisitAllEntities(s_Bricks, [&](const VisitedEntity& p_Visit) {
        void* s_Actor = nullptr;

        if (SafeInterface(p_Visit.entity, s_ActorType, &s_Actor)) {
            ++s_InterfaceFaults;
            return false;
        }

        if (!s_Actor)
            return false;

        uint64_t s_Id = 0;
        ReadEntityClassName(p_Visit.entity, s_Class, &s_Id);
        s_ByEntity.emplace(p_Visit.entity, s_Actors.size());
        s_Actors.push_back(ReadActorInfo(p_Visit.entity, static_cast<const ZActor*>(s_Actor), s_Id, p_Visit.brickRid));
        return true;
    });
    const double s_Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count();

    LogTo(fr::LogTopic::Targets,
          "target pool: actor walk: {} bricks, {} entities, {} faults{}, {} interface faults, {:.1f} ms: {} actors",
          s_Bricks.size(), s_Walk.visited, s_Walk.faults, s_Walk.capped ? " (capped)" : "", s_InterfaceFaults, s_Ms,
          s_Actors.size());

    if (s_Walk.capped)
        return s_Untouched("the actor walk stopped at its cap, so the candidates depend on where it stopped");

    // The pool as the planner sees it. Each element's interface must be the actor's ZActor.
    std::vector<fr::PoolEntry> s_Entries;
    std::vector<ActorInfo> s_PoolInfo;

    for (size_t i = 0; i < s_Original.size(); ++i) {
        const RawElement& s_Element = s_Original[i];
        fr::PoolEntry s_Entry;
        ActorInfo s_Info;
        s_Info.entity = s_Element.entity;

        if (s_Element.entity) {
            void* s_Actor = nullptr;

            if (SafeInterface(s_Element.entity, s_ActorType, &s_Actor) || s_Actor != s_Element.actor)
                return s_Untouched(fmt::format("element {}'s interface is not its entity's ZActor", i));

            if (const auto s_It = s_ByEntity.find(s_Element.entity); s_It != s_ByEntity.end()) {
                s_Info = s_Actors[s_It->second];
            }
            else {
                uint64_t s_Id = 0;
                ReadEntityClassName(s_Element.entity, s_Class, &s_Id);
                s_Info = ReadActorInfo(s_Element.entity, static_cast<const ZActor*>(s_Actor), s_Id, 0);
            }

            s_Entry.handle = reinterpret_cast<uint64_t>(s_Element.entity);
            s_Entry.replaceable = s_Element.actor != nullptr && s_Info.bits.has_value();
            s_Entry.kind = KindOf(s_Info);
            s_Entry.repo = s_Info.repo;
            s_Entry.brickRid = s_Info.brickRid;

            if (s_Info.bits)
                s_Entry.startEnabled = s_Info.bits->startEnabled;
        }

        s_Entries.push_back(s_Entry);
        s_PoolInfo.push_back(std::move(s_Info));
    }

    std::vector<fr::TargetCandidate> s_Candidates;

    for (const ActorInfo& s_Info : s_Actors) {
        fr::TargetCandidate s_Candidate;
        s_Candidate.handle = reinterpret_cast<uint64_t>(s_Info.entity);
        s_Candidate.brickRid = s_Info.brickRid;
        s_Candidate.entityId = s_Info.id;
        s_Candidate.repo = s_Info.repo;
        s_Candidate.kind = KindOf(s_Info);

        if (s_Info.bits) {
            s_Candidate.startEnabled = s_Info.bits->startEnabled;
            s_Candidate.crowd = s_Info.bits->crowd;
        }

        // A role the name tells; an unreadable name may hide one.
        if (!s_Info.name)
            s_Candidate.role = "name unreadable";
        else if (const auto s_Role = fr::RoleFromActorName(*s_Info.name))
            s_Candidate.role = std::string(*s_Role);

        s_Candidates.push_back(std::move(s_Candidate));
    }

    // Excluded and stationary entries: swapped first (beyond the share if need
    // be), only by walkers and guards (about 1 swap in 10 takes a stationary
    // guard, the rest walkers: kStanderSwapPercent). The excluded ones nothing
    // replaces are dropped, however short the pool gets (never an actor twice:
    // a duplicate breaks the target count); the stationary ones nothing
    // replaces stay.
    const fr::TargetPoolPlan s_Plan = fr::PlanTargetSwaps(
        p_Seed.seed, s_Scene, s_Entries, s_Candidates, s_Share, s_BrickRid, s_Walkers ? &s_Walkers->all : nullptr,
        s_AnyGuard, &s_Excluded, s_NoTrim.empty(), &s_ListedMovers, s_Walkers ? &s_Walkers->good : nullptr);

    // The pool as read, every entry vanilla (what the target watch names until the write below marks its swaps).
    m_Book.Begin(s_BrickRid);

    for (size_t i = 0; i < s_PoolInfo.size(); ++i) {
        if (s_PoolInfo[i].entity)
            m_Book.Set(reinterpret_cast<uint64_t>(s_PoolInfo[i].entity),
                       fr::PoolOrigin {i, s_PoolInfo[i].brickRid, false, {}, {}, {}});
    }

    // NPCs a loaded map variant shuts in (fr::SealedActors: the Garden Show's
    // closed mansion), by variant: named, as they are the reason most often.
    {
        std::map<std::string_view, std::vector<fr::SealedActor>> s_Sealed;

        for (const fr::SealedActor& s_Row : fr::LoadedSealedActors(s_LoadedRids)) {
            if (!s_Full || s_Row.option != s_Full->option)
                s_Sealed[s_Row.option].push_back(s_Row);
        }

        for (const auto& [s_Option, s_Rows] : s_Sealed) {
            std::string s_Names;
            std::string s_InPool;
            size_t s_PoolCount = 0;

            for (const fr::SealedActor& s_Row : s_Rows) {
                s_Names += fmt::format("{}{}", s_Names.empty() ? "" : ", ", s_Row.name);
                const auto s_Guid = fr::ParseGuid(s_Row.repo);
                const bool s_InThePool =
                    s_Guid && std::any_of(s_Entries.begin(), s_Entries.end(), [&](const fr::PoolEntry& p_Entry) {
                        return p_Entry.repo && *p_Entry.repo == *s_Guid;
                    });

                if (s_InThePool) {
                    ++s_PoolCount;
                    s_InPool += fmt::format("{}{}", s_InPool.empty() ? "" : ", ", s_Row.name);
                }
            }

            LogTo(fr::LogTopic::Targets,
                  "target pool: map variant {} closes off part of the map: {} NPCs stand or walk "
                  "where 47 cannot go, so they are never targets here ({}); {} of them in the pool{}{}",
                  s_Option, s_Rows.size(), s_Names, s_PoolCount, s_PoolCount ? ": " : "", s_InPool);
        }
    }

    // The main story mission's targets here, named.
    if (const std::vector<fr::StoryTarget> s_Story = fr::SceneStoryTargets(s_Scene); !s_Story.empty()) {
        std::string s_Names;
        std::string s_InPool;

        for (const fr::StoryTarget& s_Row : s_Story) {
            s_Names += fmt::format("{}{}", s_Names.empty() ? "" : ", ", s_Row.name);
            const auto s_Guid = fr::ParseGuid(s_Row.repo);

            if (s_Guid && std::any_of(s_Entries.begin(), s_Entries.end(), [&](const fr::PoolEntry& p_Entry) {
                    return p_Entry.repo && *p_Entry.repo == *s_Guid;
                }))
                s_InPool += fmt::format("{}{}", s_InPool.empty() ? "" : ", ", s_Row.name);
        }

        LogTo(fr::LogTopic::Targets,
              "target pool: {}: the main story mission's targets are never targets here ({}); "
              "in the pool: {}",
              s_Scene, s_Names, s_InPool.empty() ? std::string("none") : s_InPool);
    }

    if (!s_Excluded.empty()) {
        std::string s_Ids;

        for (const fr::Guid& s_Repo : s_Excluded)
            s_Ids += fmt::format("{}{}", s_Ids.empty() ? "" : ", ", fr::FormatGuid(s_Repo));

        // The main story's targets, and a loaded map variant's or the full variant's.
        LogTo(fr::LogTopic::Targets,
              "target pool: {}: {} actors are never targets here (main story targets, map variant "
              "exclusions: {}); {} in the pool: {} replaced, {} dropped, {} left in",
              s_Full ? s_FullName : s_Scene, s_Excluded.size(), s_Ids, s_Plan.excludedInPool, s_Plan.excludedReplaced,
              s_Plan.excludedDropped, s_Plan.excludedKept);

        // Only when the pool cannot be shortened: nothing else leaves one in.
        if (s_Plan.excludedKept > 0)
            LogError("target pool: {}: {} actors who can never be targets here stay in the pool: nothing could "
                     "replace them and the pool could not be shortened ({}); they may still be picked",
                     s_Scene, s_Plan.excludedKept, s_NoTrim);
    }

    // Where the pool's actors live (at Whittleton, the start-disabled ones are in the mission brick).
    {
        std::map<std::pair<uint64_t, bool>, size_t> s_Where; // (brick, start enabled) -> count

        for (const fr::PoolEntry& s_Entry : s_Entries) {
            if (s_Entry.handle)
                ++s_Where[{s_Entry.brickRid, s_Entry.startEnabled.value_or(false)}];
        }

        std::string s_Text;

        for (const auto& [s_Key, s_Count] : s_Where)
            s_Text += fmt::format("{}{} {} in {}", s_Text.empty() ? "" : ", ", s_Count,
                                  s_Key.second ? "start enabled" : "start disabled or unread",
                                  BrickText(s_Key.first, s_BrickRid));

        std::string s_Sources;

        for (const uint64_t s_Brick : s_Plan.sourceBricks)
            s_Sources += fmt::format("{}{:016X}", s_Sources.empty() ? "" : ", ", s_Brick);

        LogTo(fr::LogTopic::Targets,
              "target pool: pool actors by brick: {}; candidate bricks (start-enabled pool actors, not the mission "
              "brick): {}",
              s_Text.empty() ? std::string("none") : s_Text, s_Sources.empty() ? std::string("none") : s_Sources);

        // The mover table's reach beyond those bricks (not the mission brick): its walkers (good walkers and
        // others), guards or civilians, and, with target_pool_any_guard, the guards it lists as stoppers, who stand.
        const size_t s_AddedStanders = s_Plan.addedByTable - s_Plan.addedWalkers;
        std::string s_MoverBricks;

        for (const uint64_t s_Brick : s_Plan.moverBricks)
            s_MoverBricks += fmt::format("{}{:016X}", s_MoverBricks.empty() ? "" : ", ", s_Brick);

        LogTo(fr::LogTopic::Targets,
              "target pool: mover table beyond the candidate bricks: {} added: {} walkers, {} standing guards, from {} "
              "more bricks{}{}",
              s_Plan.addedByTable, s_Plan.addedWalkers, s_AddedStanders, s_Plan.moverBricks.size(),
              s_MoverBricks.empty() ? "" : ": ", s_MoverBricks);
    }

    // No candidate then; the people who can never be targets here are still taken out.
    if (s_Plan.sourceBricks.empty() && s_Plan.moverBricks.empty() && s_Plan.drops.empty())
        return s_Untouched("no brick other than the mission brick supplies a start-enabled pool actor or an eligible "
                           "walker or listed guard");

    std::string s_Rejected;

    for (const auto& [s_Reject, s_Count] : s_Plan.rejected)
        s_Rejected +=
            fmt::format("{}{} {}", s_Rejected.empty() ? "" : ", ", fr::CandidateRejectName(s_Reject), s_Count);

    std::map<int32_t, size_t> s_EligibleKinds;

    for (size_t i = 0; i < s_Candidates.size(); ++i) {
        if (s_Plan.verdicts[i] == fr::CandidateReject::None)
            ++s_EligibleKinds[s_Candidates[i].kind];
    }

    std::string s_Kinds;

    for (const auto& [s_Kind, s_Count] : s_EligibleKinds)
        s_Kinds += fmt::format("{}{} {}", s_Kinds.empty() ? "" : ", ", KindText(s_Kind), s_Count);

    const char* s_Reach = m_AnyGuard
                              ? "walkers (good walkers, then others), any guard of the pool's bricks, guards the "
                                "table lists in other bricks"
                              : "walkers only (target_pool_any_guard off)";
    // Without a mover table no walker is known: every eligible actor is equally likely.
    const size_t s_Standers = s_Plan.eligible - s_Plan.eligibleWalkers;
    const char* s_Mix = s_Plan.eligible == 0          ? "no one to draw"
                        : s_Plan.eligibleWalkers == 0 ? "stationary guards only"
                        : s_Standers == 0             ? "walkers only"
                                                      : nullptr;
    const std::string s_Walking =
        fmt::format("{} walkers ({} good walkers first, then {} others), {} stationary guards", s_Plan.eligibleWalkers,
                    s_Plan.eligibleGood, s_Plan.eligibleWalkers - s_Plan.eligibleGood, s_Standers);
    const std::string s_Draw =
        !s_Plan.moverTable ? std::string("walkers unknown, uniform draw")
        : s_Mix            ? fmt::format("{}; {}", s_Walking, s_Mix)
                : fmt::format("{}; {}% of swaps take a stationary guard", s_Walking, fr::kStanderSwapPercent);
    LogTo(fr::LogTopic::Targets,
          "target pool: {} entries, {} replaceable, {} wanted; {} actors: {} eligible ({}; {}; {}), rejected: {}",
          s_Entries.size(), s_Plan.replaceable, s_Plan.wanted, s_Actors.size(), s_Plan.eligible,
          s_Kinds.empty() ? std::string("none") : s_Kinds, s_Draw, s_Reach,
          s_Rejected.empty() ? std::string("none") : s_Rejected);

    // The plan in one line.
    LogTo(fr::LogTopic::Targets,
          "target pool: plan: share {:.3f} of {} replaceable entries -> wanted {}; swaps: {} from walkers and guards, "
          "{} of them beyond the share; {} excluded entries dropped (pool {} -> {})",
          s_Share, s_Plan.replaceable, s_Plan.wanted, s_Plan.swaps.size(), s_Plan.filled, s_Plan.excludedDropped,
          s_Entries.size(), s_Plan.length);

    // Dropped all the same: an excluded target could never be finished.
    if (!s_Plan.drops.empty() && s_Plan.length < fr::kMinTargetPoolLength)
        LogError("target pool: {}: dropping {} actors who can never be targets here leaves {} entries, fewer than "
                 "the {} targets the picker may draw; dropped all the same",
                 s_Scene, s_Plan.drops.size(), s_Plan.length, fr::kMinTargetPoolLength);

    // Variety: with few eligible actors per wanted slot, every campaign gets nearly the same actors.
    if (p_Swaps && s_Plan.eligible < 2 * s_Plan.wanted)
        LogTo(fr::LogTopic::Targets,
              "target pool: VARIETY WARNING: {} eligible actors for {} wanted entries (fewer than 2 each), so "
              "most campaigns get the same actors",
              s_Plan.eligible, s_Plan.wanted);

    if (!p_Swaps) {
        // Only the ones who can never be targets here are taken out (the "target pool drop:" lines).
    }
    else if (!s_Walkers) {
        LogTo(fr::LogTopic::Targets,
              "target pool: stationary NPCs: not known without a mover table; none replaced first");
    }
    else {
        LogTo(fr::LogTopic::Targets,
              "target pool: stationary NPCs (civilians the mover table does not list as walkers{}): {} in the "
              "pool; {} replaced "
              "(swapped first), {} left as they are (no walker or guard left for them; never dropped)",
              m_AnyGuard ? "" : ", guards too", s_Plan.stationaryInPool, s_Plan.stationaryReplaced,
              s_Plan.stationaryKept);
    }

    const bool s_Trimmed = !s_Plan.drops.empty();

    if (s_Plan.wanted == 0 && s_Plan.swaps.empty() && !s_Trimmed)
        return s_Untouched(
            !p_Swaps ? (s_Plan.excludedKept > 0 ? fmt::format("the pool could not be shortened ({})", s_NoTrim)
                                                : std::string("no one in it is ruled out"))
                     : fmt::format("the share of {} replaceable entries wants no swaps", s_Plan.replaceable));

    if (s_Plan.capped)
        LogTo(fr::LogTopic::Targets, "target pool: capped by eligible actors: wanted {}, swapped {}", s_Plan.wanted,
              s_Plan.swaps.size());

    if (s_Plan.swaps.empty() && !s_Trimmed)
        return s_Untouched("nothing to swap");

    // The pool as written: the swaps, then the trim's moves, plan.length long.
    const std::vector<RawElement> s_Final = fr::ApplyTargetSwaps(s_Original, s_Plan, [&](size_t p_Candidate) {
        const ActorInfo& s_New = s_Actors[p_Candidate];
        return RawElement {s_New.entity, const_cast<ZActor*>(s_New.actor)};
    });

    // Write every storage, checking each element still holds the original;
    // any mismatch or fault restores what was written.
    struct Written {
        uintptr_t address;
        RawElement original;
    };

    std::vector<Written> s_Written;
    std::string s_Failure;

    for (const uintptr_t s_Storage : s_Storages) {
        for (size_t i = 0; i < s_Final.size(); ++i) {
            if (s_Final[i] == s_Original[i])
                continue;

            const uintptr_t s_Address = s_Storage + i * kElementSize;
            RawElement s_Now;

            if (const uint32_t s_Code = ReadEngineBytes(s_Address, &s_Now, kElementSize)) {
                s_Failure = fmt::format("reading 0x{:X} {}", s_Address, FaultText(s_Code));
                break;
            }

            if (s_Now != s_Original[i]) {
                s_Failure = fmt::format("element {} at 0x{:X} changed since it was read", i, s_Address);
                break;
            }

            if (const DWORD s_Code = WriteEngineBytes(s_Address, &s_Final[i], kElementSize)) {
                s_Failure = fmt::format("writing 0x{:X} {}", s_Address, FaultText(s_Code));
                break;
            }

            s_Written.push_back({s_Address, s_Now});
        }

        if (!s_Failure.empty())
            break;
    }

    // The trim: each header's end moves down (the elements past it stay as they were).
    struct WrittenEnd {
        uintptr_t address;
        uintptr_t original;
    };

    std::vector<WrittenEnd> s_WrittenEnds;

    for (const uintptr_t s_Header : s_Headers) {
        if (!s_Trimmed || !s_Failure.empty())
            break;

        if (const auto s_Why = HeaderProblem(s_Header, s_Storages, s_Original.size())) {
            s_Failure = fmt::format("header 0x{:X}: {}", s_Header, *s_Why);
            break;
        }

        // Read just now by HeaderProblem: begin, then end.
        uintptr_t s_Ends[2] {};

        if (const uint32_t s_Code = ReadEngineBytes(s_Header, s_Ends, sizeof(s_Ends))) {
            s_Failure = fmt::format("reading header 0x{:X} {}", s_Header, FaultText(s_Code));
            break;
        }

        const uintptr_t s_End = s_Ends[1];
        const uintptr_t s_NewEnd = s_Ends[0] + s_Plan.length * kElementSize;

        if (const DWORD s_Code = WriteEngineBytes(s_Header + 8, &s_NewEnd, sizeof(s_NewEnd))) {
            s_Failure = fmt::format("writing the end of header 0x{:X} {}", s_Header, FaultText(s_Code));
            break;
        }

        s_WrittenEnds.push_back({s_Header + 8, s_End});
    }

    // Undoes every write (elements and header ends): how many of them.
    const auto s_Restore = [&] {
        size_t s_Restored = 0;

        for (auto s_It = s_WrittenEnds.rbegin(); s_It != s_WrittenEnds.rend(); ++s_It)
            s_Restored += WriteEngineBytes(s_It->address, &s_It->original, sizeof(s_It->original)) ? 0 : 1;

        for (auto s_It = s_Written.rbegin(); s_It != s_Written.rend(); ++s_It)
            s_Restored += WriteEngineBytes(s_It->address, &s_It->original, kElementSize) ? 0 : 1;

        return s_Restored;
    };

    if (!s_Failure.empty()) {
        const size_t s_Restored = s_Restore();
        return s_Untouched(fmt::format("{}; {} of {} writes restored", s_Failure, s_Restored,
                                       s_Written.size() + s_WrittenEnds.size()));
    }

    // Read back.
    std::vector<ZEntityType**> s_Expected;

    for (const RawElement& s_Element : s_Final)
        s_Expected.push_back(s_Element.entity);

    size_t s_Mismatches = 0;
    std::vector<ZEntityType**> s_ReadBack;

    for (const RawPool& s_Pool : s_Pickers)
        s_ReadBack.push_back(s_Pool.owner);

    if (s_Helper)
        s_ReadBack.push_back(s_Helper->owner);

    for (ZEntityType** const s_Owner : s_ReadBack) {
        const RawPool s_After = ReadPool(s_Owner);

        if (!s_After.why.empty() || s_After.items.size() != s_Expected.size()) {
            ++s_Mismatches;
            continue;
        }

        for (size_t i = 0; i < s_Expected.size(); ++i)
            s_Mismatches += s_After.items[i].entity != s_Expected[i] ? 1 : 0;
    }

    if (s_Mismatches > 0) {
        const size_t s_Restored = s_Restore();
        return s_Untouched(fmt::format("read back found {} mismatches; {} of {} writes restored", s_Mismatches,
                                       s_Restored, s_Written.size() + s_WrittenEnds.size()));
    }

    m_LastWritten = s_Expected;

    // The pool as written, for the target watch: the replaced and dropped entries leave, the swapped-in ones come
    // with where they came from; the trim's moves change slots.
    for (const fr::TargetSwap& s_Swap : s_Plan.swaps)
        m_Book.Remove(reinterpret_cast<uint64_t>(s_PoolInfo[s_Swap.slot].entity));

    for (const size_t s_Slot : s_Plan.drops)
        m_Book.Remove(reinterpret_cast<uint64_t>(s_PoolInfo[s_Slot].entity));

    for (const fr::TargetSwap& s_Swap : s_Plan.swaps) {
        const auto& s_NewRepo = s_Candidates[s_Swap.candidate].repo;
        std::string s_Why;
        std::string s_Reason; // for the target watch: why that slot
        std::string s_Source; // for the target watch: what took it

        if (s_PoolInfo[s_Swap.slot].repo && s_Excluded.contains(*s_PoolInfo[s_Swap.slot].repo))
            s_Reason = "an actor who can never be a target here";
        else if (fr::IsStationaryEntry(s_Entries[s_Swap.slot], s_BrickRid, s_Walkers ? &s_Walkers->all : nullptr,
                                       s_AnyGuard))
            s_Reason = "a stationary NPC";

        if (!s_Reason.empty())
            s_Why = "; replacing " + s_Reason;

        if (s_Swap.fill)
            s_Why += " (beyond the share)";

        // Walker or stander as the draw had it (the walkers: good walkers and others), by its tier: "table good
        // walker", "table walker", "table stopper: stands", "stands" (not listed).
        std::optional<fr::MoverTier> s_Tier;

        if (s_MoverTiers && s_NewRepo) {
            if (const auto s_It = s_MoverTiers->find(*s_NewRepo); s_It != s_MoverTiers->end())
                s_Tier = s_It->second;
        }

        const bool s_Walker = s_Walkers && s_NewRepo && s_Walkers->all.contains(*s_NewRepo);
        const char* s_Kind = KindOf(s_Actors[s_Swap.candidate]) == fr::kGuardActorKind ? "guard" : "eligible actor";
        const char* s_Tag = fr::TargetPoolTierTag(s_Tier);

        if (!s_Walkers)
            s_Source = s_Kind;
        else if (s_Walker)
            s_Source = s_Tag;
        else
            s_Source = fmt::format("{}, {}", s_Kind, s_Tag);

        if (s_Walkers)
            s_Why += fmt::format("; {}", s_Tag);

        if (s_Swap.fill)
            s_Source += ", beyond the share";

        m_Book.Set(reinterpret_cast<uint64_t>(s_Actors[s_Swap.candidate].entity),
                   fr::PoolOrigin {s_Swap.slot, s_Actors[s_Swap.candidate].brickRid, true, s_Source,
                                   ActorLine(s_PoolInfo[s_Swap.slot]), s_Reason});

        LogTo(fr::LogTopic::Targets, "target pool swap: [{}] {} ({}) -> {} ({}){}{}", s_Swap.slot,
              ActorLine(s_PoolInfo[s_Swap.slot]), PlaceText(s_PoolInfo[s_Swap.slot], s_BrickRid),
              ActorLine(s_Actors[s_Swap.candidate]), PlaceText(s_Actors[s_Swap.candidate], s_BrickRid), s_Why,
              s_Swap.slot < s_VolumeIds.size()
                  ? fmt::format("; volume [{}] {}", s_Swap.slot, IdText(s_VolumeIds[s_Swap.slot]))
                  : std::string());
    }

    // Each actor's slot in the pool as written (the trim moves kept entries from the tail).
    for (size_t i = 0; i < s_Final.size(); ++i) {
        const uint64_t s_Handle = reinterpret_cast<uint64_t>(s_Final[i].entity);

        if (const fr::PoolOrigin* s_Origin = m_Book.Find(s_Handle); s_Origin && s_Origin->slot != i) {
            fr::PoolOrigin s_Moved = *s_Origin;
            s_Moved.slot = i;
            m_Book.Set(s_Handle, std::move(s_Moved));
        }
    }

    m_LastWrittenBook = m_Book;

    // Each dropped entry, and the kept one moved into its slot.
    for (const size_t s_Slot : s_Plan.drops) {
        const auto s_Move = std::find_if(s_Plan.moves.begin(), s_Plan.moves.end(),
                                         [&](const fr::PoolMove& p_Move) { return p_Move.to == s_Slot; });
        std::string s_Then = "past the new end";

        if (s_Move != s_Plan.moves.end()) {
            const auto s_Swap = std::find_if(s_Plan.swaps.begin(), s_Plan.swaps.end(),
                                             [&](const fr::TargetSwap& p_Swap) { return p_Swap.slot == s_Move->from; });
            s_Then = fmt::format(
                "[{}] {} moves into its place", s_Move->from,
                ActorLine(s_Swap != s_Plan.swaps.end() ? s_Actors[s_Swap->candidate] : s_PoolInfo[s_Move->from]));
        }

        LogTo(fr::LogTopic::Targets, "target pool drop: [{}] {} (never a target here, nothing left to replace it); {}",
              s_Slot, ActorLine(s_PoolInfo[s_Slot]), s_Then);
    }

    LogTo(fr::LogTopic::Targets,
          "target pool: swapped {} of {} entries ({} beyond the share) in {} storage(s); {}; read back ok ({} lists)",
          s_Plan.swaps.size(), s_Entries.size(), s_Plan.filled, s_Storages.size(),
          s_Trimmed ? fmt::format("{} entries dropped, size {} -> {} ({} header(s) shortened)", s_Plan.drops.size(),
                                  s_Entries.size(), s_Plan.length, s_WrittenEnds.size())
                    : fmt::format("size unchanged at {}", s_Entries.size()),
          s_ReadBack.size());
    return true;
}
