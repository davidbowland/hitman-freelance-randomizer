#pragma once

// Diagnostics for the showdown prestige objective 135 "Arrange Meeting"
// (vanilla-buggy), and its fallback (arrange_meeting_fix, below: the only part
// that changes the game). Every line is written under log_prestige_cards
// (LogTopic::PrestigeCards) and starts with "meeting watch" or "meeting fix".
//
// - In every Freelancer mission (from eLoading_SceneStarted): each pin of the
//   evergreen_setup brick's meeting chain (fr::MeetingWatchEntities) with game
//   time and wall-clock time, and the actor (name, position) a pin carries
//   when it carries an entity reference ("meeting watch pin:"). In a showdown
//   whose objective is 135, a walk of the loaded bricks also watches every
//   instance of the instanced entities (burner phone, phone core, each
//   suspect's tagging helper, the payout objective config) and logs the
//   Objective's GUID ("meeting watch walk:").
// - The mission's prestige objective (the live CPD's OptinPayoutObjective),
//   at the load and whenever it changes ("meeting watch: mission ...").
// - When it is 135: every PrestigeObjective_* (or Meeting / Arrange) event,
//   and every other event within 60 s of game time before or after a
//   meeting-watch pin ("meeting watch event:"); the "before" half from a
//   bounded buffer.
// - A showdown with 135: once per LoadScene, each loaded blueprint's
//   sub-entities named Meeting, Arrange, Phone or Call and their links
//   ("meeting watch dump:"): copied while the scene's factories are built,
//   else read from the bricks' resident blueprints at scene start.
// - After a frame with meeting-watch pins: the map variant, the door locks
//   moved and the suspect slots' values ("meeting watch context:").
// - While the objective is 135: each burner phone 47 picks up (its item's
//   OwnedByHitman or OnEquip output): the item's owners are climbed until one
//   holds a phone core (Evergreen_Phone_MeetingStarted), and that phone's
//   burner phone and phone core entities are watched like the others; the
//   state that gates the meeting (ValueBool_Operation, Started, Active
//   playOnce, ValueInt_StepCount, NoMeetingCalled, HeroReachableCondition) is
//   logged at the pickup and after each confirmed meeting ("meeting watch
//   phone:").
// Every kind of line has its own cap per load.
//
// The fallback (arrange_meeting_fix, on by default; the only part that changes
// the game): while the live prestige objective is 135, the phone search and
// the success receiver are watched even with log_prestige_cards off, and
// fr::MeetingFix decides, kMeetingFixDelaySeconds after Feature_ArrangeMeeting's
// success receiver, whether to fire the used phone's
// Evergreen_Phone_MeetingStarted .Trigger (the vanilla path: the contract's
// state machine completes the objective). Every decision is logged
// ("meeting fix:", log_prestige_cards).

#include "../core/MeetingWatch.h"
#include "PinWatchTable.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

class ZDynamicObject;
class ZObjectRef;
struct STemplateEntityBlueprint;
struct STypeID;

class MeetingWatch {
public:
    using ObjectiveSource = std::function<std::optional<int32_t>()>;
    using ContextSource = std::function<std::string()>;

    // At init. p_Objective: the live OptinPayoutObjective (any time on the
    // game thread); p_Context: the map variant and door lock text (game thread).
    void SetSources(ObjectiveSource p_Objective, ContextSource p_Context);

    // At config load: arrange_meeting_fix.
    void Configure(bool p_Fix) { m_FixOn.store(p_Fix, std::memory_order_relaxed); }

    // Whether log_prestige_cards is on: only the fallback's part is armed otherwise.
    static bool Wanted();

    // Game thread, in the LoadScene detour: forgets the last load; for a
    // showdown whose objective is already 135, copies the meeting names of
    // the blueprints built from now on.
    void OnLoadScene(const std::string& p_Scene, bool p_IsMission) noexcept;

    // The blueprint factory constructor hook, any thread. One relaxed load when not copying.
    bool CaptureOn() const noexcept { return m_CaptureOn.load(std::memory_order_relaxed); }
    void OnBlueprintBuilt(const STemplateEntityBlueprint* p_Blueprint) noexcept;

    // Game thread, from the SetLoadingStage detour.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept;

    // Game thread, at a scene clear.
    void OnSceneClear() noexcept;

    // Game thread, every frame.
    void Tick(double p_Dt) noexcept;

    // Hot path: one relaxed load when nothing is watched.
    bool PinsOn() const noexcept { return m_PinsOn.load(std::memory_order_relaxed); }
    void OnPin(const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data, bool p_Input) noexcept;

    // One relaxed load unless the mission's objective is 135.
    bool EventsOn() const noexcept { return m_EventsOn.load(std::memory_order_relaxed); }
    void OnEventSent(uint32_t p_EventIndex, const ZDynamicObject& p_Event) noexcept;

private:
    static constexpr size_t kMaxPinLines = 400;
    static constexpr size_t kMaxEventLines = 600;
    static constexpr size_t kMaxContextLines = 40;
    static constexpr size_t kMaxObjectiveLines = 12;
    static constexpr size_t kMaxDumpLines = 1500;
    static constexpr size_t kMaxDumpLinesPerBlueprint = 300;
    static constexpr size_t kMaxCapturedBlueprints = 20'000; // blueprints scanned per load, at most
    static constexpr size_t kMaxBufferedEvents = 300;
    // Instanced entities the scene start walk watches, at most: a Berlin showdown has 316 (12 suspect tagging
    // helpers, 110 payout objective configs). The table holds 1024; the rest is kept for the phones 47 picks up.
    static constexpr uint32_t kMaxInstanced = 900;
    static constexpr size_t kMaxPhones = 8;            // burner phones 47 picks up, watched per load
    static constexpr size_t kMaxPhoneCandidates = 256; // items 47 picks up or equips, searched per load
    static constexpr size_t kPhoneClimb = 6;           // owners climbed from an item to its phone core
    static constexpr size_t kPhoneWalkCap = 4'000;     // entities one owner's walk visits
    static constexpr size_t kMaxPhoneLines = 80;
    static constexpr size_t kMaxFixLines = 40;
    // Game time after a fire to say whether the event came, and after a burner phone's ItemPickedUp to say
    // whether its phone was found.
    static constexpr double kFixCheckSeconds = 3.0;
    static constexpr double kPickupCheckSeconds = 3.0;
    static constexpr size_t kMaxStepCounts = 4; // phone core step counts read for the context line
    static constexpr size_t kMaxEventChars = 400;
    static constexpr double kContextEverySeconds = 5.0; // game time between context lines
    static constexpr double kObjectiveEverySeconds = 1.0;

    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context);
    void Arm(ZEntitySceneContext* p_Context);
    void WalkInstances(const char* p_When);
    void Disarm();
    void CheckObjective(const char* p_When);
    void Dump();
    void LogContext();
    ZEntityType** SetupEntity(uint64_t p_Id) const; // a found evergreen_setup entity, or null

    // A burner phone 47 picked up: its entities by fr::MeetingWatchEntities() index (null when not found).
    struct Phone {
        uint32_t number = 0;           // 1, 2, ...: the instance number of its watched entities
        ZEntityType** item = nullptr;  // the entity whose OwnedByHitman / OnEquip found it
        ZEntityType** owner = nullptr; // the owner whose tree holds its phone core
        double pickedAt = 0.0;         // game seconds
        std::vector<ZEntityType**> entities;
        ZEntityType** Entity(uint64_t p_Id) const;
    };

    // An item that sent OwnedByHitman or OnEquip (p_Pin), searched for a phone core at the next tick.
    struct Candidate {
        ZEntityType** entity = nullptr;
        uint32_t pin = 0;
    };

    void QueueCandidate(ZEntityType** p_Entity, uint32_t p_Pin);
    void SearchPhones();
    void SearchPhone(ZEntityType** p_Item, uint32_t p_Pin);
    std::string PhoneStateText(const Phone& p_Phone) const;
    void LogPhoneState(const char* p_When);
    const Phone* UsedPhone(std::string* p_How) const;
    fr::MeetingLeader ReadLeader(std::string* p_Text) const;
    void FixTick(double p_Now);
    void Fire(const Phone& p_Phone, const std::string& p_How, double p_Now);
    std::string StepCountsText() const;
    bool TakeLine(std::atomic<size_t>& p_Count, size_t p_Max, const char* p_What);
    void EventLine(const fr::MeetingEvent& p_Event, const char* p_Why);

    ObjectiveSource m_Objective;
    ContextSource m_Context;

    // This load (game thread, unless atomic).
    std::string m_Scene; // as LoadScene or the stage's context named it
    bool m_Mission = false;
    bool m_Showdown = false;
    bool m_Armed = false;
    bool m_Dumped = false;  // the dump ran for this LoadScene
    bool m_Walked = false;  // the instance walk ran for this arm
    bool m_LogPins = false; // the logging has entities watched (evergreen_setup's, or the walk's)
    std::optional<int32_t> m_LastObjective;
    bool m_ObjectiveLogged = false;
    double m_ObjectiveIn = 0.0;
    double m_ContextIn = 0.0;
    ZEntitySceneContext* m_SceneContext = nullptr; // between eLoading_SceneStarted and the clear
    std::vector<ZEntityType**> m_Entities;         // the setup brick's, by fr::MeetingWatchEntities() index
    std::vector<ZEntityType**> m_StepCounts;       // the phone cores' ValueInt_StepCount instances

    // The fallback and the phone search (game thread, unless atomic).
    std::atomic<bool> m_FixOn {true};           // arrange_meeting_fix
    std::atomic<bool> m_PhoneSearch {false};    // the objective is 135: items 47 picks up are searched
    std::atomic<bool> m_SuccessPending {false}; // the success receiver fired since the last tick
    std::atomic<bool> m_MeetingSent {false};    // Evergreen_Phone_MeetingStarted was seen this load
    std::atomic<uint8_t> m_Escape {0};          // fr::LeaderEscape
    std::atomic<uint32_t> m_LastStarted {0};    // the phone number whose Started was last set (0: none)
    std::atomic<uint32_t> m_BurnerPickups {0};  // ItemPickedUp events of a burner phone this load
    std::mutex m_CandidateMutex;
    std::vector<Candidate> m_Candidates; // every item queued this load (under m_CandidateMutex)
    size_t m_CandidatesTaken = 0;        // how many of them the ticks have searched (under m_CandidateMutex)
    std::vector<Phone> m_Phones;
    fr::MeetingFix m_Fix;
    double m_FireCheckAt = -1.0;   // game seconds; < 0: no fire to check
    uint32_t m_PickupsChecked = 0; // burner phone pickups checked against the phones found
    double m_PickupCheckAt = -1.0;
    std::atomic<size_t> m_PhoneLines {0};
    std::atomic<size_t> m_FixLines {0};

    std::atomic<bool> m_PinsOn {false};
    std::atomic<bool> m_EventsOn {false};
    std::atomic<bool> m_CaptureOn {false};
    std::atomic<double> m_PlaySeconds {0.0};
    std::atomic<bool> m_ContextPending {false};
    std::atomic<const STypeID*> m_ActorType {nullptr};
    // entity -> (index + 1 into fr::MeetingWatchEntities()) | (instance number << 8)
    fr::PinWatchTable<2048> m_Watch;

    std::atomic<size_t> m_PinLines {0};
    std::atomic<size_t> m_EventLines {0};
    std::atomic<size_t> m_ContextLines {0};
    std::atomic<size_t> m_ObjectiveLines {0};
    std::atomic<size_t> m_Pins {0};   // pins seen this load
    std::atomic<size_t> m_Events {0}; // events seen while 135

    // Shared with the hooks.
    std::mutex m_WindowMutex;
    fr::MeetingEventWindow m_Window {fr::kMeetingEventWindowSeconds, kMaxBufferedEvents};

    std::mutex m_CaptureMutex;
    std::vector<std::string> m_Captured; // dump lines copied while the factories were built
    size_t m_CapturedBlueprints = 0;
    size_t m_CapturedMatches = 0;
    size_t m_CaptureFaults = 0;
};
