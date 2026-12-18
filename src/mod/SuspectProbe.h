#pragma once

// The showdown suspect probe (probe_suspect_looks, "Record showdown suspects' looks", off by default; log only,
// showdowns only). It finds out where the game keeps each suspect's looks, how to tell that 47 looks through the
// camera, and what a line-of-sight ray costs. Every line starts with "suspect probe:" and is written under the
// setting (LogIf); each kind of line is capped per scene. It writes no game memory: positions are read from the
// cached transform without refreshing it.
// - At 10 s and 30 s of play: each suspect (fr::IsSuspectOutfit) with the keywords held by the actor and the entities
//   around it, every registered keyword with SUSPECT in it and its holders, and how the suspects compare with the
//   AddSuspectGlow events.
// - The Evergreen_Suspect_Looks, AddSuspectGlow and RemoveSuspectGlow events.
// - From 30 s: the suspect and trait descriptors, one brick a frame.
// - 4 times a second (real time: photo mode may stop the game's clock): the camera signals, on change; and while one
//   of them says a camera is up, a ray from the camera to the head of each living suspect on screen.
// - Every 30 s of play and at the scene clear: what the rays and the rest of the probe cost.
// Probe 2 (tells and agendas being acted out):
// - The suspects are cached after the first outfit match; each poll only checks that they are still in the activated
//   actor list (a full outfit scan again when one left or none was found).
// - Every second: each suspect's keywords, the additions and removals only.
// - 4 times a second: each suspect's current behavior (ZBehaviorService, by runtime id) and what it holds (the
//   inventory handler's carried item, main weapon and attached items), on change.
// - Every event in a showdown by name; the payload of those IsTellProbeEvent names.
// - The evergreen_setup entities that handle tells and agendas: every input and output pin they signal (the pin
//   detours), and their bool and int32 values each second, on change.
// - While IsPhotoModeActive.m_bValue: the visible suspect nearest the screen center, on change.

#include "../core/SuspectProbe.h" // the pure logic (this header shares its name)

#include "ActorReads.h"

#include "../core/PinWatchTable.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

class EventText;
class ZObjectRef;

class SuspectProbe {
public:
    // pro.repo's name of an item (empty when unknown), for what a suspect holds.
    using ItemName = std::function<std::string(const fr::Guid& p_Id)>;

    explicit SuspectProbe(ItemName p_ItemName) : m_ItemName(std::move(p_ItemName)) {}

    // At config load. Nothing runs when off.
    void Configure(bool p_On) { m_On = p_On; }

    // Whether the probe wants the SignalInputPin detour (set at config load).
    bool InputPinsWanted() const { return m_On; }

    // Whether the pin detours should hand pins over: a showdown is being played and tell entities are watched.
    bool PinsOn() const { return m_PinsOn.load(std::memory_order_relaxed); }

    // Any thread, from the pin detours: a pin of a watched tell or agenda entity is queued for the next tick.
    void OnPin(const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data, bool p_Input) noexcept;

    // Whether the OnEventSent detour should hand events over.
    bool EventsWanted() const { return m_On && m_SceneOn.load(std::memory_order_relaxed); }

    // Game thread, from the SetLoadingStage detour. The entry points catch and log whatever their body throws.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept;

    // Game thread, at a scene clear: the closing lines, then every entity is forgotten.
    void OnSceneClear() noexcept;

    // Game thread, every play-mode frame: p_GameSeconds of play passed.
    void Tick(double p_GameSeconds) noexcept;

    // Any thread, from the OnEventSent detour.
    void OnEventSent(const EventText& p_Event) noexcept;

private:
    struct Event {
        std::string name;
        std::string json; // credentials redacted; empty for an event logged by name only
        std::optional<fr::Guid> contact;
    };

    // A pin of a watched tell entity, queued by OnPin.
    struct Pin {
        uint32_t watched; // index into Scene::watched
        uint32_t pinId;
        bool input;
        std::string value;
    };

    // An evergreen_setup entity that handles tells or agendas.
    struct Watched {
        size_t source; // index into kTellEntities
        ZEntityType** entity;
    };

    // One bool or int32 property of a watched entity, polled.
    struct WatchedValue {
        size_t watched; // index into Scene::watched
        uint32_t id;
        std::string name;
        std::string type;
        bool getter;
        std::string last;
    };

    // A suspect in the activated actor list, read this tick; never kept for a later one.
    struct Suspect {
        ZEntityType** entity;
        const ZActor* actor;
        ActorCore core;
        std::string name;
    };

    // One bool property of a camera signal entity.
    struct Signal {
        size_t source; // index into kSignals
        ZEntityType** entity;
        uint32_t id;
        std::string name;
        bool getter;
        fr::SignalWatch watch;
    };

    struct CameraState {
        std::string why; // the signals that say a camera is up; empty for none
        ZEntityType** entity = nullptr;
        bool photo = false; // IsPhotoModeActive.m_bValue: 47 looks through the camera
    };

    // What a suspect is doing, read this poll.
    struct Doing {
        std::string behavior;
        std::string hands;
    };

    // What one scene gathers; dropped whole at its end.
    struct Scene {
        double elapsed = 0.0; // s of play
        int dumps = 0;        // the 10 s and 30 s dumps done
        fr::PollTimer poll {0.25};
        fr::PollTimer summary {30.0};
        fr::PollTimer slowPoll {1.0}; // keywords and watched values, real time
        std::set<std::string> faults; // one fault line per step

        std::set<fr::Guid> glow; // repository ids of every AddSuspectGlow

        std::vector<Suspect> cache; // the suspects found by outfit, kept while they stay activated
        size_t scans = 0;           // full outfit scans
        double lastScanAt = 0.0;    // real time

        std::map<int32_t, std::string> keywordNames;
        double namesReadAt = -1'000.0;                          // real time of the last name read
        size_t nameReads = 0;                                   // name reads after an unknown keyword
        std::map<ZEntityType**, std::vector<int32_t>> keywords; // keyed only, never read through
        std::map<ZEntityType**, fr::ChangeGate<std::string>> behaviorGate;
        std::map<ZEntityType**, fr::ChangeGate<std::string>> handsGate;
        std::map<ZEntityType**, std::string> handsKey;  // the hands' pointers last read
        std::map<ZEntityType**, std::string> handsText; // and their text

        std::vector<Watched> watched;
        std::vector<WatchedValue> watchedValues;

        fr::ChangeGate<std::string> inView;
        bool inViewShown = false; // the last in-view line named a suspect

        std::vector<Signal> signals;
        fr::ChangeGate<std::string> signalGate;
        fr::ChangeGate<ZEntityType**> cameraGate; // compared only, never read later
        fr::UsualValue<ZEntityType**> usualCamera;
        fr::ChangeGate<std::string> whyGate;
        fr::FovWatch fov;

        bool controlRay = false;
        std::map<ZEntityType**, fr::ChangeGate<std::string>> sight; // keyed only, never read through
        size_t staleActors = 0;

        bool walking = false; // the descriptor walk, one brick a frame
        size_t nextBrick = 0;
        size_t walked = 0;
        double walkMs = 0.0;
        std::array<size_t, 3> found {};

        fr::TimeStats rays;
        fr::TimeStats raysAll;
        fr::TimeStats frames;
        fr::TimeStats framesAll;
        fr::TimeStats polls;
        fr::TimeStats pollsAll;
        fr::TimeStats slowPolls;
        fr::TimeStats slowPollsAll;

        fr::LineCap suspectLines {40};
        fr::LineCap keywordLines {300};
        fr::LineCap eventLines {150};     // payloads
        fr::LineCap eventNameLines {600}; // names only
        fr::LineCap cacheLines {40};
        fr::LineCap keywordChangeLines {600};
        fr::LineCap doingLines {800};
        fr::LineCap tellEntityLines {120};
        fr::LineCap pinLines {800};
        fr::LineCap valueLines {400};
        fr::LineCap inViewLines {400};
        fr::LineCap descriptorLines {60};
        fr::LineCap signalLines {200};
        fr::LineCap cameraLines {300};
        fr::LineCap sightLines {800};
        fr::LineCap costLines {120};
    };

    void FrameTick(double p_GameSeconds);
    void DrainEvents();
    std::vector<Suspect> Suspects(std::vector<ActorRef>* p_Actors = nullptr);
    const std::vector<Suspect>& CachedSuspects();
    void ReadKeywordNames();
    void PollKeywords(double p_Now);
    void PollDoing();
    Doing ReadDoing(const Suspect& p_Suspect);
    void FindTellEntities();
    void PollWatchedValues();
    void DrainPins();
    void LogInView(const std::string& p_Text);
    void Dump();
    void LogSuspects(const std::vector<Suspect>& p_Suspects, const std::map<int32_t, std::string>& p_Names);
    void LogKeywords(const std::map<int32_t, std::string>& p_Names);
    void LogGlow(const std::vector<Suspect>& p_Suspects, const std::vector<ActorRef>& p_Actors);
    void WalkNextBrick();
    void LogDescriptor(ZEntityType** p_Entity, size_t p_Class, uint64_t p_Brick);
    void FindSignals();
    CameraState PollCamera(double p_Now);
    void PollSight(double p_Now, const CameraState& p_Camera);
    void CastRay(const std::array<float, 3>& p_From, const std::array<float, 3>& p_To, ZEntityType** p_Target,
                 bool p_Timed, std::string* p_State, std::string* p_Detail);
    void LogCost(bool p_Final);
    void Fault(const char* p_Step, uint32_t p_Code);

    bool m_On = false;
    std::atomic<bool> m_SceneOn {false}; // a showdown is loaded: its events are read

    // Game thread.
    bool m_Playing = false;
    Scene m_Scene;
    double m_RayUsThisTick = 0.0;  // left out of the frame's own time
    double m_SlowUsThisTick = 0.0; // the dumps and the walk, timed on their own lines
    bool m_RaysOff = false;        // a ray faulted: none for the rest of the session
    bool m_CameraOff = false;      // reading the camera faulted: not read for the rest of the session

    std::mutex m_EventMutex;
    std::vector<Event> m_Events; // for the next tick
    size_t m_EventsDropped = 0;

    ItemName m_ItemName;

    // The pin detours: watched entities by pointer (value: index into Scene::watched + 1), and the pins they queued.
    std::atomic<bool> m_PinsOn {false};
    fr::PinWatchTable<128> m_PinWatch; // written under m_PinMutex, read from any thread
    std::mutex m_PinMutex;
    std::vector<Pin> m_Pins;
    size_t m_PinsDropped = 0;
};
