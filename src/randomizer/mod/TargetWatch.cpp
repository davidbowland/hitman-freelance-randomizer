// The target watch (see TargetWatch.h). Reads and logs only; every raw engine
// read follows the guard pattern in Guard.h.

#include "TargetWatch.h"
#include "EventText.h"

#include "ActorReads.h"
#include "EntityReads.h" // ReadPosition, ReadHeroEntity, ReadWorldPosition
#include "EntityWalk.h"  // ReadEntityClassName
#include "Guard.h"
#include "ModLog.h"
#include "Scene.h" // fr::IsFreelancerMission
#include "SceneOf.h"
#include "TargetPoolSwap.h"

#include <Globals.h>

#include <Glacier/ZActor.h>

#include <unordered_set>
#include <utility>

namespace {

constexpr const char* kTag = "target watch";

} // namespace

TargetWatch::TargetWatch(const TargetPoolSwap& p_Pool, ItemName p_ItemName)
    : m_Pool(p_Pool), m_ItemName(std::move(p_ItemName)) {}

void TargetWatch::OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    Contained(kTag, "loading stage", [&] { LoadingStage(p_Stage, p_Context); });
}

void TargetWatch::OnSceneClear(const SceneClear&) noexcept {
    Contained(kTag, "scene clear", [&] {
        LogSummary();
        Forget();
    });
}

void TargetWatch::OnFrame(double p_GameSeconds) noexcept {
    if (m_Playing)
        Contained(kTag, "poll", [&] { FrameTick(p_GameSeconds); });
}

void TargetWatch::OnEvent(uint32_t /*p_EventIndex*/, const EventText& p_Event) noexcept {
    if (m_SceneOn.load(std::memory_order_acquire))
        Contained(kTag, "event", [&] { EventSent(p_Event); });
}

void TargetWatch::LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) {
    if (!p_Context)
        return;

    switch (p_Stage) {
        case ESceneLoadingStage::eLoading_AssetsLoaded:
            // A restart without a scene clear: the last play's summary first.
            LogSummary();
            Forget();
            break;
        case ESceneLoadingStage::eLoading_ScenePlaying: {
            if (m_Playing)
                break;

            const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();
            m_Mission = fr::IsFreelancerMission(s_Type, SceneOf(p_Context));

            if (!m_Mission)
                break;

            m_Playing = true;
            m_Elapsed = 0.0;
            m_NextPollAt = 0.0;

            // An event thread past the m_SceneOn check when Forget ran may have queued one of the last play's
            // events since (a Kill whose repository id a same-contract restart shares): dropped before this play.
            {
                std::lock_guard s_Lock(m_EventMutex);
                m_PendingEvents.clear();
                m_EventsDropped = 0;
            }

            m_SceneOn.store(true, std::memory_order_release);
            Log("target picks (game): watching every activated or spawned actor's contract-target bit every {:.0f} s "
                "of play for the whole mission; the mod's pool {} ({} actors)",
                fr::kTargetPollEvery, m_Pool.Book().Read() ? "was read" : "was not read this load",
                m_Pool.Book().Size());
            break;
        }
        default: break;
    }
}

void TargetWatch::Forget() {
    m_Mission = false;
    m_Playing = false;
    m_Elapsed = 0.0;
    m_NextPollAt = 0.0;
    m_Fallback = false;
    m_FallbackChecked = false;
    m_PoolHandles.clear();
    m_Picks.Reset();
    m_Downs.Reset();
    m_Watched.clear();
    m_Lines = 0;
    m_PoolLines = 0;
    m_DownLines = 0;
    m_ReadFaults = 0;
    m_SceneOn.store(false, std::memory_order_release);

    std::lock_guard s_Lock(m_EventMutex);
    m_PendingEvents.clear();
    m_EventsDropped = 0;
}

void TargetWatch::FrameTick(double p_GameSeconds) {
    m_Elapsed += p_GameSeconds;

    if (m_Elapsed < m_NextPollAt)
        return;

    m_NextPollAt = m_Elapsed + fr::kTargetPollEvery;
    Poll();
}

void TargetWatch::EventSent(const EventText& p_Event) {
    const std::optional<std::string_view> s_Json = p_Event.Json();

    if (!s_Json)
        return;

    auto s_Event = fr::ParseDownEvent(*s_Json);

    if (!s_Event || !s_Event->repo)
        return;

    std::lock_guard s_Lock(m_EventMutex);

    if (m_PendingEvents.size() < fr::kTargetMaxPendingEvents)
        m_PendingEvents.push_back(std::move(*s_Event));
    else
        ++m_EventsDropped;
}

bool TargetWatch::TakeLine() {
    if (++m_Lines <= fr::kTargetMaxLines)
        return true;

    if (m_Lines == fr::kTargetMaxLines + 1)
        Log("target picks (game): {} lines logged this scene; further pick lines are not logged", fr::kTargetMaxLines);

    return false;
}

TargetWatch::Watched& TargetWatch::Watch(ZEntityType** p_Entity, const ZActor* p_Actor, fr::TargetSource p_Source) {
    const auto s_It = m_Watched.find(p_Actor);

    if (s_It != m_Watched.end()) {
        // A pool candidate the game marks later is a pick from then on.
        if (p_Source == fr::TargetSource::GamePick)
            s_It->second.source = p_Source;

        return s_It->second;
    }

    Watched s_Watched;
    s_Watched.entity = p_Entity;
    s_Watched.actor = p_Actor;
    s_Watched.source = p_Source;
    std::string s_Class;
    uint64_t s_Id = 0;

    if (!ReadEntityClassName(p_Entity, s_Class, &s_Id))
        s_Watched.id = s_Id;

    s_Watched.repo = ReadActorRepo(p_Entity);
    return m_Watched.emplace(p_Actor, s_Watched).first->second;
}

fr::TargetFacts TargetWatch::Facts(const Watched& p_Watched, bool p_Seen) const {
    fr::TargetFacts s_Facts;
    s_Facts.name = ReadActor(p_Watched.actor).name;
    s_Facts.id = p_Watched.id;
    s_Facts.repo = p_Watched.repo;
    s_Facts.actorType = ActorTypeText(p_Watched.actor);
    s_Facts.playSeconds = m_Elapsed;
    s_Facts.pool = fr::PoolOriginText(m_Pool.Book(), reinterpret_cast<uint64_t>(p_Watched.entity));

    // Game thread: a stale cache is refreshed for this one read, only for an actor in this poll's lists (an engine
    // call through one gone since could reach a freed entity); any other gets the cached position as it is.
    const PositionRead s_Position = ReadPosition(p_Watched.entity, p_Seen);

    if (s_Position.at) {
        s_Facts.at = fr::SpotPoint {s_Position.at->x, s_Position.at->y, s_Position.at->z};
        s_Facts.atStale = s_Position.stale;
    }

    if (ZEntityType** const s_Hero = ReadHeroEntity()) {
        if (const auto s_HeroAt = ReadWorldPosition(s_Hero))
            s_Facts.hero = fr::SpotPoint {s_HeroAt->x, s_HeroAt->y, s_HeroAt->z};
    }

    return s_Facts;
}

void TargetWatch::LogDown(const Watched& p_Watched, bool p_Seen, const fr::TargetDownCall& p_Call,
                          const std::string& p_Cause) {
    if (++m_DownLines > fr::kTargetMaxLines) {
        if (m_DownLines == fr::kTargetMaxLines + 1)
            Log("target down: {} lines logged this scene; further ones are not logged", fr::kTargetMaxLines);

        return;
    }

    std::optional<float> s_HitPoints;
    ActorCore s_Core {};

    if (!SafeActorCore(p_Watched.actor, &s_Core))
        s_HitPoints = fr::PlausibleHitPoints(s_Core.hitPoints);

    Log("{}", fr::FormatTargetDown(p_Watched.source, Facts(p_Watched, p_Seen), p_Call, s_HitPoints, p_Cause));
}

// The fallback: the game marked no actor in time; the pool as the mod left it is watched instead.
void TargetWatch::StartFallback() {
    const std::vector<uint64_t> s_Handles = m_Pool.Book().Handles();
    m_PoolHandles.insert(s_Handles.begin(), s_Handles.end());
    m_Fallback = true;
    Log("target pool (mod): no actor marked a contract target by {:.0f} s of play, so the game's picks were not "
        "read; watching the {} actors of the target pool as the mod left it instead (candidates, not confirmed "
        "targets), each logged once it is activated or spawned",
        fr::kPoolFallbackAfter, s_Handles.size());
}

void TargetWatch::Poll() {
    std::vector<ActorRef> s_Actors;

    if (Globals::ActorManager) {
        size_t s_Total = 0;

        if (ReadActivatedActors(Globals::ActorManager, s_Actors, &s_Total))
            ++m_ReadFaults;

        std::vector<ActorRef> s_Spawned;

        if (!ReadSpawnedActors(Globals::ActorManager, s_Spawned, &s_Total))
            s_Actors.insert(s_Actors.end(), s_Spawned.begin(), s_Spawned.end());
        else
            ++m_ReadFaults;
    }

    if (!m_FallbackChecked && m_Elapsed >= fr::kPoolFallbackAfter && m_Picks.Watched() == 0) {
        m_FallbackChecked = true;

        if (fr::PoolFallbackDue(m_Elapsed, m_Picks.Watched(), m_Pool.Book().Read()))
            StartFallback();
        else
            Log("target picks (game): no actor marked a contract target by {:.0f} s of play, and the mod read no "
                "target pool this load: nothing else to watch",
                fr::kPoolFallbackAfter);
    }

    bool s_PicksChanged = false;
    std::vector<std::pair<const void*, bool>> s_Alive; // watched actors read this poll

    std::unordered_set<const void*> s_Seen; // read this poll (an actor in both lists is read once)

    for (const auto& [s_Entity, s_Actor] : s_Actors) {
        if (!s_Entity || !s_Actor || !s_Seen.insert(s_Actor).second)
            continue;

        ActorCore s_Core {};

        if (SafeActorCore(s_Actor, &s_Core)) {
            ++m_ReadFaults;
            s_Seen.erase(s_Actor); // not read: its position is not refreshed either
            continue;
        }

        const uint64_t s_Key = reinterpret_cast<uintptr_t>(s_Actor);

        if (const auto s_Change = m_Picks.Observe(s_Key, s_Core.contractTarget)) {
            s_PicksChanged = true;
            const Watched& s_Watched = Watch(s_Entity, s_Actor, fr::TargetSource::GamePick);

            if (TakeLine())
                Log("{}", *s_Change == fr::PickChange::Picked
                              ? fr::FormatTargetPick(fr::TargetSource::GamePick, Facts(s_Watched, true), s_Core.alive)
                              : fr::FormatTargetUnpick(Facts(s_Watched, true), s_Core.alive));
        }
        else if (m_Fallback && !m_Watched.contains(s_Actor) &&
                 m_PoolHandles.contains(reinterpret_cast<uint64_t>(s_Entity))) {
            const Watched& s_Watched = Watch(s_Entity, s_Actor, fr::TargetSource::ModPool);

            if (++m_PoolLines <= fr::kPoolMaxLines)
                Log("{}", fr::FormatTargetPick(fr::TargetSource::ModPool, Facts(s_Watched, true), s_Core.alive));
        }

        if (m_Watched.contains(s_Actor))
            s_Alive.emplace_back(s_Actor, s_Core.alive);
    }

    if (s_PicksChanged && TakeLine()) {
        std::vector<std::string> s_Names;

        for (const auto& [s_Actor, s_Watched] : m_Watched) {
            ActorCore s_Core {};

            if (!SafeActorCore(s_Watched.actor, &s_Core) && s_Core.contractTarget)
                s_Names.push_back(ReadActor(s_Watched.actor).name);
        }

        Log("{}", fr::FormatPickSummary(s_Names, m_Elapsed));
    }

    // The Kill and Pacify events since the last poll, for the watched actors (by repository id).
    std::vector<fr::DownEvent> s_Events;
    {
        std::lock_guard s_Lock(m_EventMutex);
        s_Events.swap(m_PendingEvents);
    }

    for (const fr::DownEvent& s_Event : s_Events) {
        for (const auto& [s_Actor, s_Watched] : m_Watched) {
            if (s_Watched.repo != s_Event.repo || !m_Downs.OnEvent(reinterpret_cast<uintptr_t>(s_Actor), s_Event.kind))
                continue;

            const std::string s_ItemName = s_Event.item && m_ItemName ? m_ItemName(*s_Event.item) : std::string();
            const fr::TargetDownKind s_Kind =
                s_Event.kind == fr::DownKind::Dead ? fr::TargetDownKind::Dead : fr::TargetDownKind::Pacified;
            LogDown(s_Watched, s_Seen.contains(s_Actor), {s_Kind, m_Elapsed}, fr::DownCauseText(s_Event, s_ItemName));
        }
    }

    // The alive bits: one cleared with no event for it in time.
    for (const auto& [s_Actor, s_IsAlive] : s_Alive) {
        if (const auto s_Call = m_Downs.Observe(reinterpret_cast<uintptr_t>(s_Actor), s_IsAlive, m_Elapsed))
            LogDown(m_Watched.at(s_Actor), true, *s_Call, std::string());
    }
}

void TargetWatch::LogSummary() {
    if (!m_Playing)
        return;

    size_t s_Dropped = 0;
    {
        std::lock_guard s_Lock(m_EventMutex);
        s_Dropped = m_EventsDropped;
    }

    Log("target picks (game): mission over at {:.0f} s of play: {} actors marked contract targets ({} more past the "
        "cap of {}), {} marked at the end; {} actors watched{}; {} target down lines; {} unreadable actor reads; {} "
        "Kill or Pacify events dropped",
        m_Elapsed, m_Picks.Watched(), m_Picks.NotWatched(), fr::kTargetMaxWatched, m_Picks.MarkedNow(),
        m_Watched.size(), m_Fallback ? " (the mod's pool, as a fallback)" : "", m_DownLines, m_ReadFaults, s_Dropped);
}
