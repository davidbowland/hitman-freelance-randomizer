// Door lock shuffle (see DoorLockShuffle.h). Every raw engine read and write
// follows the guard pattern in Guard.h.

#include "DoorLockShuffle.h"

#include "SceneKinds.h" // mild scenes, showdowns, mission brick
#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "RandomizerPinIds.h"
#include "Scene.h"
#include "SceneOf.h"

#include <Glacier/ZResourceID.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <unordered_map>

namespace {

constexpr const char* kSingleDoorClass = "ZHM5SingleDoor2";
constexpr const char* kDoubleDoorClass = "ZHM5DoubleDoor2";
constexpr size_t kMaxSampleLines = 6; // per kind of unreadable door
constexpr size_t kMaxChildrenPerPart = 8;

constexpr std::string_view kTag = "door locks";

using Door = DoorLockShuffle::Door;

// Where an entity's m_bValue byte lives (the entity itself, else the first
// listed child that has it), or why not.
struct BoolSlot {
    uintptr_t address = 0;
    ZEntityType** entity = nullptr; // the entity that holds it
    std::string why;                // empty when found
};

BoolSlot FindBoolSlot(ZEntityType** p_Entity, const std::vector<ZEntityType**>* p_Children) {
    BoolSlot s_Out;

    if (!p_Entity) {
        s_Out.why = "no entity";
        return s_Out;
    }

    const auto s_Try = [&](ZEntityType** p_Candidate) -> bool {
        const PropertyLocation s_Location = LocateProperty(p_Candidate, "m_bValue");

        switch (s_Location.status) {
            case PropertyLocation::Status::Ok:
                if (s_Location.typeSize != 1) {
                    s_Out.why =
                        fmt::format("m_bValue is {} ({} bytes)",
                                    s_Location.typeName[0] ? s_Location.typeName : "<unknown>", s_Location.typeSize);
                    return false;
                }

                s_Out.address = s_Location.address;
                s_Out.entity = p_Candidate;
                s_Out.why.clear();
                return true;
            case PropertyLocation::Status::Missing: s_Out.why = "no m_bValue"; return false;
            case PropertyLocation::Status::HasGetter: s_Out.why = "m_bValue has a getter"; return false;
            case PropertyLocation::Status::Fault:
                s_Out.why = "m_bValue " + FaultText(s_Location.faultCode);
                return false;
        }

        return false;
    };

    if (s_Try(p_Entity))
        return s_Out;

    if (p_Children) {
        const std::string s_Own = s_Out.why;

        for (ZEntityType** s_Child : *p_Children) {
            if (s_Try(s_Child))
                return s_Out;
        }

        s_Out.why = s_Own + " (nor its children)";
    }

    return s_Out;
}

std::optional<bool> ReadSlot(uintptr_t p_Address, std::string* p_Why) {
    uint8_t s_Byte = 0;

    if (const uint32_t s_Code = ReadEngineBytes(p_Address, &s_Byte, 1)) {
        if (p_Why)
            *p_Why = FaultText(s_Code);
        return std::nullopt;
    }

    if (s_Byte > 1) {
        if (p_Why)
            *p_Why = fmt::format("m_bValue holds {}", s_Byte);
        return std::nullopt;
    }

    return s_Byte != 0;
}

std::optional<int32_t> ReadInt32(ZEntityType** p_Entity, std::string_view p_Name) {
    const RawRead32 s_Read = ReadPropertyRaw32(ZEntityRef(p_Entity), p_Name);

    if (s_Read.status != RawRead32::Status::Ok)
        return std::nullopt;

    return static_cast<int32_t>(s_Read.bits);
}

// The template id is shared by every door of a template; the entity pointer
// is unique in a load, and the position finds the door in the level.
std::string DoorLine(const Door& p_Door) {
    return fmt::format("{} {} @{:X} {} (brick {:016X})", p_Door.doubleDoor ? "double door" : "door", IdText(p_Door.id),
                       reinterpret_cast<uintptr_t>(p_Door.entity), PositionText(p_Door.entity), p_Door.brickRid);
}

std::string BoolText(const std::optional<bool>& p_Value) {
    return p_Value ? (*p_Value ? "yes" : "no") : "?";
}

// Sets one door's lock to p_Value: the door's LockDoor / UnlockDoor pin
// first, then the value if the pin did not take. Returns how, or empty.
std::optional<std::string> SetLock(const Door& p_Door, bool p_Value) {
    const BoolSlot s_Slot = FindBoolSlot(p_Door.lock, nullptr);

    if (!s_Slot.address)
        return std::nullopt;

    if (const uint32_t s_Code = SendInputPin(p_Door.entity, p_Value ? fr::kPinLockDoor : fr::kPinUnlockDoor))
        Log("door locks: {} pin {} {}", DoorLine(p_Door), p_Value ? "LockDoor" : "UnlockDoor", FaultText(s_Code));

    if (ReadSlot(s_Slot.address, nullptr) == std::optional<bool>(p_Value))
        return std::string("pin");

    const uint8_t s_Byte = p_Value ? 1 : 0;

    if (!WriteEngineBytes(s_Slot.address, &s_Byte, 1) &&
        ReadSlot(s_Slot.address, nullptr) == std::optional<bool>(p_Value))
        return std::string("pin had no effect on the value; value written");

    return std::nullopt;
}

} // namespace

void DoorLockShuffle::Configure(bool p_On, double p_ShareMin, double p_ShareMax) {
    m_On = p_On;
    m_Shares = fr::ClampDoorLockShares(p_ShareMin, p_ShareMax);
}

void DoorLockShuffle::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                                     const std::optional<fr::SeedResolution>& p_Seed) noexcept {
    if (m_On)
        Contained(kTag, "loading stage", [&] { LoadingStage(p_Stage, p_Context, p_Seed); });
}

void DoorLockShuffle::OnSceneClear() noexcept {
    if (m_Watched > 0) {
        Contained(kTag, "reopening summary", [&] {
            LogTo(
                fr::LogTopic::DoorLocks,
                "door locks: {}: reopening: {} doors this mod locked were watched; {} opened and unlocked for the rest "
                "of the mission, {} opened already unlocked, {} could not be unlocked, {} never seen open (still "
                "locked)",
                m_Scene, m_Watched, m_Reopened, m_OpenedUnlocked, m_ReopenFailed, m_Watch.size());
        });
    }

    m_Watch.clear();
    m_WatchClock.Reset();
    m_PlayingSeconds = 0.0;
    m_Watched = 0;
    m_Reopened = 0;
    m_OpenedUnlocked = 0;
    m_ReopenFailed = 0;
    m_Done = false;
    m_Doors.clear();
    m_Pending.clear();
    m_Written.clear();
    m_Scene.clear();
}

void DoorLockShuffle::LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                                   const std::optional<fr::SeedResolution>& p_Seed) {
    if (!p_Context)
        return;

    const char* s_Stage = nullptr;

    switch (p_Stage) {
        case ESceneLoadingStage::eLoading_AssetsLoaded: OnSceneClear(); return;
        case ESceneLoadingStage::eLoading_SceneAllocated: s_Stage = "eLoading_SceneAllocated"; break;
        // Only when the bricks had no doors at eLoading_SceneAllocated.
        case ESceneLoadingStage::eLoading_SceneStarted: s_Stage = "eLoading_SceneStarted"; break;
        case ESceneLoadingStage::eLoading_ScenePlaying:
            if (!m_Doors.empty()) {
                Contained(kTag, "pins", [&] { ApplyPins(); });

                if (!m_Written.empty())
                    Contained(kTag, "scene playing check", [&] { CheckAtPlaying(); });
            }
            return;
        default: return;
    }

    if (m_Done)
        return;

    const std::string s_Scene =
        SceneOf(p_Context); // a full variant (Landslide, The Author) counts as its contract's scene
    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();

    if (!fr::IsFreelancerMission(s_Type, s_Scene) ||
        (!fr::IsMildMissionScene(s_Scene) && !fr::IsShowdownScene(s_Scene))) {
        m_Done = true;
        return;
    }

    m_Done = Run(p_Context, p_Seed, s_Stage);
}

bool DoorLockShuffle::Run(ZEntitySceneContext* p_Context, const std::optional<fr::SeedResolution>& p_Seed,
                          const char* p_Stage) {
    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    const std::string s_Scene = SceneOf(p_Context);
    const bool s_LastChance = std::string_view(p_Stage) == "eLoading_SceneStarted";

    // One walk: the doors, the DoorLogic parts by parent, and other classes named like doors.
    const auto s_Start = std::chrono::steady_clock::now();
    std::vector<Door> s_Doors;

    struct Parts {
        ZEntityType** locked = nullptr;
        ZEntityType** lockpick = nullptr;
        ZEntityType** crowbar = nullptr;
    };

    std::unordered_map<ZEntityType**, Parts> s_Logic;                     // DoorLogic instance -> parts
    std::unordered_map<ZEntityType**, ZEntityType**> s_PartLogic;         // part (or a part's child) -> DoorLogic
    std::unordered_map<ZEntityType**, std::vector<ZEntityType**>> s_Kids; // part -> its children
    std::string s_Class;
    size_t s_ClassFaults = 0;

    const WalkStats s_Walk = VisitAllEntities(s_Bricks, [&](const VisitedEntity& p_Visit) {
        uint64_t s_Id = 0;

        if (ReadEntityClassName(p_Visit.entity, s_Class, &s_Id)) {
            ++s_ClassFaults;
            return false;
        }

        // A part's child: a template instance's inner value entity.
        if (p_Visit.parent) {
            const auto s_Part = s_Kids.find(p_Visit.parent);

            if (s_Part != s_Kids.end() && s_Part->second.size() < kMaxChildrenPerPart) {
                s_Part->second.push_back(p_Visit.entity);
                s_PartLogic.emplace(p_Visit.entity, s_PartLogic[p_Visit.parent]);
            }
        }

        if (s_Id == fr::kDoorLogicLockedId || s_Id == fr::kDoorLogicCanLockpickId ||
            s_Id == fr::kDoorLogicCanCrowbarId) {
            if (p_Visit.parent) {
                Parts& s_Parts = s_Logic[p_Visit.parent];
                (s_Id == fr::kDoorLogicLockedId        ? s_Parts.locked
                 : s_Id == fr::kDoorLogicCanLockpickId ? s_Parts.lockpick
                                                       : s_Parts.crowbar) = p_Visit.entity;
                s_PartLogic[p_Visit.entity] = p_Visit.parent;
                s_Kids.try_emplace(p_Visit.entity);
            }
        }

        const bool s_Single = s_Class == kSingleDoorClass;

        if (s_Single || s_Class == kDoubleDoorClass) {
            Door s_Door;
            s_Door.entity = p_Visit.entity;
            s_Door.id = s_Id;
            s_Door.brickRid = p_Visit.brickRid;
            s_Door.doubleDoor = !s_Single;
            s_Doors.push_back(std::move(s_Door));
            return true;
        }

        return false;
    });
    const double s_Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count();

    if (s_Walk.visited == 0 || s_Doors.empty()) {
        if (!s_LastChance) {
            LogTo(fr::LogTopic::DoorLocks,
                  "door locks: {} at {}: {} entities, no doors yet; tried again at eLoading_SceneStarted", s_Scene,
                  p_Stage, s_Walk.visited);
            return false;
        }
    }

    // Each door's state.
    std::map<std::string, size_t> s_Whys;

    for (Door& s_Door : s_Doors) {
        const RefRead s_Lock = ReadEntityRefProperty(s_Door.entity, "m_rDoorLocked");

        if (!s_Lock.entity) {
            s_Door.why = "m_rDoorLocked: " + (s_Lock.why.empty() ? std::string("empty") : s_Lock.why);
        }
        else {
            s_Door.lock = s_Lock.entity;
            uint64_t s_LockId = 0;
            std::string s_LockClass;

            if (ReadEntityClassName(s_Lock.entity, s_LockClass, &s_LockId))
                s_LockClass = "<fault>";

            const auto s_KidsIt = s_Kids.find(s_Lock.entity);
            const BoolSlot s_Slot = FindBoolSlot(s_Lock.entity, s_KidsIt == s_Kids.end() ? nullptr : &s_KidsIt->second);

            if (s_Slot.address)
                s_Door.locked = ReadSlot(s_Slot.address, &s_Door.why);
            else
                s_Door.why = "lock: " + s_Slot.why;

            // Its DoorLogic's lockpick and crowbar flags.
            const auto s_LogicIt = s_PartLogic.find(s_Lock.entity);

            if (s_LogicIt == s_PartLogic.end()) {
                if (s_Door.why.empty())
                    s_Door.why = fmt::format("lock entity {} ({}) is not a known DoorLogic part", IdText(s_LockId),
                                             s_LockClass.empty() ? "<no class>" : s_LockClass);
            }
            else {
                const Parts& s_Parts = s_Logic[s_LogicIt->second];
                s_Door.lockpick = s_Parts.lockpick;

                for (auto [s_Entity, s_Out] : {std::pair {s_Parts.lockpick, &s_Door.lockpickable},
                                               std::pair {s_Parts.crowbar, &s_Door.crowbarable}}) {
                    if (!s_Entity)
                        continue;

                    const auto s_It = s_Kids.find(s_Entity);
                    const BoolSlot s_Flag = FindBoolSlot(s_Entity, s_It == s_Kids.end() ? nullptr : &s_It->second);

                    if (s_Flag.address)
                        *s_Out = ReadSlot(s_Flag.address, nullptr);
                }

                if (!s_Door.lockpickable && s_Door.why.empty())
                    s_Door.why = s_Parts.lockpick ? "lockpick flag unreadable" : "no lockpick flag in its DoorLogic";
            }
        }

        const RefRead s_Open = ReadEntityRefProperty(s_Door.entity, "m_rDoorOpen");

        if (s_Open.entity) {
            s_Door.openValue = s_Open.entity;
            const BoolSlot s_Slot = FindBoolSlot(s_Open.entity, nullptr);

            if (s_Slot.address)
                s_Door.open = ReadSlot(s_Slot.address, nullptr);
        }

        s_Door.initialState = ReadInt32(s_Door.entity, "m_InitialState");
        s_Door.openMode = ReadInt32(s_Door.entity, "m_OpenMode");

        if (!s_Door.why.empty())
            ++s_Whys[s_Door.why];
    }

    // The mission brick (its doors are Freelancer's own setpieces).
    const auto s_BrickPath = MissionBrickOf(s_Scene); // a full variant's own (SceneOf.h)
    uint64_t s_MissionRid = 0;
    bool s_MissionLoaded = false;

    if (s_BrickPath) {
        s_MissionRid = ZRuntimeResourceID::FromString(fmt::format("[{}].pc_entitytype", *s_BrickPath)).GetID();

        for (size_t i = 0; i < s_Bricks.size(); ++i)
            s_MissionLoaded = s_MissionLoaded || s_Bricks[i].m_RuntimeResourceID.GetID() == s_MissionRid;
    }

    // The plan.
    std::vector<fr::DoorInput> s_Input;
    s_Input.reserve(s_Doors.size());

    for (const Door& s_Door : s_Doors) {
        fr::DoorInput s_In;
        s_In.handle = reinterpret_cast<uint64_t>(s_Door.entity);
        s_In.lockHandle = reinterpret_cast<uint64_t>(s_Door.lock);
        s_In.brickRid = s_Door.brickRid;
        s_In.entityId = s_Door.id;
        s_In.locked = s_Door.locked;
        s_In.lockpickable = s_Door.lockpickable;

        if (s_Door.open)
            s_In.closed = !*s_Door.open;
        else if (s_Door.initialState)
            s_In.closed = *s_Door.initialState == 0; // IS_CLOSED

        s_In.openMode = s_Door.openMode;
        s_Input.push_back(s_In);
    }

    const bool s_SeedKnown = p_Seed && p_Seed->source != fr::SeedSource::Fallback && p_Seed->seed != 0;
    const int32_t s_Seed = s_SeedKnown ? p_Seed->seed : 0;
    const double s_Share = s_SeedKnown ? fr::DrawDoorLockShare(s_Seed, s_Scene, m_Shares) : 0.0;
    const fr::DoorPlan s_Plan = fr::PlanDoorLocks(s_Seed, s_Scene, s_Input, s_MissionRid, s_Share);

    const auto s_Join = [](const auto& p_Map, auto&& p_Format, size_t p_Max) {
        std::string s_Text;
        size_t s_N = 0;

        for (const auto& s_Entry : p_Map) {
            if (s_N++ == p_Max) {
                s_Text += fmt::format(", +{} more", p_Map.size() - p_Max);
                break;
            }

            s_Text += (s_Text.empty() ? "" : ", ") + p_Format(s_Entry);
        }

        return s_Text.empty() ? std::string("none") : s_Text;
    };

    if (!s_Whys.empty())
        LogTo(fr::LogTopic::DoorLocks, "door locks: {}: doors left out, unreadable: {}", s_Scene,
              s_Join(
                  s_Whys, [](const auto& e) { return fmt::format("\"{}\" x{}", e.first, e.second); }, kMaxSampleLines));

    std::string s_Rejected = s_Join(
        s_Plan.rejected, [](const auto& e) { return fmt::format("{} {}", fr::DoorRejectName(e.first), e.second); }, 16);
    std::string s_Tiers = s_Join(
        s_Plan.movesByTier, [](const auto& e) { return fmt::format("{} {}", fr::DoorTierName(e.first), e.second); }, 4);

    // The door lock swap's plan (why nothing moves, when nothing does).
    LogTo(fr::LogTopic::DoorLocks,
          "door locks: {} at {}: {} doors (walk {} entities, {} class faults, {:.1f} ms); {} eligible "
          "(locked {}, unlocked {}); rejected: {}; untouched locked {}; share {:.3f} (random in [{}, {}]) -> "
          "wanted {}{}, "
          "moving {} ({})",
          s_Scene, p_Stage, s_Doors.size(), s_Walk.visited, s_ClassFaults, s_Ms, s_Plan.eligible, s_Plan.eligibleLocked,
          s_Plan.eligibleUnlocked, s_Rejected, s_Plan.untouchedLocked, s_Plan.share, m_Shares.min, m_Shares.max,
          s_Plan.wanted, s_Plan.capped ? " (capped by unlocked doors)" : "", s_Plan.moves.size(), s_Tiers);

    m_Scene = s_Scene;
    m_Doors = std::move(s_Doors);

    const auto s_Untouched = [&](const std::string& p_Why) {
        LogTo(fr::LogTopic::DoorLocks, "door locks: {} at {}: {}; doors left as they are", s_Scene, p_Stage, p_Why);
        return true;
    };

    if (!s_SeedKnown)
        return s_Untouched(
            p_Seed ? fmt::format("seed {} ({}) is unknown", p_Seed->seed, fr::SeedSourceName(p_Seed->source))
                   : std::string("no seed resolved for this mission"));

    if (s_Walk.capped)
        return s_Untouched("the walk stopped at its cap, so some doors were not seen");

    if (!s_BrickPath)
        return s_Untouched("no mission brick path");

    if (!s_MissionLoaded)
        return s_Untouched(fmt::format("mission brick {} not loaded", *s_BrickPath));

    // Not rebuilt since this mod wrote it: leave it alone.
    if (!m_LastWritten.empty()) {
        std::map<ZEntityType**, const Door*> s_ByEntity;

        for (const Door& s_Door : m_Doors)
            s_ByEntity.emplace(s_Door.entity, &s_Door);

        size_t s_Holding = 0;

        for (const Written& s_Written : m_LastWritten) {
            const auto s_It = s_ByEntity.find(s_Written.door);
            s_Holding += s_It != s_ByEntity.end() && s_It->second->lock == s_Written.lock &&
                                 s_It->second->locked == s_Written.value
                             ? 1
                             : 0;
        }

        if (s_Holding == m_LastWritten.size()) {
            // Its locked doors are still the mod's: watch them again.
            for (const Written& s_Written : m_LastWritten) {
                if (s_Written.value)
                    Watch(static_cast<size_t>(s_ByEntity[s_Written.door] - m_Doors.data()));
            }

            LogWatching();
            return s_Untouched(fmt::format("all {} doors this mod changed at an earlier load still hold what it wrote "
                                           "(the scene was not rebuilt)",
                                           s_Holding));
        }
    }

    m_LastWritten.clear();

    if (s_Plan.moves.empty())
        return s_Untouched("nothing to move");

    // One line for the plan; each pair gets its own "door locks move" line when it is applied.
    size_t s_SameBrick = 0;
    size_t s_UnlockCrowbar = 0;
    size_t s_LockCrowbar = 0;
    size_t s_CrowbarUnknown = 0;

    for (const fr::DoorMove& s_Move : s_Plan.moves) {
        const Door& s_From = m_Doors[s_Move.unlock];
        const Door& s_To = m_Doors[s_Move.lock];
        s_SameBrick += s_Move.tier == fr::DoorTier::Brick ? 1 : 0;
        s_UnlockCrowbar += s_From.crowbarable.value_or(false) ? 1 : 0;
        s_LockCrowbar += s_To.crowbarable.value_or(false) ? 1 : 0;
        s_CrowbarUnknown += (s_From.crowbarable ? 0 : 1) + (s_To.crowbarable ? 0 : 1);
    }

    LogTo(fr::LogTopic::DoorLocks,
          "door locks plan: {} pairs ({} same brick, {} other brick; crowbarable: {} of the doors to unlock, {} of the "
          "doors to lock{})",
          s_Plan.moves.size(), s_SameBrick, s_Plan.moves.size() - s_SameBrick, s_UnlockCrowbar, s_LockCrowbar,
          s_CrowbarUnknown ? fmt::format(", {} doors unknown", s_CrowbarUnknown) : std::string());

    m_Pending = s_Plan.moves;
    LogTo(fr::LogTopic::DoorLocks,
          "door locks: {} moves wait for the scene to start playing (pins UnlockDoor / LockDoor)", m_Pending.size());
    return true;
}

void DoorLockShuffle::ApplyPins() {
    if (m_Pending.empty())
        return;

    const std::vector<fr::DoorMove> s_Moves = std::move(m_Pending);
    m_Pending.clear();

    size_t s_ByPin = 0;
    size_t s_ByValue = 0;
    size_t s_Failed = 0;
    size_t s_Before = 0;

    for (const Door& s_Door : m_Doors) {
        const BoolSlot s_Slot = FindBoolSlot(s_Door.lock, nullptr);
        s_Before += s_Slot.address && ReadSlot(s_Slot.address, nullptr).value_or(false) ? 1 : 0;
    }

    for (const fr::DoorMove& s_Move : s_Moves) {
        const Door& s_From = m_Doors[s_Move.unlock];
        const Door& s_To = m_Doors[s_Move.lock];
        const BoolSlot s_FromSlot = FindBoolSlot(s_From.lock, nullptr);
        const BoolSlot s_ToSlot = FindBoolSlot(s_To.lock, nullptr);

        // The level may have changed a lock since the walk: then the pair stays as it is.
        if (!s_FromSlot.address || !s_ToSlot.address ||
            ReadSlot(s_FromSlot.address, nullptr) != std::optional<bool>(true) ||
            ReadSlot(s_ToSlot.address, nullptr) != std::optional<bool>(false)) {
            ++s_Failed;
            LogTo(fr::LogTopic::DoorLocks,
                  "door locks: pair {} / {}: lock state changed since the walk (now {} / {}); skipped",
                  DoorLine(s_From), DoorLine(s_To),
                  BoolText(s_FromSlot.address ? ReadSlot(s_FromSlot.address, nullptr) : std::nullopt),
                  BoolText(s_ToSlot.address ? ReadSlot(s_ToSlot.address, nullptr) : std::nullopt));
            continue;
        }

        const auto s_Unlocked = SetLock(s_From, false);

        if (!s_Unlocked) {
            ++s_Failed;
            LogTo(fr::LogTopic::DoorLocks, "door locks: pair {} / {}: could not unlock the first; pair skipped",
                  DoorLine(s_From), DoorLine(s_To));
            continue;
        }

        const auto s_LockedHow = SetLock(s_To, true);

        if (!s_LockedHow) {
            // Keep the count: lock the first again.
            const auto s_Back = SetLock(s_From, true);
            ++s_Failed;
            LogTo(fr::LogTopic::DoorLocks, "door locks: pair {} / {}: could not lock the second; first {}",
                  DoorLine(s_From), DoorLine(s_To),
                  s_Back ? "locked again (" + *s_Back + ")" : std::string("NOT locked again: one locked door fewer"));
            continue;
        }

        for (const std::string* s_How : {&*s_Unlocked, &*s_LockedHow})
            (*s_How == "pin" ? s_ByPin : s_ByValue)++;

        m_Written.push_back(s_Move.unlock);
        m_Written.push_back(s_Move.lock);
        Watch(s_Move.lock);
        m_LastWritten.push_back({s_From.entity, s_From.lock, false});
        m_LastWritten.push_back({s_To.entity, s_To.lock, true});
        LogTo(fr::LogTopic::DoorLocks, "door locks move: unlocked {} ({}), locked {} ({})", DoorLine(s_From),
              *s_Unlocked, DoorLine(s_To), *s_LockedHow);
    }

    size_t s_After = 0;

    for (const Door& s_Door : m_Doors) {
        const BoolSlot s_Slot = FindBoolSlot(s_Door.lock, nullptr);
        s_After += s_Slot.address && ReadSlot(s_Slot.address, nullptr).value_or(false) ? 1 : 0;
    }

    LogTo(
        fr::LogTopic::DoorLocks,
        "door locks: {} at scene playing: {} pairs moved ({} doors set by pin, {} by value), {} pairs skipped; locked "
        "doors {} before, {} after",
        m_Scene, s_Moves.size() - s_Failed, s_ByPin, s_ByValue, s_Failed, s_Before, s_After);
    LogWatching();
}

void DoorLockShuffle::CheckAtPlaying() {
    // Whether this load's written values held.
    const std::set<size_t> s_Written(m_Written.begin(), m_Written.end());
    size_t s_Held = 0;

    for (const size_t i : s_Written) {
        const Door& s_Door = m_Doors[i];
        const BoolSlot s_Slot = FindBoolSlot(s_Door.lock, nullptr);
        const std::optional<bool> s_Now = s_Slot.address ? ReadSlot(s_Slot.address, nullptr) : std::nullopt;
        s_Held += s_Now && s_Door.locked && *s_Now != *s_Door.locked ? 1 : 0;
    }

    LogTo(fr::LogTopic::DoorLocks, "door locks: {} at scene playing: {} of {} changed doors hold the mod's value",
          m_Scene, s_Held, s_Written.size());
}

void DoorLockShuffle::Watch(size_t p_Door) {
    const Door& s_Door = m_Doors[p_Door];
    const BoolSlot s_Open = FindBoolSlot(s_Door.openValue, nullptr);
    const BoolSlot s_Lock = FindBoolSlot(s_Door.lock, nullptr);

    if (!s_Open.address || !s_Lock.address) {
        LogTo(fr::LogTopic::DoorLocks, "door locks: {} not watched ({}): it stays locked until lockpicked",
              DoorLine(s_Door), !s_Open.address ? "open state: " + s_Open.why : "lock: " + s_Lock.why);
        return;
    }

    m_Watch.push_back({p_Door, s_Open.address, s_Lock.address});
    ++m_Watched;
}

void DoorLockShuffle::LogWatching() {
    if (!m_Watch.empty())
        LogTo(fr::LogTopic::DoorLocks,
              "door locks: watching {} doors this mod locked: each unlocks for the rest of the mission once seen open",
              m_Watch.size());
}

void DoorLockShuffle::Tick(double p_Seconds) noexcept {
    if (m_Watch.empty())
        return;

    if (std::isfinite(p_Seconds) && p_Seconds > 0.0)
        m_PlayingSeconds += p_Seconds;

    if (!m_WatchClock.Due(p_Seconds))
        return;

    Contained(kTag, "reopen watch", [&] {
        try {
            PollWatch();
        }
        catch (...) {
            // Not every quarter second: the doors still watched stay locked.
            m_Watch.clear();
            throw;
        }
    });
}

void DoorLockShuffle::PollWatch() {
    std::vector<fr::DoorWatchRead> s_Reads;
    s_Reads.reserve(m_Watch.size());

    for (const Watched& s_Watched : m_Watch)
        s_Reads.push_back({ReadSlot(s_Watched.openSlot, nullptr), ReadSlot(s_Watched.lockSlot, nullptr)});

    const std::vector<fr::DoorWatchAction> s_Actions = fr::DecideWatchedDoors(s_Reads);
    std::vector<Watched> s_Keep;

    for (size_t i = 0; i < m_Watch.size(); ++i) {
        const Door& s_Door = m_Doors[m_Watch[i].door];

        switch (s_Actions[i]) {
            case fr::DoorWatchAction::Keep: s_Keep.push_back(m_Watch[i]); break;
            case fr::DoorWatchAction::Drop:
                ++m_OpenedUnlocked;
                LogTo(fr::LogTopic::DoorLocks,
                      "door locks: {} opened {:.1f} s into the mission, already unlocked (lockpick, key or the level); "
                      "no "
                      "longer watched",
                      DoorLine(s_Door), m_PlayingSeconds);
                break;
            case fr::DoorWatchAction::Unlock: {
                const auto s_How = SetLock(s_Door, false);

                if (!s_How) {
                    ++m_ReopenFailed;
                    LogTo(fr::LogTopic::DoorLocks,
                          "door locks: {} opened {:.1f} s into the mission; could NOT unlock it; no longer watched",
                          DoorLine(s_Door), m_PlayingSeconds);
                    break;
                }

                ++m_Reopened;

                // A scene that is not rebuilt must not count it as the mod's locked door.
                for (Written& s_Written : m_LastWritten) {
                    if (s_Written.door == s_Door.entity)
                        s_Written.value = false;
                }

                LogTo(fr::LogTopic::DoorLocks,
                      "door locks: {} opened {:.1f} s into the mission; unlocked for the rest of the mission ({})",
                      DoorLine(s_Door), m_PlayingSeconds, *s_How);
                break;
            }
        }
    }

    m_Watch = std::move(s_Keep);
}
