// The NPC movement recorder (see RolesProbe.h). Reads and logs only; every
// raw engine read follows the guard pattern in Guard.h.

#include "RolesProbe.h"
#include "EventText.h"

#include "ActorReads.h"
#include "EntityReads.h" // ReadPosition, ReadHeroEntity
#include "EntityWalk.h"
#include "Guard.h"
#include "JsonScan.h" // fr::JsonEventName
#include "ModLog.h"
#include "Scene.h"
#include "SceneKinds.h"
#include "SceneOf.h"

#include "../core/MoverTable.h" // fr::KnownMovers

#include <Globals.h>

#include <Glacier/ZActor.h>
#include <Glacier/ZBehavior.h>
#include <Glacier/ZResourceID.h>
#include <Glacier/ZTypeRegistry.h>

#include <array>
#include <chrono>
#include <cstddef>

namespace {

constexpr const char* kTag = "roles probe";
constexpr uint32_t kMaxCensusLines = 500; // actor lines per census
constexpr size_t kMaxTracks = 1'000;
constexpr size_t kMaxEventGuids = 8;
constexpr int32_t kBehaviorStates = 500; // ZBehaviorService::m_aBehaviorStates

std::string IdText(uint64_t p_Id) {
    return fmt::format("{:016x}", p_Id);
}

std::string GuidText(const std::optional<fr::Guid>& p_Guid) {
    return p_Guid ? fr::FormatGuid(*p_Guid) : std::string("<unknown>");
}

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

} // namespace

void RolesProbe::Configure(bool p_On) {
    m_On = p_On;
}

void RolesProbe::OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    if (m_On)
        Contained(kTag, "loading stage", [&] { LoadingStage(p_Stage, p_Context); });
}

void RolesProbe::OnSceneClear(const SceneClear&) noexcept {
    if (m_On)
        Contained(kTag, "scene clear", [&] { ClearScene(); });
}

void RolesProbe::OnFrame(double p_GameSeconds) noexcept {
    if (m_On && m_Playing)
        Contained(kTag, "census", [&] { FrameTick(p_GameSeconds); });
}

void RolesProbe::OnEvent(uint32_t /*p_EventIndex*/, const EventText& p_Event) noexcept {
    if (m_On && m_SceneOn.load(std::memory_order_acquire))
        Contained(kTag, "event", [&] { EventSent(p_Event); });
}

void RolesProbe::LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) {
    if (!p_Context)
        return;

    switch (p_Stage) {
        case ESceneLoadingStage::eLoading_AssetsLoaded:
            Begin(p_Context, "eLoading_AssetsLoaded");

            if (m_Mission && p_Context->m_aLoadedBricks.size() > 0)
                Walk(p_Context, "eLoading_AssetsLoaded");
            break;
        case ESceneLoadingStage::eLoading_SceneAllocated:
            EnsureBegun(p_Context, "eLoading_SceneAllocated");

            if (m_Mission && !m_Walked)
                Walk(p_Context, "eLoading_SceneAllocated");
            break;
        case ESceneLoadingStage::eLoading_SceneStarted:
            EnsureBegun(p_Context, "eLoading_SceneStarted");

            if (m_Mission && !m_Walked)
                Walk(p_Context, "eLoading_SceneStarted");
            break;
        case ESceneLoadingStage::eLoading_ScenePlaying:
            if (!m_Mission || m_Playing)
                break;

            m_Playing = true;
            m_Elapsed = 0.0;
            m_NextSampleAt = 0.0;
            ResolveTypes();
            LogIf(m_On,
                  "roles census: armed at eLoading_ScenePlaying: a sample every {:.0f} s of play for the whole "
                  "mission; the census at {:.0f} s (complete), then over the whole mission every {:.0f} s and when "
                  "it ends; behavior {}",
                  fr::kRolesSampleEvery, fr::kRolesCensusFor, fr::kRolesWholeCensusEvery,
                  Globals::BehaviorService ? "through the behavior service" : "unreadable (no behavior service)");
            Sample();
            m_NextSampleAt = fr::kRolesSampleEvery;
            m_NextDownPollAt = 0.0;
            LogIf(m_On,
                  "npc down: watching every activated or spawned actor's alive bit every {:.0f} s of play, and "
                  "Pacify events, for the whole mission; at most {} lines",
                  fr::kNpcDownPollEvery, fr::kNpcDownMaxLines);
            break;
        default: break;
    }
}

// Begins again when no load was begun, or the context now names another
// scene (one not yet set at the earlier stage).
void RolesProbe::EnsureBegun(ZEntitySceneContext* p_Context, const char* p_Stage) {
    if (!m_Begun || p_Context->m_SceneInitParameters.m_SceneResource.ToStringView() != m_Scene)
        Begin(p_Context, p_Stage);
}

// A new load: the scene comes from the scene context.
void RolesProbe::Begin(ZEntitySceneContext* p_Context, const char* p_Stage) {
    // A restart without a scene clear: summarize the running census first.
    if (m_Mission && m_Playing) {
        EndCensus();
        LogDownSummary();
    }

    Forget();
    m_Begun = true;
    // The scene as loaded names the census (its NPCs are that scene's): a
    // full variant's swapped-in scene, counted as its contract's scene for
    // everything else (SceneOf.h), with the package's mission brick.
    m_Scene = std::string(p_Context->m_SceneInitParameters.m_SceneResource.ToStringView());
    m_SceneLabel = SceneLabelOf(m_Scene);
    const std::string s_Logical = SceneOf(m_Scene);
    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();
    m_Mission = fr::IsFreelancerMission(s_Type, s_Logical);
    m_Mild = m_Mission && fr::IsMildMissionScene(s_Logical);
    m_SceneOn.store(m_Mission, std::memory_order_release);

    if (!m_Mission)
        return;

    const auto s_Alias = CurrentSceneAlias();
    // scripts/gen-mover-table.py reads the alias's name here ("the full Bad Boy": a layer's rows are tagged).
    LogIf(m_On, "roles probe: {} ({} mission{}), from {}", m_Scene, m_Mild ? "mild" : "not a mild",
          IsSwappedScene(m_Scene)
              ? fmt::format("; {}, counted as {}", s_Alias ? s_Alias->name : std::string(), s_Logical)
              : std::string(),
          p_Stage);

    if (const auto s_Path = MildMissionBrickOf(m_Scene)) {
        m_MissionBrickPath = *s_Path;
        m_MissionBrickRid = ZRuntimeResourceID::FromString(fmt::format("[{}].pc_entitytype", *s_Path)).GetID();
    }
}

void RolesProbe::Forget() {
    m_Begun = false;
    m_Scene.clear();
    m_SceneLabel.clear();
    m_Mission = false;
    m_Mild = false;
    m_Walked = false;
    m_ActorType = nullptr;
    m_MissionBrickRid.reset();
    m_MissionBrickPath.clear();
    m_Actors.clear();
    m_Playing = false;
    m_Elapsed = 0.0;
    m_NextSampleAt = 0.0;
    m_SampleCount = 0;
    m_CensusDone = false;
    m_NextWholeAt = 0.0;
    m_CensusSamples = 0;
    m_CensusLines = 0;
    m_Tracks.clear();
    m_TrackOrder.clear();
    m_BehaviorReads = 0;
    m_BehaviorUnreadable = 0;
    m_DirtySkipped = 0;
    m_FaultsLogged.clear();
    m_Down.Reset();
    m_Watched.clear();
    m_NextDownPollAt = 0.0;
    m_DownLines = 0;
    m_PacifyUnmatched = 0;
    m_SceneOn.store(false, std::memory_order_release);

    std::lock_guard s_Lock(m_PacifyMutex);
    m_PendingPacify.clear();
    m_PacifyDropped = 0;
}

void RolesProbe::ResolveTypes() {
    if (!m_ActorType && *Globals::TypeRegistry)
        m_ActorType = (*Globals::TypeRegistry)->GetTypeID(ZString(std::string_view("ZActor")));
}

void RolesProbe::ClearScene() {
    if (m_Mission && m_Playing) {
        EndCensus();
        LogDownSummary();
    }

    Forget();
}

const ZActor* RolesProbe::ActorOf(ZEntityType** p_Entity) const {
    if (!p_Entity || !m_ActorType)
        return nullptr;

    void* s_Actor = nullptr;

    if (SafeInterface(p_Entity, m_ActorType, &s_Actor))
        return nullptr;

    return static_cast<const ZActor*>(s_Actor);
}

// The walk (once per load, at the first stage whose bricks have entities):
// which loaded brick each actor is in.
bool RolesProbe::Walk(ZEntitySceneContext* p_Context, const char* p_Stage) {
    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    ResolveTypes();

    if (!m_ActorType) {
        LogIf(m_On, "roles walk at {}: ZActor not in the type registry yet; tried again at the next stage", p_Stage);
        return false;
    }

    std::vector<WalkedActor> s_Actors;
    const auto s_Start = std::chrono::steady_clock::now();
    const WalkStats s_Stats = VisitAllEntities(s_Bricks, [&](const VisitedEntity& p_Visit) {
        if (const ZActor* s_Actor = ActorOf(p_Visit.entity)) {
            s_Actors.push_back({s_Actor, p_Visit.brickRid});
            return true;
        }

        return false;
    });
    const double s_Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count();

    if (s_Stats.visited == 0) {
        LogIf(m_On, "roles walk at {}: {} loaded bricks, no entities yet; tried again at the next stage", p_Stage,
              s_Bricks.size());
        return false;
    }

    m_Walked = true;
    m_Actors = std::move(s_Actors);
    LogIf(m_On, "roles walk at {}: {} loaded bricks, {} entities visited, {} faults{}, {:.1f} ms: {} actors", p_Stage,
          s_Bricks.size(), s_Stats.visited, s_Stats.faults, s_Stats.capped ? " (capped)" : "", s_Ms, m_Actors.size());

    if (m_Mild)
        LogMissionBrick(s_Bricks);

    return true;
}

// The mission brick: scripts/gen-mover-table.py leaves its actors (the
// mission's own targets) out of the table.
void RolesProbe::LogMissionBrick(const TArray<SBrickAllocationInfo>& p_Bricks) {
    if (!m_MissionBrickRid) {
        LogIf(m_On, "roles pool: no mission brick path for {}", m_SceneLabel);
        return;
    }

    bool s_Loaded = false;

    for (size_t i = 0; i < p_Bricks.size(); ++i)
        s_Loaded = s_Loaded || p_Bricks[i].m_RuntimeResourceID.GetID() == *m_MissionBrickRid;

    LogIf(m_On, "roles pool: mission brick {} {:016X}: {}", m_MissionBrickPath, *m_MissionBrickRid,
          s_Loaded ? "loaded" : "not loaded");
}

std::vector<std::pair<ZEntityType**, const ZActor*>> RolesProbe::ActivatedActors(size_t* p_Total) {
    std::vector<std::pair<ZEntityType**, const ZActor*>> s_Out;
    *p_Total = 0;

    if (!Globals::ActorManager) {
        if (m_FaultsLogged.insert("no actor manager").second)
            LogIf(m_On, "roles census: actor manager not available");

        return s_Out;
    }

    if (const uint32_t s_Code = ReadActivatedActors(Globals::ActorManager, s_Out, p_Total)) {
        if (m_FaultsLogged.insert("activated actors").second)
            LogIf(m_On,
                  "roles census: reading the activated actors faulted (exception 0x{:08X}); logged once per scene",
                  s_Code);
    }

    return s_Out;
}

void RolesProbe::FrameTick(double p_GameSeconds) {
    m_Elapsed += p_GameSeconds;

    if (m_Elapsed >= m_NextDownPollAt) {
        m_NextDownPollAt = m_Elapsed + fr::kNpcDownPollEvery;
        PollDowns();
    }

    if (m_Elapsed < m_NextSampleAt)
        return;

    Sample();
    m_NextSampleAt += fr::kRolesSampleEvery;

    // Catch up after a long frame without sampling twice for it.
    while (m_NextSampleAt <= m_Elapsed)
        m_NextSampleAt += fr::kRolesSampleEvery;

    if (!m_CensusDone && m_Elapsed >= fr::kRolesCensusFor) {
        LogCensus(fr::CensusKind::Complete);
        m_NextWholeAt = fr::kRolesCensusFor + fr::kRolesWholeCensusEvery;
    }
    else if (m_CensusDone && m_Elapsed >= m_NextWholeAt) {
        // Logged as it goes, so a crash or a forced quit still leaves a recent whole-mission census in the log.
        LogCensus(fr::CensusKind::WholeSoFar);
        m_NextWholeAt += fr::kRolesWholeCensusEvery;

        while (m_NextWholeAt <= m_Elapsed)
            m_NextWholeAt += fr::kRolesWholeCensusEvery;
    }
}

// The play ends (a scene clear, or a restart without one): a census not yet
// complete is summarized as partial, else the whole mission's (when anything
// was sampled since the last census).
void RolesProbe::EndCensus() {
    if (!m_CensusDone)
        LogCensus(fr::CensusKind::Partial);
    else if (m_SampleCount > m_CensusSamples)
        LogCensus(fr::CensusKind::WholeFinal);
}

// One position and behavior per activated actor.
void RolesProbe::Sample() {
    size_t s_Total = 0;
    const auto s_Actors = ActivatedActors(&s_Total);
    const ZBehaviorService* s_Behaviors = Globals::BehaviorService;
    size_t s_Positions = 0;
    size_t s_BehaviorsRead = 0;
    size_t s_Unreadable = 0;
    size_t s_Faults = 0;
    size_t s_New = 0;
    size_t s_Dirty = 0;

    for (const auto& [s_Entity, s_Actor] : s_Actors) {
        if (!s_Actor || !s_Entity)
            continue;

        auto s_It = m_Tracks.find(s_Actor);

        if (s_It == m_Tracks.end()) {
            if (m_Tracks.size() >= kMaxTracks)
                continue;

            Track s_Track;
            s_Track.firstAt = m_Elapsed;
            std::string s_Class;
            s_Track.hasId = !ReadEntityClassName(s_Entity, s_Class, &s_Track.id);
            const ActorFacts s_Facts = ReadActor(s_Actor);
            s_Track.name = s_Facts.name;
            s_Track.actorType = ActorTypeText(s_Actor);

            if (s_Facts.hasCore)
                s_Track.outfit = s_Facts.core.outfit;

            for (const WalkedActor& s_Walked : m_Actors) {
                if (s_Walked.actor == s_Actor) {
                    s_Track.brickRid = s_Walked.brickRid;
                    break;
                }
            }

            s_Track.repo = ReadActorRepo(s_Entity);
            s_It = m_Tracks.emplace(s_Actor, std::move(s_Track)).first;
            m_TrackOrder.push_back(s_Actor);
            ++s_New;
        }

        Track& s_Track = s_It->second;
        ActorCore s_Core {};
        // This sample's read: a fault now leaves runtimeId 0, whose behavior must not be taken.
        const bool s_CoreOk = !SafeActorCore(s_Actor, &s_Core);

        if (s_CoreOk) {
            s_Track.bitsKnown = true;
            s_Track.alive = s_Core.alive;
            s_Track.enabled = s_Core.enabled;
        }
        else {
            ++s_Faults;
        }

        // The cached world transform, not refreshed (no engine call): a stale one is no position.
        const PositionRead s_Position = ReadPosition(s_Entity, false);

        if (s_Position.faultCode) {
            ++s_Faults;

            if (m_FaultsLogged.insert("position").second)
                LogIf(m_On, "roles census: reading a position faulted (exception 0x{:08X}); logged once per scene",
                      s_Position.faultCode);

            continue;
        }

        if (!s_Position.spatial)
            continue;

        if (!s_Position.at) {
            ++s_Dirty;
            ++s_Track.dirtySkipped;
            ++m_DirtySkipped;
            continue;
        }

        ++s_Positions;
        std::optional<int32_t> s_Type;

        if (s_Behaviors && s_CoreOk && s_Core.runtimeId >= 0 && s_Core.runtimeId < kBehaviorStates) {
            BehaviorOut s_Behavior {};

            if (const DWORD s_Code = SafeBehavior(s_Behaviors, s_Core.runtimeId, &s_Behavior)) {
                ++s_Faults;

                if (m_FaultsLogged.insert("behavior").second)
                    LogIf(m_On, "roles census: reading a behavior faulted (exception 0x{:08X}); logged once per scene",
                          static_cast<uint32_t>(s_Code));
            }
            else if (s_Behavior.hasBehavior && s_Behavior.type >= 0 && s_Behavior.type < fr::kBehaviorTypeEnd) {
                s_Type = s_Behavior.type;
            }
        }

        if (s_Type) {
            ++s_BehaviorsRead;
            ++m_BehaviorReads;
        }
        else if (s_Behaviors) {
            ++s_Unreadable;
            ++m_BehaviorUnreadable;
        }

        // A body is carried or falls: only the actor's own movement counts.
        if (!s_Track.downAt)
            s_Track.motion.Add({m_Elapsed, s_Position.at->x, s_Position.at->y, s_Position.at->z, s_Type});
    }

    LogIf(m_On,
          "roles census sample #{} at {:.1f} s: {} actors, {} positions ({} skipped as dirty), {} behaviors ({} "
          "unreadable), {} faults{}",
          m_SampleCount, m_Elapsed, s_Total, s_Positions, s_Dirty, s_BehaviorsRead, s_Unreadable, s_Faults,
          s_New ? fmt::format(", {} new", s_New) : std::string());
    ++m_SampleCount;
}

// The per-actor summaries over every sample so far. scripts/gen-mover-table.py
// reads the lines from "roles census begin" to "roles census summary".
void RolesProbe::LogCensus(fr::CensusKind p_Kind) {
    if (p_Kind == fr::CensusKind::Partial || p_Kind == fr::CensusKind::Complete)
        m_CensusDone = true;

    m_CensusSamples = m_SampleCount;
    m_CensusLines = 0; // each census lists its actors in full, up to kMaxCensusLines
    const std::string s_When = fr::CensusWhen(p_Kind, m_Elapsed);

    std::array<size_t, 3> s_ByMotion {};
    std::map<int32_t, size_t> s_AllBehaviors; // every behavior sample of every actor (information only)
    std::set<fr::Guid> s_GoodWalkers;         // walked actors passing the good-walker bar, by repository id

    // Names the scene as loaded (a full variant's NPCs are its own scene's, so they get their own rows).
    const auto s_Alias = CurrentSceneAlias();
    LogIf(m_On, "roles census begin ({}): {} ({} mission{})", s_When, m_Scene, m_Mild ? "mild" : "not a mild",
          m_SceneLabel != m_Scene && s_Alias ? fmt::format("; {}: its own mover table rows", s_Alias->name)
                                             : std::string());

    for (const void* s_Key : m_TrackOrder) {
        const Track& s_Track = m_Tracks.at(s_Key);
        const fr::TrackSummary s_Summary = s_Track.motion.Summary();
        const fr::Motion s_Motion = fr::ClassifyMotion(s_Summary);
        ++s_ByMotion[static_cast<size_t>(s_Motion)];

        for (const auto& [s_Type, s_Count] : s_Summary.behaviors)
            s_AllBehaviors[s_Type] += s_Count;

        if (s_Track.repo && s_Track.brickRid && fr::IsGoodWalker(s_Summary))
            s_GoodWalkers.insert(*s_Track.repo);

        if (++m_CensusLines > kMaxCensusLines) {
            if (m_CensusLines == kMaxCensusLines + 1)
                LogIf(m_On, "roles probe: {} census lines logged in this census; further ones are not logged",
                      kMaxCensusLines);

            continue;
        }

        const auto s_Share = s_Summary.MovingShare();

        LogIf(m_On,
              "roles census: {} {} [{}] outfit {} brick {} {}: {} samples from {:.0f} s ({} skipped as dirty), "
              "traveled {:.1f} m, max displacement {:.1f} m, diagonal {:.1f} m, {} cells, late traveled {:.1f} m, "
              "moving {} of {} behavior samples ({}), behaviors {}; at end alive {} enabled {}{}{}",
              s_Track.name, s_Track.hasId ? IdText(s_Track.id) : std::string("<no id>"), s_Track.actorType,
              GuidText(s_Track.outfit),
              s_Track.brickRid ? fmt::format("{:016X}", *s_Track.brickRid) : std::string("<not walked>"),
              fr::MotionName(s_Motion), s_Summary.samples, s_Track.firstAt, s_Track.dirtySkipped, s_Summary.traveled,
              s_Summary.maxDisplacement, s_Summary.diagonal, s_Summary.cells, s_Summary.lateTraveled,
              s_Summary.movingSamples, s_Summary.behaviorSamples,
              s_Share ? fmt::format("{:.0f}%", *s_Share * 100.0) : std::string("n/a"),
              fr::BehaviorsText(s_Summary.behaviors), s_Track.bitsKnown ? (s_Track.alive ? "true" : "false") : "?",
              s_Track.bitsKnown ? (s_Track.enabled ? "true" : "false") : "?",
              s_Track.downAt ? fmt::format("; down at {:.0f} s", *s_Track.downAt) : std::string(),
              s_Track.repo ? "; repo " + fr::FormatGuid(*s_Track.repo) : std::string());
    }

    LogIf(m_On,
          "roles census summary ({}): {} actors over {} samples: {} movers, {} stationary, {} too few samples; "
          "behaviors read {} of {} ({} unreadable; information only, not in the classification); {} positions "
          "skipped as dirty; thresholds diagonal >= {:.0f} m, cells >= {} ({:.0f} m), samples >= {}",
          s_When, m_TrackOrder.size(), m_SampleCount, s_ByMotion[0], s_ByMotion[1], s_ByMotion[2], m_BehaviorReads,
          m_BehaviorReads + m_BehaviorUnreadable, m_BehaviorUnreadable, m_DirtySkipped, fr::kMoverMinDiagonal,
          fr::kMoverMinCells, fr::kMoverCellSize, fr::kMinSamplesToClassify);

    if (m_Mild) {
        const auto s_Table = fr::KnownMovers(m_Scene);
        size_t s_Listed = 0;

        for (const fr::Guid& s_Repo : s_GoodWalkers)
            s_Listed += s_Table && s_Table->contains(s_Repo) ? 1 : 0;

        LogIf(m_On,
              "roles census mover table: {} good walkers here (diagonal >= {:.0f} m, traveled >= {:.0f} m and >= "
              "{:.1f} x diagonal, cells >= {}, late traveled >= {:.0f} m); {}; scripts/gen-mover-table.py adds the "
              "longest census of a load (whole mission, else complete) to src/randomizer/core/MoverTable.inc",
              s_GoodWalkers.size(), fr::kGoodWalkerMinDiagonal, fr::kGoodWalkerMinTraveled, fr::kGoodWalkerMinWalkRatio,
              fr::kGoodWalkerMinCells, fr::kGoodWalkerMinLateTraveled,
              s_Table ? fmt::format("the table lists {} good walkers for this scene's normal map (with the people "
                                    "preferred there by hand, TargetDecisions.inc), {} of them good movers here",
                                    s_Table->size(), s_Listed)
                      : std::string("no table for this scene's normal map yet"));
    }

    if (fr::CensusSuspicious(s_ByMotion[0], m_TrackOrder.size()))
        LogIf(m_On,
              "roles census: census suspicious: no actor moved ({} actors over {} samples, {} positions skipped as "
              "dirty)",
              m_TrackOrder.size(), m_SampleCount, m_DirtySkipped);

    if (const auto s_Suspect = fr::SuspectBehavior(s_AllBehaviors))
        LogIf(m_On,
              "roles census: behavior index suspect: {} is {:.0f}% of {} behavior reads (>= {:.0f}%); behaviors {}",
              fr::BehaviorName(s_Suspect->type), s_Suspect->share * 100.0, s_Suspect->total,
              fr::kSuspectBehaviorShare * 100.0, fr::BehaviorsText(s_AllBehaviors));
}

// Any NPC pacified: the next NPC-down poll names it.
void RolesProbe::EventSent(const EventText& p_Event) {
    const std::optional<std::string_view> s_Json = p_Event.Json();

    if (!s_Json || !fr::IsPacifyEventName(fr::JsonEventName(*s_Json)))
        return;

    const std::vector<fr::GuidValue> s_Values = fr::GuidValues(*s_Json, kMaxEventGuids);
    const auto s_Repo = fr::EventRepositoryId(s_Values);

    if (!s_Repo)
        return;

    std::lock_guard s_Lock(m_PacifyMutex);

    if (m_PendingPacify.size() < fr::kNpcDownMaxPending)
        m_PendingPacify.push_back(*s_Repo);
    else
        ++m_PacifyDropped;
}

// NPC down: the Pacify events since the last poll, then every watched actor's
// alive bit (new actors from the activated and spawned lists are watched first).
void RolesProbe::PollDowns() {
    size_t s_Total = 0;
    std::vector<ActorRef> s_Actors = ActivatedActors(&s_Total);

    if (Globals::ActorManager) {
        std::vector<ActorRef> s_Spawned;
        size_t s_SpawnedTotal = 0;

        if (!ReadSpawnedActors(Globals::ActorManager, s_Spawned, &s_SpawnedTotal))
            s_Actors.insert(s_Actors.end(), s_Spawned.begin(), s_Spawned.end());
    }

    for (const auto& [s_Entity, s_Actor] : s_Actors) {
        if (!s_Entity || !s_Actor || m_Watched.contains(s_Actor) || m_Watched.size() >= fr::kNpcDownMaxWatched)
            continue;

        Watched s_Watched {s_Entity, s_Actor, std::nullopt, std::nullopt};
        std::string s_Class;
        uint64_t s_Id = 0;

        if (!ReadEntityClassName(s_Entity, s_Class, &s_Id))
            s_Watched.id = s_Id;

        s_Watched.repo = ReadActorRepo(s_Entity);
        m_Watched.emplace(s_Actor, s_Watched);
    }

    std::vector<fr::Guid> s_Pacified;
    {
        std::lock_guard s_Lock(m_PacifyMutex);
        s_Pacified.swap(m_PendingPacify);
    }

    for (const fr::Guid& s_Repo : s_Pacified) {
        bool s_Matched = false;

        for (const auto& [s_Actor, s_Watched] : m_Watched) {
            if (s_Watched.repo != s_Repo)
                continue;

            s_Matched = true;

            if (m_Down.MarkPacified(reinterpret_cast<uintptr_t>(s_Actor))) {
                MarkDown(s_Actor);
                LogDown(s_Watched, fr::DownKind::Pacified);
            }
        }

        if (!s_Matched && ++m_PacifyUnmatched <= 10)
            LogIf(m_On, "npc down: a Pacify event's repository id {} matches no watched actor at {:.1f} s of play",
                  fr::FormatGuid(s_Repo), m_Elapsed);
    }

    for (const auto& [s_Actor, s_Watched] : m_Watched) {
        ActorCore s_Core {};

        // A fault (an actor gone) is skipped: the alive bit was not read.
        if (SafeActorCore(s_Watched.actor, &s_Core))
            continue;

        if (m_Down.Observe(reinterpret_cast<uintptr_t>(s_Actor), s_Core.alive)) {
            MarkDown(s_Actor);
            LogDown(s_Watched, fr::DownKind::Dead);
        }
    }
}

// The census stops counting the actor's positions (the first time only).
void RolesProbe::MarkDown(const void* p_Actor) {
    const auto s_It = m_Tracks.find(p_Actor);

    if (s_It != m_Tracks.end() && !s_It->second.downAt)
        s_It->second.downAt = m_Elapsed;
}

void RolesProbe::LogDown(const Watched& p_Watched, fr::DownKind p_Kind) {
    if (++m_DownLines > fr::kNpcDownMaxLines) {
        if (m_DownLines == fr::kNpcDownMaxLines + 1)
            LogIf(m_On, "npc down: {} lines logged this scene; further ones are not logged", fr::kNpcDownMaxLines);

        return;
    }

    fr::NpcDownFacts s_Facts;
    const ActorFacts s_Actor = ReadActor(p_Watched.actor);
    s_Facts.name = s_Actor.name;
    s_Facts.id = p_Watched.id;
    s_Facts.actorType = ActorTypeText(p_Watched.actor);
    s_Facts.repo = p_Watched.repo;
    s_Facts.kind = p_Kind;
    s_Facts.playSeconds = m_Elapsed;

    if (s_Actor.hasCore) {
        s_Facts.outfit = s_Actor.core.outfit;
        s_Facts.contractTarget = s_Actor.core.contractTarget;
    }

    // Game thread: a stale cache is refreshed for this one read.
    const PositionRead s_Position = ReadPosition(p_Watched.entity, true);

    if (s_Position.at) {
        s_Facts.at = fr::SpotPoint {s_Position.at->x, s_Position.at->y, s_Position.at->z};
        s_Facts.atStale = s_Position.stale;
    }

    if (ZEntityType** const s_Hero = ReadHeroEntity()) {
        if (const auto s_HeroAt = ReadWorldPosition(s_Hero))
            s_Facts.hero = fr::SpotPoint {s_HeroAt->x, s_HeroAt->y, s_HeroAt->z};
    }

    // The target pool is not read here: inPool stays unknown.
    LogIf(m_On, "{}", fr::FormatNpcDown(s_Facts));
}

void RolesProbe::LogDownSummary() {
    size_t s_Dropped = 0;
    {
        std::lock_guard s_Lock(m_PacifyMutex);
        s_Dropped = m_PacifyDropped;
    }

    LogIf(m_On,
          "npc down: {:.0f} s of play: {} actors watched, {} dead when first seen (not logged), {} not watched (over "
          "{}), {} lines, {} Pacify events matching no actor, {} dropped",
          m_Elapsed, m_Down.Watched(), m_Down.DeadAtFirstSight(), m_Down.NotWatched(), fr::kNpcDownMaxWatched,
          m_DownLines, m_PacifyUnmatched, s_Dropped);
}
