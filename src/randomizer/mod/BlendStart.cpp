// Blend starts, the blend start probe and the spawn probe (see BlendStart.h).
// Every raw engine step follows the guard pattern in Guard.h.

#include "BlendStart.h"
#include "EventText.h"

#include "Collections.h"     // fr::EntityRefSize
#include "../core/Loadout.h" // HeroStateBit, kHgsInSequence, kHgsMvDisguiseSafeZone
#include "JsonScan.h"        // fr::JsonEventName, fr::JsonScalarsWithKeyContaining
#include "Scene.h"           // fr::ToLower, fr::IsFreelancerMission
#include "TemplateBlueprint.h"
#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "Guard.h"
#include "HeroStart.h" // ReadRequestedEntrance, ReadSpawnEntrance, WriteSpawnEntrance
#include "LogTopics.h"
#include "ModLog.h"
#include "PinIds.h"
#include "RandomizerPinIds.h"
#include "SceneOf.h"
#include "SpatialProps.h"
#include "Variants.h" // AppliedVariant

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <memory>
#include <set>
#include <span>

namespace {

constexpr std::string_view kTag = "blend start";

constexpr const char* kSpawnClass = "ZHeroSpawn";
constexpr const char* kBypassClass = "ZHeroSpawnBypass";
constexpr const char* kOrientationClass = "ZOrientationEntity";
constexpr const char* kSafeZoneClass = "ZHM5DisguiseSafeZoneEntity";
constexpr const char* kSequenceDirectorClass = "ZSequenceDirectorEntity";

// A herospawn template instance has about eight entities, a director template about seventy.
constexpr int64_t kMaxSpawnMates = 32;
constexpr int64_t kMaxDirectorMates = 160;
// A setpiece template instance with its nested helpers.
constexpr size_t kSetpieceTreeCap = 20'000;
// Pin lines per load.
constexpr uint32_t kMaxPinLines = 40;
// Parent links followed up from the setpiece.
constexpr int kMaxParentSteps = 16;

std::string PointText(const fr::StartPoint& p_Point) {
    return fmt::format("({:.2f}, {:.2f}, {:.2f})", p_Point.x, p_Point.y, p_Point.z);
}

std::string PointText(const std::optional<fr::StartPoint>& p_Point) {
    return p_Point ? PointText(*p_Point) : std::string("(unread)");
}

fr::StartPoint PointOf(const fr::SpatialTransform& p_Transform) {
    return {p_Transform.at[0], p_Transform.at[1], p_Transform.at[2]};
}

std::string EntranceText(const std::optional<fr::Guid>& p_Id) {
    return p_Id ? fr::FormatGuid(*p_Id) : std::string("<unreadable>");
}

// The entity's authored name in its owner's template (or brick), else its class; with its id.
std::string NameOf(ZEntityType** p_Entity, uint64_t* p_Id = nullptr) {
    if (!p_Entity)
        return "<none>";

    std::string s_Class;
    uint64_t s_Id = 0;

    if (const uint32_t s_Code = ReadEntityClassName(p_Entity, s_Class, &s_Id))
        return FaultText(s_Code);

    if (p_Id)
        *p_Id = s_Id;

    std::string s_Why;
    const std::optional<OwnedSubEntity> s_Owned = s_Id ? ReadOwnedSubEntity(p_Entity, s_Id, &s_Why) : std::nullopt;
    const std::string s_Name = s_Owned && !s_Owned->name.empty() ? s_Owned->name : std::string();
    return s_Name.empty() ? EntityIdText(s_Id, s_Class)
                          : fmt::format("{} {} ({})", s_Name, IdText(s_Id), s_Class.empty() ? "?" : s_Class);
}

bool LooksLikeSetpiece(std::string_view p_Name) {
    const std::string s_Lower = fr::ToLower(p_Name);
    return s_Lower.find("setpiece") != std::string::npos || s_Lower.find("hips") != std::string::npos;
}

// Sub-entity p_Skip's mates in its factory whose class is p_Class (the first), or null.
ZEntityType** MateOfClass(ZEntityBlueprintFactoryBase* p_Factory, ZEntityType** p_Owner, int p_Skip,
                          const char* p_Class, int64_t p_Max) {
    int64_t s_Count = 0;

    if (!p_Factory || !p_Owner || ReadSubEntityCount(p_Factory, &s_Count) || s_Count > p_Max)
        return nullptr;

    for (int i = 0; i < static_cast<int>(s_Count); ++i) {
        ZEntityType** s_Mate = nullptr;
        ZEntityBlueprintFactoryBase* s_MateFactory = nullptr;
        EntityClassCheck s_Check {};

        if (i == p_Skip || ReadSubEntityAt(p_Factory, p_Owner, i, &s_Mate, &s_MateFactory) || !s_Mate)
            continue;

        if (!CheckEntityClass(s_Mate, p_Class, &s_Check) && s_Check.matches)
            return s_Mate;
    }

    return nullptr;
}

// An entity's world position (a stale cached transform refreshed), or empty when unread.
std::optional<fr::StartPoint> ReadSpawnPoint(ZEntityType** p_Entity) {
    const std::optional<fr::SpatialTransform> s_Transform = ReadSpatial(p_Entity);

    if (!s_Transform || !fr::IsSpawnPointRead(PointOf(*s_Transform)))
        return std::nullopt;

    return PointOf(*s_Transform);
}

// A ValueBool's m_bValue read raw: "true", "false", or why not.
std::string BoolValueText(ZEntityType** p_Entity) {
    const PropertyLocation s_Location = LocateProperty(p_Entity, "m_bValue");

    switch (s_Location.status) {
        case PropertyLocation::Status::Ok: break;
        case PropertyLocation::Status::Missing: return "unreadable: no m_bValue";
        case PropertyLocation::Status::HasGetter: return "unreadable: m_bValue has a getter";
        case PropertyLocation::Status::Fault: return "unreadable: " + FaultText(s_Location.faultCode);
    }

    if (s_Location.typeSize != 1)
        return fmt::format("unreadable: m_bValue is {} bytes", s_Location.typeSize);

    uint8_t s_Byte = 0;

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, &s_Byte, 1))
        return "unreadable: " + FaultText(s_Code);

    return s_Byte ? "true" : "false";
}

// A bypass's m_rSpawner as it was before UnhookBypass cleared it: the raw bytes, for the undo.
struct SavedBypass {
    uintptr_t address = 0;
    std::array<uint64_t, 2> raw {};
    size_t bytes = 0;
};

struct UnhookResult {
    bool written = false; // the write was attempted: the saved bytes restore it
    bool cleared = false; // and it reads back empty
};

// Clears a ZHeroSpawnBypass's m_rSpawner in place and reads it back. *p_Text says what it named before and after;
// *p_Saved gets the raw bytes it held, read before the write: when they cannot be read, nothing is written (a bypass
// that cannot be restored must not be cleared). The property is a TEntityRef<ZHeroSpawn> (16 bytes: the ZEntityRef,
// then the interface pointer) or a plain ZEntityRef (8): every byte is zeroed, which is exactly a default-constructed
// (empty) reference in the SDK's layout. SetProperty is not used: a ZVariant<TEntityRef<ZHeroSpawn>> needs the
// engine type registered under a name the SDK can only guess for a class it does not declare.
UnhookResult UnhookBypass(ZEntityType** p_Bypass, std::string* p_Text, SavedBypass* p_Saved) {
    const RefRead s_Before = ReadEntityRefProperty(p_Bypass, "m_rSpawner");
    const PropertyLocation s_Location = LocateProperty(p_Bypass, "m_rSpawner");
    const std::optional<size_t> s_Size = fr::EntityRefSize(s_Location.typeName);

    if (s_Location.status != PropertyLocation::Status::Ok || !s_Size || *s_Size != s_Location.typeSize) {
        *p_Text = fmt::format("m_rSpawner not located as an entity reference (status {}, {} bytes, type {})",
                              static_cast<int>(s_Location.status), s_Location.typeSize,
                              s_Location.typeName[0] ? s_Location.typeName : "?");
        return {};
    }

    std::array<uint64_t, 2> s_Raw {};
    const size_t s_Bytes = *s_Size;

    if (const uint32_t s_ReadCode = ReadEngineBytes(s_Location.address, s_Raw.data(), s_Bytes)) {
        *p_Text = fmt::format("m_rSpawner ({}, {} bytes) unread ({}): not cleared, as it could not be restored",
                              s_Location.typeName, s_Bytes, FaultText(s_ReadCode));
        return {};
    }

    p_Saved->address = s_Location.address;
    p_Saved->raw = s_Raw;
    p_Saved->bytes = s_Bytes;
    const std::string s_RawBefore = s_Bytes == 16 ? fmt::format("entity 0x{:X}, interface 0x{:X}", s_Raw[0], s_Raw[1])
                                                  : fmt::format("entity 0x{:X}", s_Raw[0]);

    constexpr std::array<uint64_t, 2> kEmpty {};
    const uint32_t s_Code = WriteEngineBytes(s_Location.address, kEmpty.data(), s_Bytes);
    std::array<uint64_t, 2> s_Back {~uint64_t {0}, ~uint64_t {0}};
    const uint32_t s_BackCode = ReadEngineBytes(s_Location.address, s_Back.data(), s_Bytes);
    const bool s_Zero = !s_BackCode && s_Back[0] == 0 && (s_Bytes == 8 || s_Back[1] == 0);
    const RefRead s_After = ReadEntityRefProperty(p_Bypass, "m_rSpawner");
    *p_Text = fmt::format("m_rSpawner ({}, {} bytes) before: {} ({}); {} bytes zeroed{}; read back: {} ({})",
                          s_Location.typeName, s_Bytes, s_Before.why.empty() ? NameOf(s_Before.entity) : s_Before.why,
                          s_RawBefore, s_Bytes, s_Code ? " but it FAULTED " + FaultText(s_Code) : "",
                          s_After.why.empty() ? NameOf(s_After.entity) : s_After.why,
                          s_BackCode ? "unread: " + FaultText(s_BackCode)
                          : s_Zero   ? std::string("all zero")
                                     : fmt::format("NOT zero: 0x{:X}, 0x{:X}", s_Back[0], s_Back[1]));
    return {true, !s_Code && s_Zero && s_After.why.empty() && !s_After.entity};
}

// Writes the saved bytes back and reads them back; false (*p_Why says why) when they did not take.
bool RestoreBypass(const SavedBypass& p_Saved, std::string* p_Why) {
    if (const uint32_t s_Code = WriteEngineBytes(p_Saved.address, p_Saved.raw.data(), p_Saved.bytes)) {
        *p_Why = "the write FAULTED " + FaultText(s_Code);
        return false;
    }

    std::array<uint64_t, 2> s_Back {};

    if (const uint32_t s_Code = ReadEngineBytes(p_Saved.address, s_Back.data(), p_Saved.bytes)) {
        *p_Why = "the read back FAULTED " + FaultText(s_Code);
        return false;
    }

    if (std::memcmp(s_Back.data(), p_Saved.raw.data(), p_Saved.bytes) != 0) {
        *p_Why = fmt::format("reads back 0x{:X}, 0x{:X}", s_Back[0], s_Back[1]);
        return false;
    }

    return true;
}

// Every write before the spawn, to undo (newest first) when a later step fails, and a scope guard: when the load is
// left any other way than Commit (a step returned, threw or faulted between the first write and arming), the
// destructor undoes what was written, so 47 starts at Freelancer's own start.
class PreSpawnWrites {
public:
    explicit PreSpawnWrites(std::string p_Tag, std::string_view p_Prefix = kTag)
        : m_Prefix(p_Prefix), m_Tag(std::move(p_Tag)) {}
    PreSpawnWrites(const PreSpawnWrites&) = delete;
    PreSpawnWrites& operator=(const PreSpawnWrites&) = delete;

    ~PreSpawnWrites() {
        if (m_Committed || m_Undone)
            return;

        try {
            const std::string s_Text = Undo();
            LogError("{}: {}: left before the spawn without arming; {}", m_Prefix, m_Tag, s_Text);
        }
        catch (...) {
        }
    }

    // Before each write: what it changes and how to put it back.
    void Bypass(const SavedBypass& p_Saved, std::string p_What) {
        m_Bypasses.push_back(p_Saved);
        m_Plan.Push({fr::BlendUndoKind::BypassBytes, m_Bypasses.size() - 1, std::move(p_What)});
    }

    void Transform(ZEntityType** p_Entity, const fr::SpatialTransform& p_Was, std::string p_What) {
        m_Transforms.emplace_back(p_Entity, p_Was);
        m_Plan.Push({fr::BlendUndoKind::Transform, m_Transforms.size() - 1, std::move(p_What)});
    }

    void Entrance(ZEntityType** p_Spawn, const fr::Guid& p_Was, std::string p_What) {
        m_Entrances.emplace_back(p_Spawn, p_Was);
        m_Plan.Push({fr::BlendUndoKind::Entrance, m_Entrances.size() - 1, std::move(p_What)});
    }

    // Armed: the writes stay.
    void Commit() { m_Committed = true; }

    // Restores every write, newest first (once): "nothing was written" or "<n> write(s) undone[, <k> NOT restored]".
    // A write that does not restore is logged with LogError, and the others still run.
    std::string Undo() {
        if (m_Undone)
            return "already undone";

        m_Undone = true;
        size_t s_Restored = 0;
        size_t s_NotRestored = 0;

        for (const fr::BlendUndoStep& s_Step : m_Plan.RestoreOrder()) {
            std::string s_Why;
            bool s_Ok = false;

            switch (s_Step.kind) {
                case fr::BlendUndoKind::BypassBytes: s_Ok = RestoreBypass(m_Bypasses[s_Step.slot], &s_Why); break;
                case fr::BlendUndoKind::Transform:
                    s_Ok = WriteSpatialTransform(m_Transforms[s_Step.slot].first, m_Transforms[s_Step.slot].second,
                                                 &s_Why);
                    break;
                case fr::BlendUndoKind::Entrance: {
                    std::string s_ReadWhy;
                    const fr::Guid& s_Was = m_Entrances[s_Step.slot].second;
                    s_Ok = WriteSpawnEntrance(m_Entrances[s_Step.slot].first, s_Was, s_Why, s_ReadWhy) == s_Was;

                    if (!s_ReadWhy.empty())
                        s_Why += "; " + s_ReadWhy;

                    break;
                }
            }

            if (s_Ok) {
                ++s_Restored;
                continue;
            }

            ++s_NotRestored;
            LogError("{}: {}: could not restore {} ({}); the start may be wrong", m_Prefix, m_Tag, s_Step.what, s_Why);
        }

        if (m_Plan.Empty())
            return "nothing was written";

        return fmt::format("{} write(s) undone{}", s_Restored,
                           s_NotRestored ? fmt::format(", {} NOT restored", s_NotRestored) : "");
    }

private:
    std::string m_Prefix; // of its log lines
    std::string m_Tag;    // for the log: the spot, the vanilla start or the probed spawn
    fr::BlendUndoPlan m_Plan;
    std::vector<SavedBypass> m_Bypasses;
    std::vector<std::pair<ZEntityType**, fr::SpatialTransform>> m_Transforms;
    std::vector<std::pair<ZEntityType**, fr::Guid>> m_Entrances;
    bool m_Committed = false;
    bool m_Undone = false;
};

// A ZHeroSpawn of the loaded bricks, for the swaps that move nothing (ArrangeVanilla, the spawn probe).
struct HeroSpawnFound {
    ZEntityType** entity = nullptr;
    ZEntityType** owner = nullptr; // the herospawn template instance's root; null without one
    ZEntityBlueprintFactoryBase* ownerFactory = nullptr;
    int index = -1;
    std::string name;
    uint64_t id = 0; // the instance's entity id in its brick
};

std::vector<HeroSpawnFound> FindHeroSpawns(const TArray<SBrickAllocationInfo>& p_Bricks, WalkStats* p_Walk) {
    std::vector<HeroSpawnFound> s_Spawns;
    *p_Walk = VisitAllEntities(p_Bricks, [&](const VisitedEntity& p_Visit) {
        EntityClassCheck s_Check {};

        if (CheckEntityClass(p_Visit.entity, kSpawnClass, &s_Check) || !s_Check.matches)
            return false;

        HeroSpawnFound s_Spawn;
        s_Spawn.entity = p_Visit.entity;
        s_Spawn.owner = p_Visit.parent;
        s_Spawn.ownerFactory = p_Visit.parentFactory;
        s_Spawn.index = p_Visit.index;
        s_Spawn.name = p_Visit.parent ? NameOf(p_Visit.parent, &s_Spawn.id) : std::string("HeroSpawn (no template)");
        s_Spawns.push_back(std::move(s_Spawn));
        return true;
    });
    return s_Spawns;
}

struct CarrierSwap {
    std::string failed; // why nothing changed (what was written is undone); empty: the carrier alone answers
    size_t writes = 0;
    std::string text; // each write, for the log
};

// Makes spawn p_Carrier the only one answering p_Requested (fr::PlanCarrierSwap over p_Entrances, each spawn's entrance
// as just read). Every write is read back; one that does not take undoes them all, and a throw undoes them through the
// guard. p_Prefix and p_Tag start the undo's log lines.
CarrierSwap SwapToCarrier(const std::vector<HeroSpawnFound>& p_Spawns,
                          const std::vector<std::optional<fr::Guid>>& p_Entrances, size_t p_Carrier,
                          const fr::Guid& p_Requested, std::string_view p_Prefix, const std::string& p_Tag) {
    CarrierSwap s_Swap;
    const std::vector<fr::EntranceWrite> s_Writes = fr::PlanCarrierSwap(p_Entrances, p_Carrier, p_Requested);

    if (!fr::OnlyCarrierAnswersAfter(p_Entrances, s_Writes, p_Carrier, p_Requested)) {
        s_Swap.failed = fmt::format(
            "the swap would leave {} spawn(s) answering the requested entrance, not {} alone; nothing was written",
            fr::AnsweringAfter(p_Entrances, s_Writes, p_Requested), p_Spawns[p_Carrier].name);
        return s_Swap;
    }

    PreSpawnWrites s_Undo(p_Tag, p_Prefix);

    for (const fr::EntranceWrite& s_Write : s_Writes) {
        const HeroSpawnFound& s_Swapped = p_Spawns[s_Write.spawn];
        const std::string s_Was = EntranceText(p_Entrances[s_Write.spawn]);
        s_Undo.Entrance(s_Swapped.entity, *p_Entrances[s_Write.spawn],
                        fmt::format("{}'s entrance {}", s_Swapped.name, s_Was));
        std::string s_How;
        std::string s_ReadWhy;
        const std::optional<fr::Guid> s_Back = WriteSpawnEntrance(s_Swapped.entity, s_Write.entrance, s_How, s_ReadWhy);

        if (s_Back != s_Write.entrance) {
            const std::string s_UndoText = s_Undo.Undo();
            s_Swap.failed = fmt::format("{} did not take entrance {} (written with {}; reads back {}{}); {}",
                                        s_Swapped.name, fr::FormatGuid(s_Write.entrance), s_How, EntranceText(s_Back),
                                        s_ReadWhy.empty() ? std::string() : ", " + s_ReadWhy, s_UndoText);
            return s_Swap;
        }

        ++s_Swap.writes;
        s_Swap.text +=
            fmt::format("{}{} now answers {} (was {}; written with {}, read back)", s_Swap.text.empty() ? "" : "; ",
                        s_Swapped.name, fr::FormatGuid(s_Write.entrance), s_Was, s_How);
    }

    s_Undo.Commit();
    return s_Swap;
}

// Even starting locations picked one of Freelancer's own starts (fr::DecideBlendStart's vanilla pick, a row of
// fr::VanillaStartsOf). The requested entrance itself: nothing is written. Otherwise the spawn that answers the
// picked entrance is made the only spawn answering the requested one (fr::PlanCarrierSwap: it takes the requested
// id, and every spawn that answered it takes the picked spawn's old id), as the map-variant start fix's sealed swap
// does (HeroStart.cpp:701-). It is not moved and its directors are not touched: a spawn's intro is wired to the spawn
// itself (herospawndirector template, docs/research/blend-starts/herospawndirector_tmpl.txt:247 HeroSpawnBypass
// OnSpawn -> ActiveSpawnPoint SetTrue, :205 Game Started Event -> ShouldUseThisSpawnPoint Poll, :240 PollTrue ->
// SequenceDirector Play), so its own intro, and the blend start a vanilla blend start's director or override
// sequence drives, play as on a load that requested it. Every write is read back; one that does not take undoes them
// all, and a throw undoes them through the guard.
// Why not the cleaner write of the requested entrance itself (ZContractsManager::m_contractContext.
// m_EnabledEntranceId, read raw at HeroStart.cpp:47-53; ZContract.h:21): the mod has never written it, nothing shows
// when the engine reads it to pick the spawn (only that a spawn's m_sRepositoryId written at eLoading_SceneAllocated
// still takes, so the match is made later), nor what else (the end screen, Freelancer's progression, the server's
// contract session) keeps its own copy; runtime-mechanism.md:95-100 rejected it for the same reasons. The swap is the
// path proven in game (existing-starts.md, Mechanics: logs/FreelancerRandomizer-20261118-173046.log, garden_show,
// 47 0.0 m from the re-pointed spawn on all three loads). Its cost: HeroSpawn_Location then names the picked spawn's
// own entrance, while the contract keeps the requested one (Q4). Returns the decision line's outcome.
// The carrier is the table's spawn, found by its instance id, when it answers the picked (first) or the requested
// entrance (fr::ChooseVanillaCarrier: ids are shared across scenario bricks); else the first spawn answering the picked
// entrance. On a map variant's load (p_Option: the loaded variant's option, else empty) the start fix ran first: a
// spawn it sealed (fr::FindSealedSpawn) never carries, and when the carrier answers the requested entrance already
// (the fix re-pointed it there), nothing is written unless another spawn answers it too (that one is re-pointed:
// afterwards the carrier alone answers it, fr::OnlyCarrierAnswersAfter, else nothing is written).
std::string ArrangeVanilla(const TArray<SBrickAllocationInfo>& p_Bricks, const fr::Guid& p_Requested,
                           const fr::VanillaStart& p_Start, size_t p_Ordinal, size_t p_N, std::string_view p_Option) {
    const std::string s_Pick = fmt::format("vanilla start {} ({} of {})", p_Start.name, p_Ordinal, p_N);
    const std::optional<fr::Guid> s_Picked = fr::ParseGuid(p_Start.entrance);

    if (!s_Picked)
        return fmt::format("Freelancer's own start (fallback: {}: its entrance \"{}\" does not parse; nothing was "
                           "written)",
                           s_Pick, p_Start.entrance);

    if (*s_Picked == p_Requested)
        return s_Pick + ": the requested entrance itself; nothing written";

    WalkStats s_Walk;
    const std::vector<HeroSpawnFound> s_Spawns = FindHeroSpawns(p_Bricks, &s_Walk);
    std::vector<std::optional<fr::Guid>> s_Entrances(s_Spawns.size());
    std::vector<fr::VanillaSpawnFacts> s_Facts(s_Spawns.size());
    size_t s_Answering = 0;
    size_t s_Unread = 0;
    size_t s_Sealed = 0;

    for (size_t i = 0; i < s_Spawns.size(); ++i) {
        std::string s_Why;
        s_Entrances[i] = ReadSpawnEntrance(s_Spawns[i].entity, &s_Why);
        s_Unread += s_Entrances[i] ? 0 : 1;
        s_Answering += s_Entrances[i] == s_Picked ? 1 : 0;
        s_Facts[i].id = s_Spawns[i].id;
        s_Facts[i].entrance = s_Entrances[i];
        s_Facts[i].sealed = fr::FindSealedSpawn(p_Option, s_Spawns[i].id) != nullptr;
        s_Sealed += s_Facts[i].sealed ? 1 : 0;
    }

    const std::string s_WalkText =
        fmt::format("{} hero spawns, {} answer the picked entrance{}{}; walk {} entities, {} faults{}", s_Spawns.size(),
                    s_Answering, s_Unread ? fmt::format(", {} entrance(s) unread", s_Unread) : std::string(),
                    s_Sealed ? fmt::format(", {} sealed under {}", s_Sealed, p_Option) : std::string(), s_Walk.visited,
                    s_Walk.faults, s_Walk.capped ? " (capped)" : "");

    // An unread spawn may answer the requested entrance: after the swap, two spawns could answer it.
    if (s_Unread)
        return fmt::format("Freelancer's own start (fallback: {}: {} spawn entrance(s) could not be read, so another "
                           "spawn may answer the requested entrance too ({}); nothing was written)",
                           s_Pick, s_Unread, s_WalkText);

    const fr::VanillaCarrier s_Choice = fr::ChooseVanillaCarrier(s_Facts, p_Start.spawn, *s_Picked, p_Requested);

    if (s_Choice.sealedById)
        return fmt::format("Freelancer's own start (fallback: {}: its spawn {} is sealed under {} ({}); nothing was "
                           "written)",
                           s_Pick, IdText(p_Start.spawn), p_Option, s_WalkText);

    if (!s_Choice.spawn)
        return fmt::format("Freelancer's own start (fallback: {}: no spawn has its id {} or answers its entrance {} "
                           "({}); nothing was written)",
                           s_Pick, IdText(p_Start.spawn), p_Start.entrance, s_WalkText);

    const size_t s_Carrier = *s_Choice.spawn;
    const HeroSpawnFound& s_Chosen = s_Spawns[s_Carrier];

    // The carrier alone answers the request afterwards: a duplicate the start fix left is re-pointed too.
    const CarrierSwap s_Swap = SwapToCarrier(s_Spawns, s_Entrances, s_Carrier, p_Requested, kTag, s_Pick);

    if (!s_Swap.failed.empty())
        return fmt::format("Freelancer's own start (fallback: {}: {} ({}))", s_Pick, s_Swap.failed, s_WalkText);

    if (s_Choice.answersRequested && !s_Swap.writes)
        return fmt::format("{}: the requested entrance is carried by the start fix's spawn {} (re-pointed to it); "
                           "nothing written ({})",
                           s_Pick, s_Chosen.name, s_WalkText);

    const std::string s_Answers =
        s_Choice.answersRequested
            ? fmt::format("{} already answers the requested entrance; {} duplicate(s) re-pointed ({})", s_Chosen.name,
                          s_Swap.writes, s_WalkText)
            : fmt::format("{} now answers the requested entrance ({} entrance write(s); {})", s_Chosen.name,
                          s_Swap.writes, s_WalkText);
    return fmt::format(
        "{}: {}{}", s_Pick, s_Answers,
        s_Choice.how == fr::VanillaCarrierHow::ById
            ? ""
            : fmt::format("; NOTE: not the table's spawn {} (found by the picked entrance)", IdText(p_Start.spawn)));
}

// The entity with this id in the loaded bricks (the first brick that has one), with its own factory and the brick's
// runtime resource id; null when none has.
struct BrickEntity {
    ZEntityType** entity = nullptr;
    ZEntityBlueprintFactoryBase* factory = nullptr;
    uint64_t brick = 0;
};

BrickEntity FindInBricks(const TArray<SBrickAllocationInfo>& p_Bricks, uint64_t p_Id) {
    for (size_t b = 0; b < p_Bricks.size(); ++b) {
        ZEntityType** const s_Root = p_Bricks[b].m_EntityRef.m_pObj;

        if (!s_Root)
            continue;

        const SubEntityLookup s_Lookup = LookUpSubEntity(s_Root, nullptr, p_Id);

        if (s_Lookup.entity)
            return {s_Lookup.entity, s_Lookup.factory, p_Bricks[b].m_RuntimeResourceID.GetID()};
    }

    return {};
}

// Whether a spawn (by its herospawn instance id) is in one of the loaded bricks.
bool SpawnInBricks(const TArray<SBrickAllocationInfo>& p_Bricks, uint64_t p_Id) {
    return FindInBricks(p_Bricks, p_Id).entity != nullptr;
}

// A setpiece as read before the spawn: its transform, its HIPS position (the ZHM5DisguiseSafeZoneEntity's
// m_pSafeZoneOrigin) and its entities, whose pins are watched.
struct SetpieceRead {
    std::optional<fr::SpatialTransform> root;
    std::optional<fr::SpatialTransform> origin;
    std::string originText; // where the HIPS position came from, or why there is none
    std::vector<ZEntityType**> watch;
    size_t safeZones = 0;
    bool capped = false; // the walk stopped at kSetpieceTreeCap
};

SetpieceRead ReadSetpiece(ZEntityType** p_Setpiece) {
    SetpieceRead s_Read;
    s_Read.root = ReadSpatial(p_Setpiece);
    s_Read.watch.push_back(p_Setpiece);
    std::vector<ZEntityType**> s_SafeZones;
    const WalkStats s_Tree = VisitEntityTree(
        p_Setpiece, 0,
        [&](const VisitedEntity& p_Visit) {
            s_Read.watch.push_back(p_Visit.entity);
            EntityClassCheck s_Check {};

            if (CheckEntityClass(p_Visit.entity, kSafeZoneClass, &s_Check) || !s_Check.matches)
                return false;

            s_SafeZones.push_back(p_Visit.entity);
            return true;
        },
        kSetpieceTreeCap);
    s_Read.safeZones = s_SafeZones.size();
    s_Read.capped = s_Tree.capped;

    if (s_SafeZones.empty()) {
        s_Read.originText = "no ZHM5DisguiseSafeZoneEntity in the setpiece";
        return s_Read;
    }

    const RefRead s_Origin = ReadEntityRefProperty(s_SafeZones.front(), "m_pSafeZoneOrigin");

    if (!s_Origin.why.empty())
        s_Read.originText = "m_pSafeZoneOrigin " + s_Origin.why;
    else if (!s_Origin.entity)
        s_Read.originText = "m_pSafeZoneOrigin is empty";
    else if ((s_Read.origin = ReadSpatial(s_Origin.entity)))
        s_Read.originText = fmt::format("{} at {}", NameOf(s_Origin.entity), PointText(PointOf(*s_Read.origin)));
    else
        s_Read.originText =
            fmt::format("{}: transform unread ({})", NameOf(s_Origin.entity), PositionText(s_Origin.entity));

    return s_Read;
}

// Whether each of p_Starts' spawns is in the loaded bricks, by its instance id (a deleted one is not, assumed and
// unproven: spec 6.4; DeletedSpawnsText logs it for the deleted-start rows).
std::unique_ptr<bool[]> FindVanillaSpawns(const TArray<SBrickAllocationInfo>& p_Bricks,
                                          const std::vector<fr::VanillaStart>& p_Starts) {
    auto s_Found = std::make_unique<bool[]>(p_Starts.size());

    for (size_t i = 0; i < p_Starts.size(); ++i)
        s_Found[i] = SpawnInBricks(p_Bricks, p_Starts[i].spawn);

    return s_Found;
}

// For the deleted-start rows of this option (fr::VariantDeletedStarts): whether each spawn id is still found in the
// loaded bricks, to confirm or retire the assumption that a variant's delete makes the lookup miss. Empty: no rows.
std::string DeletedSpawnsText(const TArray<SBrickAllocationInfo>& p_Bricks, std::string_view p_Key,
                              std::string_view p_Option) {
    std::string s_Text;

    for (const fr::VariantDeletedStart& s_Gone : fr::VariantDeletedStarts()) {
        if (s_Gone.option != p_Option || s_Gone.sceneKey != p_Key)
            continue;

        s_Text += fmt::format("{}{} {}: {}", s_Text.empty() ? "" : ", ", s_Gone.name, IdText(s_Gone.spawn),
                              SpawnInBricks(p_Bricks, s_Gone.spawn) ? "still found" : "not found");
    }

    return s_Text;
}

std::string_view PinName(uint32_t p_Pin) {
    switch (p_Pin) {
        case fr::kPinOnEntering: return "OnEntering";
        case fr::kPinOnEntered: return "OnEntered";
        case fr::kPinInLoop: return "InLoop";
        case fr::kPinOnLeaving: return "OnLeaving";
        case fr::kPinOnLeft: return "OnLeft";
        case fr::kPinForceEject: return "ForceEject";
        default: return {};
    }
}

} // namespace

void BlendStart::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                                const std::optional<fr::SeedResolution>& p_Seed,
                                const AppliedVariant& p_Variant) noexcept {
    if (p_Stage != ESceneLoadingStage::eLoading_SceneAllocated)
        return;

    Contained(kTag, "scene allocation", [&] {
        Disarm();

        if (!p_Context)
            p_Context = CurrentSceneContext();

        if (p_Context) {
            Arrange(p_Context, p_Seed, p_Variant);
            ArmOwnBlend(p_Context, p_Variant);
        }
    });
}

fr::BlendStartSettings BlendStart::Settings() const {
    fr::BlendStartSettings s_Settings;
    s_Settings.even = m_Even.load(std::memory_order_relaxed);
    s_Settings.on = m_BlendOn.load(std::memory_order_relaxed);
    s_Settings.chance = m_Chance.load(std::memory_order_relaxed);
    return s_Settings;
}

void BlendStart::OnSceneClear(const SceneClear&) noexcept {
    Contained(kTag, "scene clear", [&] {
        if (m_Armed)
            LogOutcome(fmt::format("the scene was cleared after {:.1f} s of play, before 47 blended in", m_Played));

        if (m_Armed && !m_Clock.Done())
            LogIf(m_Probe,
                  "blend probe: {}: the scene was cleared after {:.1f} s of play, before the probe finished "
                  "(signaled {}, OnEntered {}, 47's blend state bit {})",
                  m_Spot, m_Played, m_Clock.Signaled() ? fr::BlendSpotEntryPin(m_Pins, m_Clock.Entry()) : "no",
                  m_Entered.load() ? "came" : "never came", m_BlendBitSeen ? "seen" : "never seen");

        Disarm();
    });
}

void BlendStart::Disarm() {
    m_EventsWanted.store(false, std::memory_order_relaxed);
    m_PinsOn.store(false, std::memory_order_relaxed);
    m_EntryPending.store(false, std::memory_order_relaxed);
    m_Armed = false;
    m_Probe = false;
    m_OwnStart = false;
    m_OutcomeLogged = false;
    m_Spot.clear();
    m_OutcomeTag.clear();
    m_Clock = fr::BlendStartClock();
    m_Played = 0.0;
    m_BlendBitSeen = false;
    m_SignalAt.reset();
    m_Path = fr::BlendStartPath::NoAnimNow;
    m_Pins = fr::kBlendDefaultPins;
    m_LastBriefcase.reset();
    m_LastWait.reset();
    m_LateWatch.reset();
    m_LateOutcome.clear();
    m_SpawnWatch.reset();
    m_SpawnEvent.store(false, std::memory_order_relaxed);
    m_Entered.store(false, std::memory_order_relaxed);
    m_Entering.store(false, std::memory_order_relaxed);
    m_PinLines.store(0, std::memory_order_relaxed);

    std::lock_guard s_Lock(m_Mutex);
    m_Setpiece = nullptr;
    m_IntroDirectors.clear();
    m_Watch.clear();
    m_Requested.clear();
}

void BlendStart::Arrange(ZEntitySceneContext* p_Context, const std::optional<fr::SeedResolution>& p_Seed,
                         const AppliedVariant& p_Variant) {
    const auto s_Start = std::chrono::steady_clock::now();
    const std::string s_Loaded(p_Context->m_SceneInitParameters.m_SceneResource.ToStringView());
    const std::string s_Scene = SceneOf(p_Context);
    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();
    const std::string s_SceneName = SceneLabelOf(s_Loaded);

    // Never the safehouse or another mode.
    if (!fr::IsFreelancerMission(s_Type, s_Scene))
        return;

    // The requested entrance first: every decision line names it.
    std::string s_Requested;
    const std::optional<fr::Guid> s_RequestedId = ReadRequestedEntrance(&s_Requested);
    const std::string s_Entrance = s_RequestedId ? fr::FormatGuid(*s_RequestedId) : std::string("(unreadable)");

    // probe_hero_spawn overrides everything below, probe_blend_start too (debug).
    if (m_SpawnProbeOn.load(std::memory_order_relaxed)) {
        ArrangeSpawnProbe(p_Context->m_aLoadedBricks, s_Loaded, s_RequestedId, s_Requested, p_Variant);
        return;
    }

    const std::string s_Key = fr::BlendSceneKey(s_Scene);
    const fr::BlendStartSettings s_Settings = Settings();
    // probe_blend_start overrides the settings (debug).
    const bool s_Probe = On();
    m_Probe = s_Probe;

    // The feature's decision line before the roll, and after it (with the odds and the roll).
    const auto s_Short = [&](std::string_view p_Why) {
        LogTo(fr::topics::Missions, "blend start: {}: entrance {}: no blend start: {}", s_SceneName, s_Entrance, p_Why);
    };
    std::optional<fr::BlendStartDecision> s_Decision;
    std::string s_RollText = "none";
    const auto s_Full = [&](const std::string& p_Outcome) {
        LogTo(fr::topics::Missions, "blend start: {}: entrance {}; {}; roll {}: {}", s_SceneName, s_Entrance,
              s_Decision ? s_Decision->odds.why : std::string(), s_RollText, p_Outcome);
    };

    const fr::BlendStartMode s_Mode = fr::BlendStartModeOf(s_Settings);
    // Even starting locations: the mod picks the start, uniformly over Freelancer's starts (and the spots when Start
    // blended in is on); M may be 0.
    const bool s_Even = s_Mode == fr::BlendStartMode::Even || s_Mode == fr::BlendStartMode::EvenNoBlend;
    const std::string s_ModeText = fmt::format("mode {}", fr::BlendStartModeName(s_Mode));
    // Why this load gets no Starting locations pick: a full map variant, unless it has a start table of its own.
    const std::optional<std::string> s_Skip =
        p_Variant.scene.empty() ? std::nullopt : fr::BlendStartVariantSkip(p_Variant.option, p_Variant.full);
    const bool s_OwnStarts = !s_Probe && !p_Variant.scene.empty() && p_Variant.full && !s_Skip;
    // The loaded map variant's option; empty: none.
    const std::string s_Option = p_Variant.scene.empty() ? std::string()
                                 : s_OwnStarts           ? fr::VariantOptionName(p_Variant.option, p_Variant.full)
                                                         : p_Variant.option;
    // A showdown: the feature counts no blend spots (M 0; fr::BlendSpotsBarred). The probe still runs.
    const bool s_Showdown = fr::BlendSpotsBarred(s_Scene);

    // The decision named a vanilla start: arrange it and write the decision line.
    const auto s_Vanilla = [&](size_t p_Index) {
        const std::vector<fr::VanillaStart> s_Starts = fr::VanillaStartsOf(s_Key, s_Option);

        if (p_Index >= s_Starts.size()) {
            s_Full("Freelancer's own start (fallback: pick: the vanilla start is not in the table)");
            return;
        }

        const bool s_Listed = std::any_of(s_Starts.begin(), s_Starts.end(), [&](const fr::VanillaStart& p_Start) {
            return fr::ParseGuid(p_Start.entrance) == s_RequestedId;
        });
        const std::string s_Outcome = ArrangeVanilla(p_Context->m_aLoadedBricks, *s_RequestedId, s_Starts[p_Index],
                                                     p_Index + 1, s_Starts.size(), s_Option);
        s_Full(s_Outcome + (s_Listed ? "" : "; the requested entrance is not in the start table"));
    };

    // On a map variant: the vanilla starts open under it (fr::VariantVanillaStarts), and the dropped ones
    // for the odds line. Empty pool: no variant.
    std::optional<fr::VariantVanillaPool> s_Pool;
    std::string s_VanillaDropped;
    const auto s_MakePool = [&] {
        if (s_Option.empty())
            return;

        const std::vector<fr::VanillaStart> s_Starts = fr::VanillaStartsOf(s_Key, s_Option);
        const std::unique_ptr<bool[]> s_Found = FindVanillaSpawns(p_Context->m_aLoadedBricks, s_Starts);
        s_Pool = fr::VariantVanillaStarts(s_Key, s_Option, std::span<const bool>(s_Found.get(), s_Starts.size()));
        s_VanillaDropped = fr::VanillaDropsText(s_Key, s_Pool->dropped, s_Option);
        const std::string s_Deleted = DeletedSpawnsText(p_Context->m_aLoadedBricks, s_Key, s_Option);

        if (!s_Deleted.empty())
            LogTo(fr::topics::Missions, "blend start: {}: {} deletes these starts' spawns; in the loaded bricks: {}",
                  s_SceneName, s_Option, s_Deleted);
    };

    // Whether the requested start is closed under the variant (the start fix already moved 47 off it); needs the pool
    // (s_MakePool) and a readable requested entrance.
    const auto s_RequestedClosed = [&] {
        if (!s_Pool)
            return false;

        const std::vector<fr::VanillaStart> s_Starts = fr::VanillaStartsOf(s_Key, s_Option);
        return std::any_of(s_Pool->dropped.begin(), s_Pool->dropped.end(), [&](const fr::VanillaDrop& p_Drop) {
            return p_Drop.start < s_Starts.size() && fr::ParseGuid(s_Starts[p_Drop.start].entrance) == s_RequestedId;
        });
    };

    if (!s_Probe) {
        // A variant with starts of its own goes on in every mode: a closed requested start is spread over them.
        if (s_Mode == fr::BlendStartMode::Off && !s_OwnStarts) {
            s_Short(fr::BlendStartOdds(s_Mode, std::nullopt, 0, s_Settings.chance).why);
            return;
        }

        // Chance in a showdown: no blend start (some spots stand where a lookout spawns). Even goes on over
        // Freelancer's starts alone.
        if (s_Showdown && s_Mode == fr::BlendStartMode::Chance && !s_OwnStarts) {
            s_Short("showdown");
            return;
        }

        // A map variant: a full version replaces the map (one with a start table of its own goes on over that); an
        // appended one goes on over the vanilla starts open under it and the spots its rows allow
        // (fr::BlendVariantSpots).
        if (s_Skip) {
            s_Short(*s_Skip);
            return;
        }

        if (!fr::BlendStartPoolSize(s_Key)) {
            s_Short("no start table row (map not surveyed)");
            return;
        }

        if (!s_RequestedId) {
            s_Short("entrance unreadable");
            return;
        }

        // On an appended map variant: the vanilla starts open under it, the others dropped (sealed, deleted, or their
        // spawn not in the loaded bricks; a closed requested one too).
        s_MakePool();

        // The decision over vanilla starts alone: log the odds and the roll, and arrange the pick.
        const auto s_VanillaOnly = [&](fr::BlendStartDecision p_Decision, const std::string& p_NoPick) {
            s_Decision = std::move(p_Decision);
            s_Decision->odds.why = s_ModeText + "; " + s_Decision->odds.why;

            if (!s_VanillaDropped.empty())
                s_Decision->odds.why += "; dropped: " + s_VanillaDropped;

            if (s_Decision->roll)
                s_RollText = fmt::format("{:.2f}", *s_Decision->roll);

            if (s_Decision->vanilla)
                s_Vanilla(*s_Decision->vanilla);
            else
                s_Full(p_NoPick + s_Decision->why);
        };

        if (s_OwnStarts) {
            std::string s_Open;

            for (const fr::VanillaStart& s_Start : fr::VanillaStartsOf(s_Key, s_Option))
                s_Open += fmt::format("{}{} {}", s_Open.empty() ? "" : ", ", s_Start.name, IdText(s_Start.spawn));

            LogTo(fr::topics::Missions, "blend start: {}: {} has a start table of its own: {}; {} open; closed: {}",
                  s_SceneName, s_Option, s_Open, s_Pool->open.size(),
                  s_VanillaDropped.empty() ? std::string("none") : s_VanillaDropped);

            // Even: uniform over the open ones, and no blend spots (none was audited under it: M 0). Else an open
            // requested start stays, and a closed one goes to one of them.
            s_VanillaOnly(s_Even ? fr::DecideBlendStart(p_Seed, s_Scene, *s_RequestedId, 0, s_Settings, &*s_Pool)
                                 : fr::DecideClosedStart(p_Seed, s_Scene, *s_RequestedId, *s_Pool),
                          "the start stays as the start fix left it: ");
            return;
        }

        // Chance: Freelancer's own override blend start keeps its load (D3), unless the variant closed it. Under Even
        // it is one of the N starts the roll picks among; only a blend pick on its load gives way to it (below).
        if (!s_Even && fr::IsFreelancerOwnBlendEntrance(s_Key, *s_RequestedId)) {
            if (!s_RequestedClosed()) {
                LogTo(fr::topics::Missions, "blend start: {}: entrance {}: Freelancer's own blend start", s_SceneName,
                      s_Entrance);
                return;
            }

            LogTo(fr::topics::Missions,
                  "blend start: {}: entrance {}: Freelancer's own blend start is closed under map variant {} (the "
                  "start fix moved 47); the chance goes on over the spots allowed under it",
                  s_SceneName, s_Entrance, s_Option);
        }

        // Even starting locations alone: no spots, one of the N vanilla starts (on a variant, of its open ones).
        if (s_Mode == fr::BlendStartMode::EvenNoBlend) {
            s_VanillaOnly(
                fr::DecideBlendStart(p_Seed, s_Scene, *s_RequestedId, 0, s_Settings, s_Pool ? &*s_Pool : nullptr),
                "Freelancer's own start: ");
            return;
        }
    }
    else if (!s_RequestedId) {
        LogIf(s_Probe, "blend probe: {}: entrance (unreadable): no blend start: entrance unreadable", s_SceneName);
        return;
    }

    const std::span<const fr::BlendSpot> s_All = fr::BlendSpots();
    const std::vector<size_t> s_Spots = fr::BlendSpotsOfScene(s_Scene);

    if (s_Spots.empty() && (s_Probe || !s_Even)) {
        if (s_Probe)
            LogIf(true, "blend probe: {}: no probe spots on this map (scene key \"{}\"); nothing changed", s_SceneName,
                  s_Key);
        else if (!s_Option.empty())
            s_Short(fmt::format("map variant {}: no blend spots on this map (M 0)", s_Option));
        else
            s_Short("no spots found");

        return;
    }

    // Each spot's setpiece among the loaded bricks, by its entity id.
    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    std::vector<ZEntityType**> s_Found(s_Spots.size(), nullptr);
    std::vector<uint64_t> s_FoundBrick(s_Spots.size(), 0);
    const auto s_Flags = std::make_unique<bool[]>(s_Spots.size());

    for (size_t k = 0; k < s_Spots.size(); ++k) {
        const BrickEntity s_At = FindInBricks(s_Bricks, s_All[s_Spots[k]].id);
        s_Found[k] = s_At.entity;
        s_FoundBrick[k] = s_At.brick;
        s_Flags[k] = s_At.entity != nullptr;
    }

    const std::span<const bool> s_FoundFlags(s_Flags.get(), s_Spots.size());
    const auto s_SpotText = [&](size_t k) {
        const fr::BlendSpot& s_Spot = s_All[s_Spots[k]];
        return fmt::format("spot {}/{} {} {} ({}, {} in the research table, hero point {})", k + 1, s_Spots.size(),
                           s_Spot.name, IdText(s_Spot.id), fr::BlendGradeName(s_Spot.grade), s_Spot.brick,
                           PointText(s_Spot.hero));
    };

    size_t s_K = 0;       // the spot: index into s_Spots
    size_t s_Ordinal = 0; // its place among the M spots, from 1
    size_t s_M = 0;       // the feature's eligible spots; the probe's found spots

    if (s_Probe) {
        // On a map variant, only the spots its rows allow (fr::FindBlendVariantSpot); the others are passed over
        // like a spot not found.
        const auto s_ProbeFlags = std::make_unique<bool[]>(s_Spots.size());

        for (size_t k = 0; k < s_Spots.size(); ++k) {
            const fr::BlendVariantSpot* s_Row =
                s_Option.empty() ? nullptr : fr::FindBlendVariantSpot(s_Option, s_All[s_Spots[k]].id);
            s_ProbeFlags[k] = s_FoundFlags[k] && (s_Option.empty() || (s_Row && s_Row->allowed));
        }

        const std::span<const bool> s_Allowed(s_ProbeFlags.get(), s_Spots.size());

        // The map's next found (and allowed) spot by the session cursor, skip-listed or not; one cursor per scene and
        // variant option.
        const std::string s_CursorKey = fr::ToLower(s_Loaded) + "|" + s_Option;
        const fr::BlendSpotPick s_Pick = fr::PickBlendSpot(m_Cursor[s_CursorKey], s_Allowed);
        m_Cursor[s_CursorKey] = s_Pick.nextCursor;

        for (const size_t k : s_Pick.skipped) {
            if (!s_FoundFlags[k]) {
                LogIf(s_Probe, "blend probe: {}: {}: setpiece not found in the {} loaded bricks; skipped", s_SceneName,
                      s_SpotText(k), s_Bricks.size());
                continue;
            }

            const fr::BlendVariantSpot* s_Row = fr::FindBlendVariantSpot(s_Option, s_All[s_Spots[k]].id);
            LogIf(s_Probe, "blend probe: {}: {}: not allowed under map variant {} ({}); skipped", s_SceneName,
                  s_SpotText(k), s_Option, s_Row ? std::string(s_Row->why) : std::string("no row for it"));
        }

        if (!s_Pick.spot) {
            LogIf(s_Probe, "blend probe: {}: none of the map's {} spots was found{}; nothing changed", s_SceneName,
                  s_Spots.size(),
                  s_Option.empty() ? std::string() : fmt::format(" and allowed under map variant {}", s_Option));
            return;
        }

        s_K = *s_Pick.spot;
        s_M = static_cast<size_t>(std::count(s_Allowed.begin(), s_Allowed.end(), true));
        s_Ordinal = static_cast<size_t>(std::count(s_Allowed.begin(), s_Allowed.begin() + s_K, true)) + 1;
    }
    else {
        const std::vector<size_t> s_Eligible =
            fr::EligibleBlendSpots(s_Key, s_FoundFlags, fr::BlendSpotSkips(), s_Option);
        // A showdown counts none (fr::DecideBlendStart forces M 0 there too).
        s_M = s_Showdown ? 0 : s_Eligible.size();

        // On a map variant: the spots it allows, and the others with why, once per load.
        if (!s_Showdown && !s_Option.empty() && !s_Spots.empty()) {
            const std::string s_NotAllowed = fr::BlendVariantDropsText(s_Key, s_Option);
            // The feature's spots: the probe-only ones never count.
            const size_t s_FeatureSpots = static_cast<size_t>(std::count_if(
                s_Spots.begin(), s_Spots.end(), [&](size_t i) { return !fr::BlendGradeProbeOnly(s_All[i].grade); }));
            LogTo(fr::topics::Missions,
                  "blend start: {}: map variant {}: {} of the map's {} blend spots allowed (found, not skip-listed, "
                  "allowed by the variant audit); not allowed by the variant audit: {}",
                  s_SceneName, s_Option, s_M, s_FeatureSpots, s_NotAllowed.empty() ? "none" : s_NotAllowed);
        }

        if (s_M == 0 && !s_Even) {
            s_Short(s_Option.empty() ? std::string("no spots found")
                                     : fmt::format("map variant {}: no blend spot allowed under it (M 0)", s_Option));
            return;
        }

        s_Decision =
            fr::DecideBlendStart(p_Seed, s_Scene, *s_RequestedId, s_M, s_Settings, s_Pool ? &*s_Pool : nullptr);
        s_Decision->odds.why = s_ModeText + "; " + s_Decision->odds.why;

        if (s_Even && !s_VanillaDropped.empty())
            s_Decision->odds.why += "; dropped: " + s_VanillaDropped;

        if (s_Decision->roll)
            s_RollText = fmt::format("{:.2f}", *s_Decision->roll);

        if (s_Decision->vanilla) {
            s_Vanilla(*s_Decision->vanilla);
            return;
        }

        if (!s_Decision->blend || !s_Decision->spot) {
            s_Full(s_Decision->roll ? std::string("Freelancer's own start") : "no blend start: " + s_Decision->why);
            return;
        }

        // Even picked a spot on a load that requested Freelancer's own override blend start: that start keeps the
        // load (D3), as under Chance, unless the variant closed it.
        if (fr::IsFreelancerOwnBlendEntrance(s_Key, *s_RequestedId) && !s_RequestedClosed()) {
            s_Full(fmt::format("Freelancer's own blend start (the roll picked spot {} of {})", *s_Decision->spot + 1,
                               s_M));
            return;
        }

        // The eligible spot is a row of BlendSpots(); its place among the scene's spots.
        const size_t s_Row = s_Eligible[*s_Decision->spot];
        const auto s_At = std::find(s_Spots.begin(), s_Spots.end(), s_Row);

        if (s_At == s_Spots.end()) {
            s_Full("Freelancer's own start (fallback: pick: the picked spot is not one of the scene's)");
            return;
        }

        s_K = static_cast<size_t>(s_At - s_Spots.begin());
        s_Ordinal = *s_Decision->spot + 1;
    }

    const fr::BlendSpot& s_Spot = s_All[s_Spots[s_K]];
    ZEntityType** const s_Setpiece = s_Found[s_K];
    m_Spot = fmt::format("{} {} {}", s_SceneName, s_Spot.name, IdText(s_Spot.id));
    m_OutcomeTag = fmt::format("{}: {} {}", s_SceneName, s_Spot.name, IdText(s_Spot.id));
    const std::string s_SpotName = fmt::format("{} {} {}", s_Spot.map, s_Spot.name, IdText(s_Spot.id));

    if (s_Probe) {
        LogIf(true,
              "blend probe: {}: entrance {}: probe_blend_start overrides the settings: spot {} (spot {} of {}{}{}){}",
              s_SceneName, s_Entrance, s_SpotName, s_Ordinal, s_M,
              fr::BlendSpotSkipped(s_Key, s_Spot.id) ? ", on the skip list" : "",
              fr::BlendGradeProbeOnly(s_Spot.grade) ? fmt::format(", {}", fr::BlendGradeName(s_Spot.grade)) : "",
              s_Showdown ? "; a showdown: the probe runs here, the feature never starts 47 at a blend spot in one"
                         : "");
        LogIf(true, "blend probe: {}: {}{}: setpiece {} in brick {:016X}; restart the mission for the next spot",
              s_SceneName, s_SpotText(s_K),
              s_Loaded != s_Scene ? fmt::format(" (scene counted as {})", SceneLabelOf(s_Scene)) : "",
              NameOf(s_Setpiece), s_FoundBrick[s_K]);
    }

    // After the pick, before the spawn: is a briefcase expected in 47's hands at the start? It picks where he stands
    // and the entry; the feature makes no blend start when the spot cannot take the animated entry and one may come.
    fr::BriefcaseExpectation s_Expect;

    if (m_Expect)
        s_Expect = m_Expect();
    else
        s_Expect.why = "no expectation reader";

    // The setpiece root's entry inputs, by its template (a spot of an unknown template: both, as most have).
    const std::optional<fr::BlendSpotPins> s_Pins = fr::BlendSpotEntry(s_Spot.name);
    m_Pins = s_Pins.value_or(fr::kBlendDefaultPins);
    const bool s_AnimOk = m_Pins.animated != nullptr;
    LogIf(s_Probe, "blend probe: {}: briefcase expected: {} ({})", m_Spot, fr::BriefcaseExpectedName(s_Expect.expected),
          s_Expect.why);
    LogIf(s_Probe, "blend probe: {}: setpiece root entry inputs ({}): no-anim {}, animated {}", m_Spot,
          s_Pins ? fmt::format("template kind {}", m_Pins.kind)
                 : std::string("UNKNOWN template kind: taken as both, the default"),
          m_Pins.noAnim ? m_Pins.noAnim : "NONE", m_Pins.animated ? m_Pins.animated : "NONE");

    if (!s_Pins && !s_Probe)
        LogTo(fr::topics::Missions, "blend start: {}: unknown template kind; the default entry inputs are used",
              s_SpotName);

    if (!s_Probe) {
        if (const std::optional<std::string> s_Veto = fr::BlendBriefcaseVeto(s_Expect.expected, s_AnimOk)) {
            s_Full(fmt::format("no blend start: {} ({}, briefcase {})", *s_Veto, s_SpotName,
                               fr::BriefcaseExpectedName(s_Expect.expected)));
            return;
        }
    }

    // Every write before the spawn, undone (newest first) when a later step fails, or by the guard when the load is
    // left before arming any other way (a throw or a fault).
    PreSpawnWrites s_Undo(m_Spot);

    // A step before the spawn failed: undo every write so far; 47 starts at Freelancer's own start.
    const auto s_Fail = [&](std::string_view p_Step, const std::string& p_Why) {
        const std::string s_UndoText = s_Undo.Undo();

        if (s_Probe)
            LogIf(true, "blend probe: {}: {}: {}; {}", m_Spot, p_Step, p_Why, s_UndoText);
        else
            s_Full(fmt::format("Freelancer's own start (fallback: {}: {}; spot {}; {})", p_Step, p_Why, s_SpotName,
                               s_UndoText));
    };

    // The setpiece's transform, its entities (the pins watched), and its HIPS position.
    SetpieceRead s_Read = ReadSetpiece(s_Setpiece);
    const std::optional<fr::SpatialTransform>& s_RootT = s_Read.root;
    const std::optional<fr::SpatialTransform>& s_OriginT = s_Read.origin;

    if (!s_RootT && !s_OriginT) {
        s_Fail("setpiece", fmt::format("its transform is unread ({}) and its HIPS position too ({})",
                                       PositionText(s_Setpiece), s_Read.originText));
        return;
    }

    const fr::SpatialTransform s_Target = s_OriginT ? *s_OriginT : *s_RootT;
    m_Target = PointOf(s_Target);
    m_Hips = m_Target;
    m_Root = s_RootT ? PointOf(*s_RootT) : m_Target;

    if (s_Probe) {
        LogIf(true,
              "blend probe: {}: setpiece root at {}; HIPS position: {}; target {} (the {}), {:.2f} m from the root, "
              "{:.2f} m from the research's hero point; {} safe zone(s), {} entities in the setpiece{}",
              m_Spot, s_RootT ? PointText(PointOf(*s_RootT)) : std::string("(unread)"), s_Read.originText,
              PointText(m_Target), s_OriginT ? "HIPS position" : "setpiece root", fr::StartDistance(m_Target, m_Root),
              fr::StartDistance(m_Target, s_Spot.hero), s_Read.safeZones, s_Read.watch.size(),
              s_Read.capped ? " (walk capped)" : "");
    }

    // What the setpiece hangs off (a spawn holding it must not be moved).
    std::set<ZEntityType**> s_Ancestors;
    {
        ZEntityType** s_At = s_Setpiece;

        for (int i = 0; i < kMaxParentSteps && s_At; ++i) {
            const RefRead s_Parent = ReadEntityRefProperty(s_At, "m_eidParent");

            if (!s_Parent.entity || s_Ancestors.contains(s_Parent.entity))
                break;

            s_Ancestors.insert(s_Parent.entity);
            s_At = s_Parent.entity;
        }
    }

    // Every hero spawn and every director's bypass.
    struct SpawnFound {
        ZEntityType** entity = nullptr;
        ZEntityType** owner = nullptr;
        ZEntityBlueprintFactoryBase* ownerFactory = nullptr;
        int index = -1;
        ZEntityType** orientation = nullptr;
        std::string name;
        std::string flags;                         // for the log
        std::string intro;                         // its directors and their sequence entities, for the carrier's line
        std::vector<ZEntityType**> introBypasses;  // its directors' bypasses whose director has a sequence (tier 3)
        std::vector<ZEntityType**> introDirectors; // and their SequenceDirectors (null when not found), for Stop
        std::optional<fr::StartPoint> where;
    };
    struct BypassFound {
        ZEntityType** entity = nullptr;
        ZEntityType** owner = nullptr;
        ZEntityBlueprintFactoryBase* ownerFactory = nullptr;
        int index = -1;
    };
    std::vector<SpawnFound> s_Spawns;
    std::vector<BypassFound> s_Bypasses;
    const WalkStats s_Walk = VisitAllEntities(s_Bricks, [&](const VisitedEntity& p_Visit) {
        EntityClassCheck s_Check {};

        if (!CheckEntityClass(p_Visit.entity, kSpawnClass, &s_Check) && s_Check.matches) {
            SpawnFound s_Spawn;
            s_Spawn.entity = p_Visit.entity;
            s_Spawn.owner = p_Visit.parent;
            s_Spawn.ownerFactory = p_Visit.parentFactory;
            s_Spawn.index = p_Visit.index;
            s_Spawns.push_back(std::move(s_Spawn));
            return true;
        }

        if (!CheckEntityClass(p_Visit.entity, kBypassClass, &s_Check) && s_Check.matches) {
            s_Bypasses.push_back({p_Visit.entity, p_Visit.parent, p_Visit.parentFactory, p_Visit.index});
            return true;
        }

        return false;
    });

    std::vector<fr::CarrierFacts> s_Facts(s_Spawns.size());
    std::vector<std::optional<fr::Guid>> s_Entrances(s_Spawns.size());

    for (size_t i = 0; i < s_Spawns.size(); ++i) {
        SpawnFound& s_Spawn = s_Spawns[i];
        fr::CarrierFacts& s_Fact = s_Facts[i];
        std::string s_Why;
        s_Fact.entrance = ReadSpawnEntrance(s_Spawn.entity, &s_Why);
        s_Entrances[i] = s_Fact.entrance;
        s_Spawn.name = s_Spawn.owner ? NameOf(s_Spawn.owner, &s_Fact.id) : std::string("HeroSpawn (no template)");
        s_Spawn.orientation =
            MateOfClass(s_Spawn.ownerFactory, s_Spawn.owner, s_Spawn.index, kOrientationClass, kMaxSpawnMates);
        s_Fact.orientation = s_Spawn.orientation != nullptr;

        if (s_Spawn.orientation) {
            if (const std::optional<fr::SpatialTransform> s_T = ReadSpatial(s_Spawn.orientation))
                s_Spawn.where = PointOf(*s_T);

            const RefRead s_Parent = ReadEntityRefProperty(s_Spawn.orientation, "m_eidParent");

            if (s_Parent.entity) {
                const std::string s_ParentName = NameOf(s_Parent.entity);
                s_Fact.parentedToSetpiece = LooksLikeSetpiece(s_ParentName);
                s_Spawn.flags += fmt::format(", parent {}", s_ParentName);
            }
        }

        s_Fact.parentOfSetpiece = s_Ancestors.contains(s_Spawn.entity) || s_Ancestors.contains(s_Spawn.owner) ||
                                  (s_Spawn.orientation && s_Ancestors.contains(s_Spawn.orientation));
    }

    // Each director's spawn (m_rSpawner) and whether it has a spawn sequence (its SequenceDirector's m_aSequences).
    size_t s_Unmatched = 0;

    // m_rSpawner must name the ZHeroSpawn or its template root (fr::MatchBypassSpawner).
    std::vector<fr::SpawnLinks> s_Links;
    std::vector<uintptr_t> s_BrickRoots;
    std::string s_UnmatchedText;

    for (const SpawnFound& s_Spawn : s_Spawns)
        s_Links.push_back({reinterpret_cast<uintptr_t>(s_Spawn.entity), reinterpret_cast<uintptr_t>(s_Spawn.owner)});

    for (size_t b = 0; b < s_Bricks.size(); ++b)
        s_BrickRoots.push_back(reinterpret_cast<uintptr_t>(s_Bricks[b].m_EntityRef.m_pObj));

    for (const BypassFound& s_Bypass : s_Bypasses) {
        const RefRead s_Spawner = ReadEntityRefProperty(s_Bypass.entity, "m_rSpawner");
        const fr::BypassMatch s_Match =
            fr::MatchBypassSpawner(reinterpret_cast<uintptr_t>(s_Spawner.entity), s_Links, s_BrickRoots);
        const std::optional<size_t> s_Of = s_Match.spawn;

        if (!s_Of) {
            ++s_Unmatched;
            s_UnmatchedText += fmt::format(
                "{}director {} (m_rSpawner {}): {}", s_UnmatchedText.empty() ? "" : "; ", NameOf(s_Bypass.owner),
                s_Spawner.why.empty() ? NameOf(s_Spawner.entity) : s_Spawner.why, s_Match.why);
            continue;
        }

        ZEntityType** const s_Director = MateOfClass(s_Bypass.ownerFactory, s_Bypass.owner, s_Bypass.index,
                                                     kSequenceDirectorClass, kMaxDirectorMates);
        std::string s_Sequences;
        bool s_Intro = true;

        if (!s_Director)
            s_Sequences = "no SequenceDirector found: counted as an intro";
        else {
            const RefArrayRead s_List = ReadEntityRefArray(s_Director, "m_aSequences");

            if (!s_List.why.empty())
                s_Sequences = "m_aSequences " + s_List.why + ": counted as an intro";
            else {
                s_Intro = !s_List.entities.empty();
                s_Sequences = fmt::format("{} sequence(s)", s_List.entities.size());
                constexpr size_t kNamed = 6;

                for (size_t q = 0; q < s_List.entities.size() && q < kNamed; ++q)
                    s_Sequences += fmt::format("{}{}", q ? ", " : ": ", NameOf(s_List.entities[q]));

                if (s_List.entities.size() > kNamed)
                    s_Sequences += ", ...";
            }
        }

        s_Spawns[*s_Of].intro +=
            fmt::format("{}director {} (bypass {}, m_rSpawner names {}, SequenceDirector {}): {}",
                        s_Spawns[*s_Of].intro.empty() ? "" : "; ", NameOf(s_Bypass.owner), NameOf(s_Bypass.entity),
                        s_Match.viaTemplate ? "its template root" : "the ZHeroSpawn", NameOf(s_Director), s_Sequences);

        fr::CarrierFacts& s_Fact = s_Facts[*s_Of];
        ++s_Fact.directors;
        s_Fact.directorsWithIntro += s_Intro ? 1 : 0;

        if (s_Intro) {
            s_Spawns[*s_Of].introBypasses.push_back(s_Bypass.entity);
            s_Spawns[*s_Of].introDirectors.push_back(s_Director);
        }
        s_Spawns[*s_Of].flags += fmt::format(", director {}: {}", NameOf(s_Bypass.owner), s_Sequences);
    }

    const fr::CarrierChoice s_Choice = fr::ChooseBlendCarrier(s_Facts, s_RequestedId);
    const double s_Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count();

    if (On()) {
        std::string s_List;

        for (size_t i = 0; i < s_Spawns.size(); ++i)
            s_List += fmt::format("{}{} entrance {} at {}{}{}{}{}{}", s_List.empty() ? "" : "; ", s_Spawns[i].name,
                                  EntranceText(s_Facts[i].entrance), PointText(s_Spawns[i].where),
                                  s_Spawns[i].orientation ? "" : ", no Orientation", s_Spawns[i].flags,
                                  s_Facts[i].parentedToSetpiece ? " (hangs off a setpiece)" : "",
                                  s_Facts[i].parentOfSetpiece ? " (holds the setpiece)" : "",
                                  s_Facts[i].directors ? "" : ", no director");

        LogIf(s_Probe,
              "blend probe: {}: requested entrance {}; {} hero spawns, {} directors ({} not matched to a spawn); walk "
              "{} entities, {} faults{}; {:.1f} ms; spawns: {}",
              m_Spot, s_Requested, s_Spawns.size(), s_Bypasses.size(), s_Unmatched, s_Walk.visited, s_Walk.faults,
              s_Walk.capped ? " (capped)" : "", s_Ms, s_List);

        if (!s_UnmatchedText.empty())
            LogIf(s_Probe, "blend probe: {}: directors not matched to a spawn: {}", m_Spot, s_UnmatchedText);
    }

    // An unread spawn may answer the requested entrance: after the swap, two spawns could answer it.
    const size_t s_Unread = static_cast<size_t>(std::count_if(
        s_Entrances.begin(), s_Entrances.end(), [](const std::optional<fr::Guid>& p_Entrance) { return !p_Entrance; }));

    if (s_Unread) {
        s_Fail("entrances", fmt::format("{} spawn entrance(s) could not be read, so another spawn may answer the "
                                        "requested entrance too",
                                        s_Unread));
        return;
    }

    if (!s_Choice.spawn) {
        s_Fail("no carrier", s_Choice.why);
        return;
    }

    const size_t s_C = *s_Choice.spawn;
    SpawnFound& s_Carrier = s_Spawns[s_C];

    // Tier 3: the carrier's own bypasses unhooked first (only those naming it); any not cleared, no carrier (the
    // cleared ones are restored by the undo).
    if (s_Choice.kind == fr::CarrierKind::WithSequence) {
        bool s_Unhooked = !s_Carrier.introBypasses.empty();

        for (ZEntityType** const s_Bypass : s_Carrier.introBypasses) {
            std::string s_Text;
            SavedBypass s_Saved;
            const UnhookResult s_Result = UnhookBypass(s_Bypass, &s_Text, &s_Saved);

            if (s_Result.written)
                s_Undo.Bypass(s_Saved, fmt::format("bypass {}'s m_rSpawner", EntityText(s_Bypass)));

            if (s_Probe) {
                LogIf(true, "blend probe: {}: carrier {} (tier 3): bypass {}: {}{}", m_Spot, s_Carrier.name,
                      EntityText(s_Bypass), s_Text, s_Result.cleared ? "" : ": NOT CLEARED");
            }

            if (!s_Result.cleared) {
                s_Unhooked = false;
                break;
            }
        }

        if (!s_Unhooked) {
            s_Fail("unhook", fmt::format("tier-3 carrier {} could not be unhooked from its intro", s_Carrier.name));
            return;
        }
    }

    // Where he stands and the entry, from the briefcase expectation judged above.
    const bool s_HasHero = s_Spot.hero.x != 0.0f || s_Spot.hero.y != 0.0f || s_Spot.hero.z != 0.0f;
    const std::optional<double> s_HeroDistance =
        s_HasHero ? std::optional<double>(fr::StartDistance(s_Spot.hero, m_Root)) : std::nullopt;
    const fr::BlendStartChoice s_Begin = fr::ChooseBlendStart(s_Expect.expected, m_Pins, s_HeroDistance);
    fr::SpatialTransform s_Place = s_Target; // the target's rotation (facing as the setpiece faces)

    if (s_Begin.heroPoint)
        s_Place.at = {s_Spot.hero.x, s_Spot.hero.y, s_Spot.hero.z};

    m_Path = s_Begin.path;
    m_Target = PointOf(s_Place);

    if (s_Probe) {
        LogIf(true,
              "blend probe: {}: spawn point: {} {} ({:.2f} m from the setpiece root, {:.2f} m from the HIPS position); "
              "path: {}: {}; setpiece root no-anim entry {}, animated entry {}",
              m_Spot,
              s_Begin.heroPoint ? "the spot's floor hero point"
              : s_OriginT       ? "the HIPS position"
                                : "the setpiece root",
              PointText(m_Target), fr::StartDistance(m_Target, m_Root), fr::StartDistance(m_Target, m_Hips),
              fr::BlendStartPathName(s_Begin.path), s_Begin.why, m_Pins.noAnim ? m_Pins.noAnim : "NONE",
              m_Pins.animated ? m_Pins.animated : "NONE");
    }

    // The move: the carrier's Orientation, its transform kept for the undo (unread, it is not moved).
    const std::optional<fr::SpatialTransform> s_Was = ReadSpatial(s_Carrier.orientation);

    if (!s_Was) {
        s_Fail("move", fmt::format("carrier {}'s Orientation transform is unread, so it could not be restored",
                                   s_Carrier.name));
        return;
    }

    s_Undo.Transform(s_Carrier.orientation, *s_Was, fmt::format("carrier {}'s Orientation", s_Carrier.name));
    std::string s_How;
    const bool s_Moved = WriteSpatialTransform(s_Carrier.orientation, s_Place, &s_How);
    const std::optional<fr::SpatialTransform> s_After = ReadSpatial(s_Carrier.orientation);

    if (!s_Moved) {
        s_Fail("move", fmt::format("moving carrier {} ({}) at {} to {} did NOT take ({}; reads {})", s_Carrier.name,
                                   fr::CarrierKindText(s_Choice.kind), PointText(s_Carrier.where), PointText(m_Target),
                                   s_How, s_After ? PointText(PointOf(*s_After)) : std::string("(unread)")));
        return;
    }

    if (s_Probe) {
        LogIf(true, "blend probe: {}: carrier {} (tier {}: {}): Orientation moved from {} to {} ({}; reads back {})",
              m_Spot, s_Carrier.name, static_cast<int>(s_Choice.kind) + 1, fr::CarrierKindText(s_Choice.kind),
              PointText(s_Carrier.where), PointText(m_Target), s_How.empty() ? std::string("written") : s_How,
              s_After ? PointText(PointOf(*s_After)) : std::string("(unread)"));
        LogIf(true, "blend probe: {}: carrier tier {} ({}); its intro entities: {}{}", m_Spot,
              static_cast<int>(s_Choice.kind) + 1, fr::CarrierKindText(s_Choice.kind),
              s_Carrier.intro.empty() ? std::string("none (no director)") : s_Carrier.intro,
              s_Choice.kind == fr::CarrierKind::WithSequence
                  ? "; 47's sequence bit and position are traced every 0.5 s for 12 s, and a sequence seen on him "
                    "is stopped once (SequenceDirector Stop)"
                  : "");
    }

    // The swap: the carrier answers the request, the spawns that did take its old entrance. Each old id is kept for
    // the undo (every entrance was read above); a write that does not read back fails the load.
    // Every other spawn answering the request (a duplicate a map variant's start fix left) is re-pointed too, so
    // afterwards exactly one spawn, the carrier, answers it; else the game may spawn 47 at the other one.
    const std::vector<fr::EntranceWrite> s_Writes = fr::PlanCarrierSwap(s_Entrances, s_C, *s_RequestedId);
    const size_t s_AnsweringAfter = fr::AnsweringAfter(s_Entrances, s_Writes, *s_RequestedId);

    if (!fr::OnlyCarrierAnswersAfter(s_Entrances, s_Writes, s_C, *s_RequestedId)) {
        s_Fail("swap", fmt::format("the swap would leave {} spawn(s) answering the requested entrance, not the carrier "
                                   "{} alone",
                                   s_AnsweringAfter, s_Carrier.name));
        return;
    }

    if (s_Writes.empty())
        LogIf(s_Probe, "blend probe: {}: carrier {} answers the requested entrance {} already; no swap", m_Spot,
              s_Carrier.name, s_Requested);

    for (const fr::EntranceWrite& s_Write : s_Writes) {
        const SpawnFound& s_Swapped = s_Spawns[s_Write.spawn];
        s_Undo.Entrance(s_Swapped.entity, *s_Entrances[s_Write.spawn],
                        fmt::format("{}'s entrance {}", s_Swapped.name, EntranceText(s_Entrances[s_Write.spawn])));
        std::string s_WriteHow;
        std::string s_ReadWhy;
        const std::optional<fr::Guid> s_Back =
            WriteSpawnEntrance(s_Swapped.entity, s_Write.entrance, s_WriteHow, s_ReadWhy);

        if (s_Probe) {
            LogIf(true, "blend probe: {}: swap: {} now answers entrance {} (was {}; written with {}; read back {}{}){}",
                  m_Spot, s_Swapped.name, fr::FormatGuid(s_Write.entrance), EntranceText(s_Entrances[s_Write.spawn]),
                  s_WriteHow, EntranceText(s_Back), s_ReadWhy.empty() ? std::string() : ", " + s_ReadWhy,
                  s_Back == s_Write.entrance ? "" : ": DID NOT TAKE");
        }

        if (s_Back != s_Write.entrance) {
            s_Fail("swap", fmt::format("{} did not take entrance {} (reads back {})", s_Swapped.name,
                                       fr::FormatGuid(s_Write.entrance), EntranceText(s_Back)));
            return;
        }
    }

    // Armed: the writes stay, and the clock runs from the first play frame.
    s_Undo.Commit();
    ArmEntry(s_Setpiece, std::move(s_Read.watch), s_Choice.kind == fr::CarrierKind::WithSequence,
             std::move(s_Carrier.introDirectors), s_Requested);

    if (!s_Probe)
        s_Full(fmt::format("BLENDED IN at {} ({}, spot {} of {}, {}); carrier {} (tier {}), path {}", s_SpotName,
                           s_Spot.brick, s_Ordinal, s_M, fr::BlendGradeName(s_Spot.grade), s_Carrier.name,
                           static_cast<int>(s_Choice.kind) + 1, fr::BlendStartPathName(m_Path)));
}

void BlendStart::ArmEntry(ZEntityType** p_Setpiece, std::vector<ZEntityType**> p_Watch, bool p_ThirdTier,
                          std::vector<ZEntityType**> p_IntroDirectors, const std::string& p_Requested) {
    std::sort(p_Watch.begin(), p_Watch.end());
    {
        std::lock_guard s_Lock(m_Mutex);
        m_Setpiece = p_Setpiece;
        m_IntroDirectors = p_ThirdTier ? std::move(p_IntroDirectors) : std::vector<ZEntityType**> {};
        m_Watch = std::move(p_Watch);
        m_Requested = p_Requested;
    }

    m_Clock = fr::BlendStartClock(p_ThirdTier, m_Path);
    m_Armed = true;
    m_EntryPending.store(true, std::memory_order_release);
    m_EventsWanted.store(true, std::memory_order_release);
    m_PinsOn.store(true, std::memory_order_release);
}

void BlendStart::ArmOwnBlend(ZEntitySceneContext* p_Context, const AppliedVariant& p_Variant) {
    if (m_Armed || p_Variant.scene.empty())
        return;

    const std::string s_Option = fr::VariantOptionName(p_Variant.option, p_Variant.full);
    const std::vector<fr::VariantStartBlend> s_Rows = fr::VariantStartBlendsOf(s_Option);

    if (s_Rows.empty() ||
        !fr::IsFreelancerMission(p_Context->m_SceneInitParameters.m_Type.ToStringView(), SceneOf(p_Context)))
        return;

    const std::string s_SceneName = SceneLabelOf(p_Context->m_SceneInitParameters.m_SceneResource.ToStringView());
    std::string s_Requested;
    const std::optional<fr::Guid> s_RequestedId = ReadRequestedEntrance(&s_Requested);

    if (!s_RequestedId) {
        LogTo(fr::topics::Missions, "blend start: {}: {}: entrance {}: no start blend restored", s_SceneName, s_Option,
              s_Requested);
        return;
    }

    // The start 47 gets: the spawn answering the requested entrance now, after every swap. Looked up by the rows' ids
    // (a walk of every entity takes about a second).
    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    const fr::VariantStartBlend* s_Row = nullptr;
    BrickEntity s_Spawn;
    std::string s_Others;

    for (const fr::VariantStartBlend& s_Candidate : s_Rows) {
        const BrickEntity s_At = FindInBricks(s_Bricks, s_Candidate.spawn);
        ZEntityType** const s_HeroSpawn = MateOfClass(s_At.factory, s_At.entity, -1, kSpawnClass, kMaxSpawnMates);
        std::string s_Why = s_At.entity ? "no ZHeroSpawn in it" : "not in the loaded bricks";
        const std::optional<fr::Guid> s_Entrance =
            s_HeroSpawn ? ReadSpawnEntrance(s_HeroSpawn, &s_Why) : std::optional<fr::Guid>();

        if (s_Entrance == s_RequestedId) {
            s_Row = &s_Candidate;
            s_Spawn = s_At;
            break;
        }

        s_Others +=
            fmt::format("{}{} {} ({})", s_Others.empty() ? "" : ", ", s_Candidate.start, IdText(s_Candidate.spawn),
                        s_Entrance ? "answers " + fr::FormatGuid(*s_Entrance) : s_Why);
    }

    if (!s_Row) {
        LogTo(fr::topics::Missions,
              "blend start: {}: {}: 47 doesn't get a start whose own blend the variant breaks: {}", s_SceneName,
              s_Option, s_Others);
        return;
    }

    const std::string s_Start = fmt::format("{} {}", s_Row->start, IdText(s_Row->spawn));
    const std::string s_Name = fmt::format("{} {}", s_Row->name, IdText(s_Row->setpiece));
    const BrickEntity s_Setpiece = FindInBricks(s_Bricks, s_Row->setpiece);

    if (!s_Setpiece.entity) {
        LogTo(fr::topics::Missions,
              "blend start: {}: {}: 47 starts at {}, whose own blend the variant breaks; NOT restored: its setpiece {} "
              "is not in the loaded bricks",
              s_SceneName, s_Option, s_Start, s_Name);
        return;
    }

    // Where he stands before the entry: the spawn, not moved (on both starts it is the setpiece's HIPS position).
    SetpieceRead s_Read = ReadSetpiece(s_Setpiece.entity);
    const std::optional<fr::StartPoint> s_SpawnAt =
        ReadSpawnPoint(MateOfClass(s_Spawn.factory, s_Spawn.entity, -1, kOrientationClass, kMaxSpawnMates));

    if (!s_SpawnAt) {
        LogTo(fr::topics::Missions,
              "blend start: {}: {}: 47 starts at {}, whose own blend the variant breaks; NOT restored: the spawn's "
              "position is unread, so when he stands there can't be told",
              s_SceneName, s_Option, s_Start);
        return;
    }

    // From here on the feature's lines and outcome, whatever the settings and the probes.
    m_Probe = false;
    m_OwnStart = true;
    m_Spot = fmt::format("{} {}", s_SceneName, s_Name);
    m_OutcomeTag = fmt::format("{}: {} at {}", s_SceneName, s_Name, s_Start);
    m_Target = *s_SpawnAt;
    m_Root = s_Read.root ? PointOf(*s_Read.root) : m_Target;
    m_Hips = s_Read.origin ? PointOf(*s_Read.origin) : m_Root;
    m_Pins = fr::BlendSpotEntry(s_Row->name).value_or(fr::kBlendDefaultPins);

    fr::BriefcaseExpectation s_Expect;

    if (m_Expect)
        s_Expect = m_Expect();
    else
        s_Expect.why = "no expectation reader";

    const fr::BlendStartChoice s_Begin =
        fr::ChooseBlendStart(s_Expect.expected, m_Pins, fr::StartDistance(m_Target, m_Root));
    m_Path = s_Begin.path;
    ArmEntry(s_Setpiece.entity, std::move(s_Read.watch), false, {}, s_Requested);
    LogTo(fr::topics::Missions,
          "blend start: {}: {}: 47 starts at {} {}, whose own blend the variant breaks; restoring it at {} in brick "
          "{:016X} (HIPS position {:.2f} m from the spawn); briefcase expected: {} ({}); path {}; nothing moved",
          s_SceneName, s_Option, s_Start, PointText(m_Target), s_Name, s_Setpiece.brick,
          fr::StartDistance(m_Target, m_Hips), fr::BriefcaseExpectedName(s_Expect.expected), s_Expect.why,
          fr::BlendStartPathName(m_Path));
}

void BlendStart::ArrangeSpawnProbe(const TArray<SBrickAllocationInfo>& p_Bricks, const std::string& p_Loaded,
                                   const std::optional<fr::Guid>& p_Requested, const std::string& p_RequestedText,
                                   const AppliedVariant& p_Variant) {
    const bool s_HasVariant = !p_Variant.scene.empty();
    // The option as the start fix is armed with it (Variants.cpp), which fr::KnownSealedSpawns names.
    const std::string s_Option = s_HasVariant ? fr::VariantOptionName(p_Variant.option, p_Variant.full) : std::string();
    const std::string s_Where = fmt::format("{}, {}", SceneLabelOf(p_Loaded),
                                            s_HasVariant ? "map variant " + s_Option : std::string("no map variant"));

    if (!p_Requested) {
        LogIf(true, "spawn probe: {}: the contract's entrance is {}; nothing changed", s_Where, p_RequestedText);
        return;
    }

    WalkStats s_Walk;
    const std::vector<HeroSpawnFound> s_Spawns = FindHeroSpawns(p_Bricks, &s_Walk);
    std::vector<std::optional<fr::Guid>> s_Entrances(s_Spawns.size());
    SpawnProbeWatch s_Watch;
    size_t s_Unread = 0;

    // Read now, after the start fix: it may have re-pointed some.
    for (size_t i = 0; i < s_Spawns.size(); ++i) {
        const HeroSpawnFound& s_Spawn = s_Spawns[i];
        std::string s_Why;
        s_Entrances[i] = ReadSpawnEntrance(s_Spawn.entity, &s_Why);
        s_Unread += s_Entrances[i] ? 0 : 1;

        // The position: the template's Orientation, which 47 starts from; without one, the spawn's own.
        ZEntityType** const s_Orientation =
            MateOfClass(s_Spawn.ownerFactory, s_Spawn.owner, s_Spawn.index, kOrientationClass, kMaxSpawnMates);
        s_Watch.points.push_back(s_Orientation ? s_Orientation : s_Spawn.entity);
        s_Watch.names.push_back(s_Spawn.name);

        fr::HeroSpawnFacts s_Fact;
        s_Fact.entrance = s_Entrances[i];
        s_Fact.where = ReadSpawnPoint(s_Watch.points.back());
        s_Fact.id = s_Spawn.id;
        s_Fact.sealed = fr::FindSealedSpawn(s_Option, s_Spawn.id) != nullptr;
        s_Watch.facts.push_back(s_Fact);
    }

    // One cursor per scene and variant; it moves on even when the swap below fails, so the next load tries another.
    size_t& s_Cursor = m_SpawnCursor[fr::ToLower(p_Loaded) + "|" + s_Option];
    const fr::SpawnTurn s_Turn = fr::NextSpawnInTurn(s_Watch.facts, s_Cursor);
    s_Cursor = s_Turn.nextCursor;

    const auto s_Describe = [&](size_t i) {
        const fr::SealedSpawn* const s_Sealed = fr::FindSealedSpawn(s_Option, s_Spawns[i].id);
        return fmt::format("{} entrance {} at {}{}", s_Spawns[i].name, EntranceText(s_Entrances[i]),
                           PointText(s_Watch.facts[i].where),
                           s_Sealed ? fmt::format(" (closed by the mod: {})", s_Sealed->why) : std::string());
    };
    std::string s_Order;
    std::string s_LeftOut;

    for (size_t n = 0; n < s_Turn.order.size(); ++n)
        s_Order += fmt::format("{}{}. {}", n ? "; " : "", n + 1, s_Describe(s_Turn.order[n]));

    for (size_t i = 0; i < s_Spawns.size(); ++i) {
        if (std::find(s_Turn.order.begin(), s_Turn.order.end(), i) == s_Turn.order.end())
            s_LeftOut += fmt::format("{}{}: {}", s_LeftOut.empty() ? "" : "; ", s_Describe(i),
                                     s_Entrances[i] ? "off the map" : "entrance unread");
    }

    LogIf(true, "spawn probe: {}: {} hero spawns (walk {} entities, {} faults{}), {} in turn: {}; left out: {}",
          s_Where, s_Spawns.size(), s_Walk.visited, s_Walk.faults, s_Walk.capped ? ", capped" : "", s_Turn.order.size(),
          s_Order.empty() ? "none" : s_Order, s_LeftOut.empty() ? "none" : s_LeftOut);

    if (!s_Turn.spawn) {
        LogIf(true, "spawn probe: {}: no hero spawn to start at; nothing changed", s_Where);
        return;
    }

    const size_t s_Picked = *s_Turn.spawn;
    s_Watch.picked = s_Picked;
    s_Watch.tag =
        fmt::format("{}: spawn {} of {}, {}", s_Where, s_Turn.ordinal, s_Turn.order.size(), s_Spawns[s_Picked].name);

    // An unread spawn may answer the requested entrance: after the swap, two spawns could answer it.
    if (s_Unread) {
        LogIf(true,
              "spawn probe: {}: {} spawn entrance(s) could not be read, so another spawn may answer the requested "
              "entrance too; nothing changed",
              s_Watch.tag, s_Unread);
        return;
    }

    const CarrierSwap s_Swap = SwapToCarrier(s_Spawns, s_Entrances, s_Picked, *p_Requested, "spawn probe", s_Watch.tag);

    if (!s_Swap.failed.empty()) {
        LogIf(true, "spawn probe: {}: {}; the start is left as it was", s_Watch.tag, s_Swap.failed);
        return;
    }

    const fr::SealedSpawn* const s_Sealed = fr::FindSealedSpawn(s_Option, s_Spawns[s_Picked].id);
    LogIf(true,
          "spawn probe: {} at {}; {}; requested entrance {}: {}; Starting locations and the blend start probe are "
          "overridden; restart the mission for the next spawn",
          s_Watch.tag, PointText(s_Watch.facts[s_Picked].where),
          s_Sealed ? fmt::format("CLOSED by the mod in normal play: {}", s_Sealed->why) : std::string("not closed"),
          p_RequestedText, s_Swap.writes ? s_Swap.text : std::string("it answers it already; nothing written"));

    m_SpawnWatch = std::move(s_Watch);
}

void BlendStart::StepSpawnProbe(double p_GameSeconds) {
    SpawnProbeWatch& s_Watch = *m_SpawnWatch;

    // Where 47 is first seen in play (an intro can move him before the check); in the sky, he is at the scene's
    // placeholder and has not started yet.
    if (!s_Watch.firstAt) {
        if (ZEntityType** const s_Hero = ReadHeroEntity()) {
            const std::optional<fr::StartPoint> s_At = ReadSpawnPoint(s_Hero);

            if (s_At && s_At->z <= fr::kOffMapHeightMeters) {
                s_Watch.firstAt = s_At;
                s_Watch.firstAfter = s_Watch.played;
            }
        }
    }

    s_Watch.played += p_GameSeconds;

    if (s_Watch.played < fr::kStartCheckPlaySeconds)
        return;

    // Once per load.
    const SpawnProbeWatch s_Done = std::move(s_Watch);
    m_SpawnWatch.reset();

    ZEntityType** const s_Hero = ReadHeroEntity();
    const std::optional<fr::StartPoint> s_At = s_Hero ? ReadSpawnPoint(s_Hero) : std::nullopt;

    if (!s_At) {
        LogIf(true, "spawn probe: {}: after {:.0f} s of play 47's position is unreadable ({})", s_Done.tag,
              s_Done.played, s_Hero ? PositionText(s_Hero) : std::string("no hero entity"));
        return;
    }

    // Read again: a transform may not have been set yet at scene allocation.
    std::vector<fr::HeroSpawnFacts> s_Facts = s_Done.facts;

    for (size_t i = 0; i < s_Facts.size(); ++i) {
        if (const std::optional<fr::StartPoint> s_Now = ReadSpawnPoint(s_Done.points[i]))
            s_Facts[i].where = s_Now;
    }

    const std::optional<fr::StartPoint>& s_Want = s_Facts[s_Done.picked].where;
    const auto s_FromPicked = [&](const fr::StartPoint& p_Point) {
        return s_Want ? fmt::format("{:.1f} m from the picked spawn", fr::StartDistance(p_Point, *s_Want))
                      : std::string("the picked spawn's position is unread");
    };

    fr::StartCheckInput s_Input;
    s_Input.hero = *s_At;
    s_Input.spawns = s_Facts;
    s_Input.answering = s_Done.picked;
    s_Input.firstSeen = s_Done.firstAt;
    const fr::StartCheck s_Check = fr::JudgeStart(s_Input);
    const std::string s_Which = s_Check.spawn == s_Done.picked
                                    ? std::string("the picked spawn")
                                    : fmt::format("{} {} (not the picked one)", s_Done.names[s_Check.spawn],
                                                  PointText(s_Facts[s_Check.spawn].where));
    std::string s_Verdict;

    switch (s_Check.verdict) {
        case fr::StartVerdict::NoSpawnPoint: s_Verdict = "no hero spawn position to compare with"; break;
        case fr::StartVerdict::AtSpawn: s_Verdict = "the nearest spawn is " + s_Which; break;
        case fr::StartVerdict::LeftSpawn:
            s_Verdict = fmt::format("he started at {}, then moved (its intro moved him, or he moved)", s_Which);
            break;
        case fr::StartVerdict::Away: s_Verdict = "he is far from every spawn; where he started is unconfirmed"; break;
        case fr::StartVerdict::Placeholder:
            s_Verdict = "he did NOT start at a spawn (likely the scene's placeholder, in the sky)";
            break;
    }

    LogIf(true, "spawn probe: {}: after {:.0f} s of play 47 is at {}, {}; {}; {}", s_Done.tag, s_Done.played,
          PointText(*s_At), s_FromPicked(*s_At),
          s_Done.firstAt ? fmt::format("first seen at {} after {:.1f} s, {}", PointText(*s_Done.firstAt),
                                       s_Done.firstAfter, s_FromPicked(*s_Done.firstAt))
                         : std::string("his first position in play was not read"),
          s_Verdict);
}

void BlendStart::LogOutcome(const std::string& p_What) {
    if (m_Probe || m_OutcomeLogged)
        return;

    m_OutcomeLogged = true;
    LogTo(fr::topics::Missions, "blend start: {}: {}", m_OutcomeTag, p_What);
}

std::string BlendStart::HeroText(std::optional<fr::StartPoint>* p_At) {
    ZEntityType** const s_Hero = ReadHeroEntity();
    const PositionRead s_Read = s_Hero ? ReadPosition(s_Hero, true) : PositionRead {};
    p_At->reset();

    if (s_Read.at)
        *p_At = fr::StartPoint {s_Read.at->x, s_Read.at->y, s_Read.at->z};

    if (!*p_At)
        return fmt::format("47's position unread ({})", s_Hero ? PositionText(s_Hero) : std::string("no hero entity"));

    return fmt::format("47 at {}, {:.2f} m from the spawn point, {:.2f} m from the setpiece root", PointText(**p_At),
                       fr::StartDistance(**p_At, m_Target), fr::StartDistance(**p_At, m_Root));
}

void BlendStart::OnFrame(double p_GameSeconds) noexcept {
    // The spawn probe's check; on its loads only a start's own blend can be armed too (ArmOwnBlend).
    if (m_SpawnWatch && !Contained(kTag, "spawn probe check", [&] { StepSpawnProbe(p_GameSeconds); }))
        m_SpawnWatch.reset();

    if (!m_Armed || (m_Clock.Done() && !m_Clock.Tracing() && !m_LateWatch))
        return;

    if (!Contained(kTag, "tick", [&] { Step(p_GameSeconds); }))
        m_Armed = false;

    // The feature watches the setpiece's pins no longer once its outcome is logged and the late watch has ended (the
    // probe keeps them for its pin lines).
    if (!m_Probe && m_OutcomeLogged && !m_LateWatch)
        m_PinsOn.store(false, std::memory_order_relaxed);

    // The entry is over once 47's blend state bit shows (the blend hold then sees it itself), or the clock is done
    // (its result or giving up) or stopped.
    if (m_EntryPending.load(std::memory_order_relaxed) && (!m_Armed || m_Clock.Done() || m_BlendBitSeen)) {
        m_EntryPending.store(false, std::memory_order_relaxed);
        LogIf(m_Probe,
              "blend probe: {}: entry over after {:.2f} s of play ({}); the loadout's blend hold now judges 47 by his "
              "state bits",
              m_Spot, m_Played,
              !m_Armed         ? "the probe stopped"
              : m_BlendBitSeen ? "47's blend state bit showed"
                               : "the probe is done");
    }
}

void BlendStart::Step(double p_GameSeconds) {
    m_Played += p_GameSeconds;

    // The feature after the clock's last report, not yet in: only 47's blend state bit and OnEntered are watched,
    // until kBlendSpawnWaitSeconds after the entry started, before the outcome says he did not blend in.
    if (m_LateWatch && m_Clock.Done()) {
        std::optional<uint64_t> s_LateMask;

        if (m_State)
            m_State(&s_LateMask);

        if (s_LateMask && (*s_LateMask & fr::HeroStateBit(fr::kHgsMvDisguiseSafeZone)))
            m_BlendBitSeen = true;

        if (m_BlendBitSeen || m_Entered.load(std::memory_order_relaxed)) {
            LogOutcome(fmt::format("47 blended in after {:.1f} s (late, after the last report)", m_Played));
            m_LateWatch.reset();
        }
        else if (m_Played >= *m_LateWatch) {
            LogOutcome(m_LateOutcome);
            m_LateWatch.reset();
        }

        return;
    }

    std::optional<fr::StartPoint> s_At;
    const std::string s_Hero = HeroText(&s_At);
    std::optional<uint64_t> s_Mask;
    const std::string s_State = m_State ? m_State(&s_Mask) : std::string("no state reader");
    const bool s_Intro = s_Mask && (*s_Mask & fr::HeroStateBit(fr::kHgsInSequence));
    const bool s_Blend = s_Mask && (*s_Mask & fr::HeroStateBit(fr::kHgsMvDisguiseSafeZone));

    if (s_Blend && !m_BlendBitSeen) {
        m_BlendBitSeen = true;
        LogIf(m_Probe,
              "blend probe: {}: 47's state bits say he is in a blend spot (eHGS_MvDisguiseSafeZone) after {:.2f} "
              "s of play{}; {}",
              m_Spot, m_Played,
              m_SignalAt ? fmt::format(", {:.2f} s after the signal", m_Played - *m_SignalAt) : std::string(), s_Hero);
    }

    // OnEntering counts here: it comes as the setpiece starts entering (a condition's OnTrue may do that).
    const bool s_Entered =
        m_Entered.load(std::memory_order_relaxed) || m_BlendBitSeen || m_Entering.load(std::memory_order_relaxed);
    // How the entry went, for the feature's outcome line.
    const auto s_EntryText = [&] {
        return m_Clock.EnteredByConditions() ? std::string("the visibility conditions")
               : m_Clock.Signaled()          ? std::string(fr::BlendSpotEntryPin(m_Pins, m_Clock.Entry()))
                                             : std::string("before the signal");
    };

    // The feature's outcome: in once his blend state bit or the setpiece's OnEntered shows.
    if (m_BlendBitSeen || m_Entered.load(std::memory_order_relaxed))
        LogOutcome(fmt::format("47 blended in after {:.1f} s ({})", m_Played, s_EntryText()));

    // A briefcase in 47's hands: read every frame until the clock is done (a line at each change).
    fr::HeroBriefcaseVerdict s_Case;
    s_Case.why = "not read";

    if (!m_Clock.Done()) {
        if (m_Briefcase)
            s_Case = m_Briefcase();
        else
            s_Case.why = "no briefcase reader";

        if (m_LastBriefcase != s_Case.held) {
            m_LastBriefcase = s_Case.held;
            const bool s_Started = m_Clock.Signaled() || m_Clock.EnteredByConditions();

            if (m_Probe) {
                LogIf(
                    true, "blend probe: {}: briefcase check after {:.2f} s of play: {} ({}); {}", m_Spot, m_Played,
                    fr::HeroBriefcaseName(s_Case.held), s_Case.why,
                    s_Started
                        ? fmt::format("the blend already started ({}); the entry is not changed or re-sent",
                                      m_Clock.EnteredByConditions()
                                          ? std::string("by the visibility conditions")
                                          : fmt::format("{} signaled", fr::BlendSpotEntryPin(m_Pins, m_Clock.Entry())))
                    : s_Case.held == fr::HeroBriefcase::Holding && m_Path == fr::BlendStartPath::NoAnimNow
                        ? fmt::format("UNEXPECTED: no briefcase was expected; logged only, the signal stays {}",
                                      fr::BlendSpotEntryPin(m_Pins, fr::BlendEntry::NoAnim))
                        : fmt::format("path {}: the signal will be {}", fr::BlendStartPathName(m_Path),
                                      fr::BlendSpotEntryPin(m_Pins, fr::ChooseBlendEntry(m_Path, s_Case.held).entry)));
            }
        }
    }

    // The packed items' hand-out, which the signal waits for (read until the signal).
    fr::BlendHandoutFacts s_Handout;
    std::string s_HandoutWhy;

    if (!m_Clock.Signaled() && !m_Clock.Done()) {
        if (m_Handout)
            s_Handout = m_Handout();
        else
            s_HandoutWhy = " (no hand-out reader: taken as nothing packed)";
    }

    // A start's own blend: 47 is there only once he stands at the spawn (he is readable at the scene's placeholder
    // first, for Patient Zero 174 m up).
    const bool s_There = s_At && (!m_OwnStart || fr::StartDistance(*s_At, m_Target) <= fr::kBlendOwnStartReachMeters);
    const fr::BlendStartStep s_Step = m_Clock.Advance(p_GameSeconds, m_SpawnEvent.load(std::memory_order_relaxed),
                                                      s_There, s_Intro, s_Entered, s_Case.held, s_Handout);
    const bool s_Animated = m_Clock.Signaled() && m_Clock.Entry() == fr::BlendEntry::Animated;
    // After the animated entry, the reports say whether the briefcase check still says holding.
    const std::string s_CaseText =
        s_Animated ? fmt::format("; briefcase check now: {} ({})", fr::HeroBriefcaseName(s_Case.held), s_Case.why)
                   : std::string();

    if (s_Step.trace && m_Probe) {
        LogIf(true, "blend probe: {}: trace {:.1f} s of play: eHGS_InSequence {}; {}", m_Spot, m_Played,
              !s_Mask   ? "unread"
              : s_Intro ? "ON"
                        : "off",
              s_Hero);
    }

    if (s_Step.stopIntro) {
        std::vector<ZEntityType**> s_Directors;
        {
            std::lock_guard s_Lock(m_Mutex);
            s_Directors = m_IntroDirectors;
        }

        for (ZEntityType** const s_Director : s_Directors) {
            const uint32_t s_Code = s_Director ? SendInputPin(s_Director, fr::kPinStop) : 0;

            if (m_Probe) {
                LogIf(true,
                      "blend probe: {}: a sequence plays on 47 although the bypass was unhooked ({:.2f} s of play); "
                      "Stop signaled on SequenceDirector {}{}; {}",
                      m_Spot, m_Played, EntityText(s_Director),
                      !s_Director ? " (NOT FOUND: nothing sent)"
                      : s_Code    ? " but it FAULTED " + FaultText(s_Code)
                                  : std::string(),
                      s_Hero);
            }
        }

        if (s_Directors.empty())
            LogIf(m_Probe, "blend probe: {}: a sequence plays on 47 and no SequenceDirector is known to stop", m_Spot);
    }

    if (s_Step.spawned && m_Probe) {
        LogIf(true, "blend probe: {}: 47 spawned ({}) after {:.2f} s of play: {}; state {}; items: {}", m_Spot,
              m_SpawnEvent.load() ? "HeroSpawn_Location came" : "no HeroSpawn_Location; 47 readable", m_Played, s_Hero,
              s_State, m_Inventory ? m_Inventory() : std::string("no inventory reader"));
    }

    if (s_Step.conditions)
        SetVisibilityConditions();

    if (s_Step.enteredByConditions && m_Probe) {
        LogIf(true,
              "blend probe: {}: setting the visibility conditions true entered the setpiece (OnEntering {}, "
              "OnEntered {}, blend state bit {}); no entry input signaled; {}",
              m_Spot, m_Entering.load() ? "came" : "not yet", m_Entered.load() ? "came" : "not yet",
              m_BlendBitSeen ? "seen" : "not seen", s_Hero);
    }

    if (s_Step.handoutWait && m_Probe) {
        LogIf(true,
              "blend probe: {}: the entry signal would go now ({:.2f} s of play); first it waits for the packed "
              "items' hand-out on \"Inventory items\": {}{}. It goes {:.1f} s after the hand-out's OnDone, at once "
              "when 47 holds the briefcase that follows it, and after {:.0f} s at most",
              m_Spot, m_Played, fr::DescribeBlendHandout(s_Handout), s_HandoutWhy, fr::kBlendHandoutSettleSeconds,
              fr::kBlendHandoutWaitSeconds);
    }

    if (s_Step.wait && s_Step.wait != m_LastWait) {
        m_LastWait = s_Step.wait;

        if (m_Probe) {
            LogIf(true,
                  "blend probe: {}: hand-out wait after {:.2f} s ({:.2f} s of play): {}; hand-out: {}; briefcase "
                  "check: {}",
                  m_Spot, m_Clock.HandoutWaited(), m_Played, fr::EntryWaitName(*s_Step.wait),
                  fr::DescribeBlendHandout(s_Handout), fr::HeroBriefcaseName(s_Case.held));
        }
    }

    if (s_Step.signal) {
        // One signal only, whichever entry (a second one handed 47 a second newspaper).
        // The spot's own input for the entry (Stand_Table_Drink: EnterSafeZone_FrenchMartini, its only one).
        const bool s_Anim = s_Step.entry.entry == fr::BlendEntry::Animated;
        const char* const s_PinName = fr::BlendSpotEntryPin(m_Pins, s_Step.entry.entry);
        const uint32_t s_Code = SendInputPin(m_Setpiece, Hash::Crc32(s_PinName));
        m_SignalAt = m_Played;

        // The animated entry is the prompt's EnterSafeZone, which the game fires with 47 at the spot: how far he is.
        std::string s_Reach;

        if (s_Anim && !s_At)
            s_Reach = "; 47's distance to the HIPS position unread";
        else if (s_Anim) {
            const double s_Distance = fr::StartDistance(*s_At, m_Hips);
            s_Reach = s_Distance > fr::kBlendAnimatedEntryReach
                          ? fmt::format("; WARNING: 47 is {:.2f} m from the HIPS position, beyond the prompt's {:.1f} "
                                        "m reach: the animation may start from where he stands",
                                        s_Distance, fr::kBlendAnimatedEntryReach)
                          : fmt::format("; 47 is {:.2f} m from the HIPS position (within the prompt's {:.1f} m reach)",
                                        s_Distance, fr::kBlendAnimatedEntryReach);
        }

        if (!m_Probe) {
            LogTo(fr::topics::Missions, "blend start: {}: {} signaled on the setpiece root (path {}; {}){}",
                  m_OutcomeTag, s_PinName, fr::BlendStartPathName(m_Path), s_Step.entry.why,
                  s_Code ? " but it FAULTED " + FaultText(s_Code) : std::string());
        }

        if (m_Probe) {
            LogIf(true,
                  "blend probe: {}: {} signaled on the setpiece root (once; path {}; {}; briefcase check: {}, {}; "
                  "after {:.2f} s of hand-out wait: {}){}{}; {}",
                  m_Spot, s_PinName, fr::BlendStartPathName(m_Path), s_Step.entry.why,
                  fr::HeroBriefcaseName(s_Case.held), s_Case.why, m_Clock.HandoutWaited(),
                  s_Step.wait ? fr::EntryWaitName(*s_Step.wait) : "no wait",
                  s_Code ? " but it FAULTED " + FaultText(s_Code) : std::string(), s_Reach, s_Hero);
        }
    }

    const std::string s_From = m_Clock.EnteredByConditions()
                                   ? std::string("the conditions")
                                   : fmt::format("the signal ({})", fr::BlendSpotEntryPin(m_Pins, m_Clock.Entry()));

    if (s_Step.report && m_Probe) {
        LogIf(true,
              "blend probe: {}: {:.0f} s after {}: {}; OnEntering {}; OnEntered {}; blend state bit {}; state {}{}",
              m_Spot, *s_Step.report, s_From, s_Hero, m_Entering.load() ? "came" : "not yet",
              m_Entered.load() ? "came" : "not yet", m_BlendBitSeen ? "seen" : "not seen", s_State, s_CaseText);
    }

    if (s_Step.last) {
        const bool s_Pin = m_Entered.load();
        const bool s_In = s_Pin || m_BlendBitSeen;

        // The feature keeps watching for the blend state bit before it says he did not blend in.
        if (!s_In && !m_Probe) {
            m_LateOutcome = fmt::format("47 did NOT blend in (entry: {}; not entered within {:.0f} s); he starts at "
                                        "the spot",
                                        s_EntryText(), fr::kBlendSpawnWaitSeconds);
            m_LateWatch = m_Played - *s_Step.report + fr::kBlendSpawnWaitSeconds;
        }

        if (m_Probe) {
            LogIf(true, "blend probe: {}: {:.0f} s after {}: items: {}", m_Spot, *s_Step.report, s_From,
                  m_Inventory ? m_Inventory() : std::string("no inventory reader"));
            LogIf(true, "blend probe: RESULT {}: {} (path: {}; OnEntering {}, OnEntered {}, blend state bit {}); {}{}",
                  m_Spot,
                  s_In ? "47 ENTERED the blend spot"
                       : fmt::format("47 did NOT enter the blend spot within {:.0f} s; not signaled again{}",
                                     *s_Step.report,
                                     s_Animated ? fmt::format(" (the setpiece root may not forward {})",
                                                              fr::BlendSpotEntryPin(m_Pins, fr::BlendEntry::Animated))
                                                : std::string()),
                  m_Clock.EnteredByConditions()
                      ? std::string("the visibility conditions' SetTrue entered it, no signal")
                      : fmt::format("{} signaled once (path {})", fr::BlendSpotEntryPin(m_Pins, m_Clock.Entry()),
                                    fr::BlendStartPathName(m_Path)),
                  m_Entering.load() ? "came" : "never came", s_Pin ? "came" : "never came",
                  m_BlendBitSeen ? "seen" : "never seen", s_Hero, s_CaseText);
        }

        m_EventsWanted.store(false, std::memory_order_relaxed);
    }

    if (s_Step.giveUp) {
        if (m_Probe) {
            LogIf(true, "blend probe: RESULT {}: gave up: {}; nothing signaled; {}; state {}", m_Spot, *s_Step.giveUp,
                  s_Hero, s_State);
        }

        LogOutcome(s_Step.giveUpKind == fr::BlendGiveUp::SequenceStayed
                       ? "47 did NOT blend in (gave up: a sequence stayed on him for 30 s); he starts at the spot"
                       : "47 did NOT blend in (gave up: 47 never became readable in 30 s); he starts at the spot");
        m_EventsWanted.store(false, std::memory_order_relaxed);
    }
}

void BlendStart::SetVisibilityConditions() {
    // The setpiece instance's condition arrays (aliases onto its helper's ValueBool_OtherConditions_*), each entity
    // once.
    std::string s_Props;
    std::vector<std::pair<ZEntityType**, std::string_view>> s_Conditions;
    size_t s_Null = 0;

    for (const std::string_view s_Name : fr::BlendVisibilityProperties()) {
        const RefArrayRead s_Read = ReadEntityRefArray(m_Setpiece, s_Name);

        if (m_Probe)
            s_Props += fmt::format("{}{} {}", s_Props.empty() ? "" : ", ", s_Name,
                                   s_Read.why.empty() ? fmt::format("{} ref(s)", s_Read.entities.size()) : s_Read.why);

        if (!s_Read.why.empty())
            continue;

        for (ZEntityType** const s_Entity : s_Read.entities) {
            if (!s_Entity) {
                ++s_Null;
                continue;
            }

            const bool s_Seen = std::any_of(s_Conditions.begin(), s_Conditions.end(),
                                            [&](const auto& p_Known) { return p_Known.first == s_Entity; });

            if (!s_Seen)
                s_Conditions.emplace_back(s_Entity, s_Name);
        }
    }

    LogIf(m_Probe, "blend probe: {}: visibility conditions on the setpiece root: {}; {} distinct entit{}{}", m_Spot,
          s_Props, s_Conditions.size(), s_Conditions.size() == 1 ? "y" : "ies",
          s_Null ? fmt::format(", {} empty reference(s)", s_Null) : std::string());

    for (const auto& [s_Entity, s_Property] : s_Conditions) {
        std::string s_Class;
        uint64_t s_Id = 0;
        const uint32_t s_ClassCode = ReadEntityClassName(s_Entity, s_Class, &s_Id);
        // The names and values are read for the probe's lines only.
        const std::string s_Name = m_Probe ? NameOf(s_Entity) : std::string();

        if (s_ClassCode || !fr::BlendConditionTakesSetTrue(s_Class)) {
            if (m_Probe)
                LogIf(true,
                      "blend probe: {}: visibility condition {} (from {}) is {}, not a ValueBool taking SetTrue; "
                      "skipped (value {})",
                      m_Spot, s_Name, s_Property,
                      s_ClassCode ? "unreadable (" + FaultText(s_ClassCode) + ")"
                                  : (s_Class.empty() ? std::string("of no known class") : "a " + s_Class),
                      BoolValueText(s_Entity));

            continue;
        }

        const std::string s_Before = m_Probe ? BoolValueText(s_Entity) : std::string();
        const uint32_t s_Code = SendInputPin(s_Entity, fr::kPinSetTrue);

        if (m_Probe)
            LogIf(true, "blend probe: visibility condition {} SetTrue (was {}; now {}){}; {} (from {})", s_Name,
                  s_Before, BoolValueText(s_Entity), s_Code ? " but it FAULTED " + FaultText(s_Code) : std::string(),
                  m_Spot, s_Property);
    }
}

void BlendStart::OnEvent(uint32_t p_EventIndex, const EventText& p_Event) noexcept {
    if (!EventsWanted())
        return;

    Contained(kTag, "sent event", [&] {
        const std::optional<std::string_view> s_Json = p_Event.Json();

        if (!s_Json)
            return;

        const std::string_view s_Text = *s_Json;

        if (fr::JsonEventName(s_Text) != "HeroSpawn_Location")
            return;

        m_SpawnEvent.store(true, std::memory_order_relaxed);
        static constexpr std::array<std::string_view, 1> kParts {"RepositoryId"};
        const std::vector<fr::JsonScalar> s_Scalars = fr::JsonScalarsWithKeyContaining(s_Text, kParts);
        std::string_view s_Value = s_Scalars.empty() ? std::string_view() : s_Scalars.front().value;

        if (s_Value.size() >= 2 && s_Value.front() == '"' && s_Value.back() == '"')
            s_Value = s_Value.substr(1, s_Value.size() - 2);

        std::lock_guard s_Lock(m_Mutex);
        LogIf(On(), "blend probe: HeroSpawn_Location #{}: the game reports entrance {} (requested {})", p_EventIndex,
              s_Value.empty() ? std::string_view("<none>") : s_Value, m_Requested);
    });
}

bool BlendStart::OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& /*p_Data*/) noexcept {
    const std::string_view s_Pin = PinName(p_PinId);

    if (s_Pin.empty() || !p_Entity.m_pObj)
        return false;

    Contained(kTag, "output pin", [&] {
        bool s_Root = false;
        {
            std::lock_guard s_Lock(m_Mutex);

            if (!std::binary_search(m_Watch.begin(), m_Watch.end(), p_Entity.m_pObj))
                return;

            s_Root = p_Entity.m_pObj == m_Setpiece;
        }

        if (p_PinId == fr::kPinOnEntered)
            m_Entered.store(true, std::memory_order_relaxed);

        if (p_PinId == fr::kPinOnEntering)
            m_Entering.store(true, std::memory_order_relaxed);

        if (m_PinLines.fetch_add(1, std::memory_order_relaxed) < kMaxPinLines)
            if (On()) {
                LogIf(true, "blend probe: setpiece pin {} from {}{}", s_Pin, EntityText(p_Entity.m_pObj),
                      s_Root ? " (the setpiece root)" : "");
            }
    });

    return false;
}
