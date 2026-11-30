#pragma once

// Diagnostics for the showdown prestige objective 135 "Arrange Meeting"
// (vanilla-buggy): the pure part of the meeting watch (src/mod/MeetingWatch.h).
// Logging only; nothing here changes the game.
//
// The evergreen_setup brick (TBLU 00C681E41ADBD918; docs/research/alertedfail/
// g_evergreen_setup.txt) holds the chain: Handler Speak > Feature_ArrangeMeeting
// (Diana's success and fail lines, each behind an event channel receiver),
// Target Setups for objectives > SuspectMeeting_PIPSystem (the suspect slots,
// the IActor transmitter, the timer) and the showdown intro's "No meeting".

#include "DianaBriefing.h" // BriefingGraph

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// The CPD's OptinPayoutObjective of "Arrange Meeting" (PrestigeCards.h).
inline constexpr int32_t kArrangeMeetingObjective = 135;

// Game seconds before and after a meeting-watch pin in which the game's events are logged.
inline constexpr double kMeetingEventWindowSeconds = 60.0;

// A watched sub-entity: of the evergreen_setup brick (found by id in its
// root), or of a template instantiated many times (instanced: every entity
// with the id is found by a walk of the loaded bricks; the burner phone, the
// phone core, each suspect's tagging helper, the payout objective config).
struct MeetingEntity {
    uint64_t id;
    std::string_view name;  // the authored name
    std::string_view where; // its template or parent, and what it does in the chain
    bool instanced = false;
};

// Every entity the meeting watch logs the pins of, in log order.
std::span<const MeetingEntity> MeetingWatchEntities();

// The watched entity with this sub-entity id, or null.
const MeetingEntity* FindMeetingEntity(uint64_t p_Id);

// The two suspect slots (ZValueInt under SuspectMeeting_PIPSystem): "ValueInt" and "ValueInt 2".
inline constexpr uint64_t kMeetingSuspectSlotId = 0x163a428e82a69f65ull;
inline constexpr uint64_t kMeetingSuspectSlot2Id = 0xdee57a48fb68cb80ull;

// "objective 135 (Arrange Meeting): THE ARRANGE MEETING OBJECTIVE" or
// "objective 117 (...): not 135"; "no prestige objective seen" when empty.
std::string MeetingObjectiveText(const std::optional<int32_t>& p_Objective);

// A name the brick dump lists: it contains Meeting, Arrange, Phone or Call (any case).
bool IsMeetingKeyword(std::string_view p_Name);

// The payout objective config's Objective (ZObjectiveCompletedEntity): its
// objective GUID property (0x3A2E3CDD, a ZGuid), logged at the walk.
inline constexpr uint64_t kMeetingObjectiveEntityId = 0x772cb8ddc9a52c47ull;
inline constexpr uint32_t kMeetingObjectiveGuidProperty = 0x3A2E3CDDu;
// The phone core's ValueInt_StepCount: its value is logged with the context.
inline constexpr uint64_t kMeetingPhoneStepCountId = 0x40aa139573fced21ull;

// An event logged whenever the mission's objective is 135, window or not:
// PrestigeObjective_*, Activate_*, ObjectiveCompleted, and any whose name
// contains Meeting or Arrange (Evergreen_Phone_MeetingStarted,
// Leader_In_Meeting, LeaderKilledGoingToMeeting).
bool IsMeetingEventAlways(std::string_view p_EventName);

// One of the game's events as kept for the window.
struct MeetingEvent {
    double time = 0.0; // game seconds
    std::string text;  // what the log line says
};

// The ±window around meeting-watch pins: an event within p_Window game
// seconds after the last pin is logged at once; any other is kept in a
// bounded buffer, and the next pin hands back the buffered ones from p_Window
// seconds before it. Not thread-safe (the owner locks).
class MeetingEventWindow {
public:
    MeetingEventWindow(double p_Window, size_t p_MaxBuffered);

    // An event at p_Time. True: log it now (it follows a pin within the
    // window). False: buffered (the oldest is dropped past the bound, and any
    // older than the window before this one).
    bool Add(double p_Time, std::string p_Text);

    // A pin at p_Time: the buffered events from p_Time - window on, oldest
    // first (the buffer is emptied); events until p_Time + window are logged
    // as they come.
    std::vector<MeetingEvent> OnPin(double p_Time);

    // Buffered events dropped for the size bound (never logged).
    size_t Dropped() const { return m_Dropped; }
    size_t Buffered() const { return m_Buffer.size(); }

    void Clear();

private:
    double m_Window;
    size_t m_MaxBuffered;
    std::deque<MeetingEvent> m_Buffer;
    bool m_HasPin = false;
    double m_LastPin = 0.0;
    size_t m_Dropped = 0;
};

// --- The burner phone 47 uses (logging and the fallback) ---
//
// A burner phone is spawned at runtime on a suspect (Helper_Evergreen_SuspectTagging's
// "Spawn Item"), so no walk of the loaded bricks finds it. Its item (repository
// item "Burner Phone Social" d2c67ad3, and the Business and Courier ones)
// holds the phone core (prop_evergreen_runtimes 006CE51695B184AE), which holds
// the burner phone helper (00784CD1766F2384) and its ItemCoreNoPhys (the
// ZHM5Item). The phone core's chain (its TBLU's connections):
//   PropHelper_QuestItem_PhoneCall_SuspectPhone .Started -> Started .SetTrue;
//   the agenda channel's true / false -> ValueInt_StepCount .Increment / .Decrement;
//   ValueBool_Operation (Started, a count above 0, Active playOnce) .OnTrue ->
//   Evergreen_Phone_MeetingStarted .Trigger (a ZContractsEventEntity: the
//   contract event "Evergreen_Phone_MeetingStarted", which completes the
//   objective 70416644, Arrange Meeting); .OnFalse -> SignalFork_Void .Out03 ->
//   Active playOnce .SetFalse, .Out06 -> Started .SetFalse (spent for good).

// Feature_ArrangeMeeting's meeting SUCCESS receiver (evergreen_setup): Diana's "meeting arranged" line.
inline constexpr uint64_t kMeetingSuccessReceiverId = 0xbe29f7d3805aea64ull;
// The phone core's Started (ValueBool_Basic): set when 47 uses that phone.
inline constexpr uint64_t kMeetingPhoneStartedId = 0xdb68b5d63d2fbd4eull;
// The phone core's Evergreen_Phone_MeetingStarted (ZContractsEventEntity).
inline constexpr uint64_t kMeetingPhoneEventId = 0xfebcc4586e022a8full;
// The contract event it sends (Peacock's EvergreenGameChangerProperties: the
// objective 70416644 goes Start -> Success on it, and fails only on MissionFailed_Event).
inline constexpr std::string_view kMeetingStartedEvent = "Evergreen_Phone_MeetingStarted";

// One of the burner phone's or phone core's entities (watched for each phone 47 picks up).
bool IsMeetingPhoneEntity(uint64_t p_Id);

// An ItemPickedUp's item name that is a burner phone ("Secret Burner Phone"; any case).
bool IsBurnerPhoneItemName(std::string_view p_ItemName);

// The showdown leader's escape, from the contract events (Peacock's
// SuspectEscaping: LeaderEscaping starts it, LeaderDeadEscaping_Event,
// LeaderPacifiedEscaping_Event and LeaderEscaped_Event end it).
enum class LeaderEscape : uint8_t {
    None,        // no escape seen
    Escaping,    // LeaderEscaping (sent again as the distance changes)
    Escaped,     // LeaderEscaped_Event: the leader is gone
    DownEscaping // LeaderDeadEscaping_Event / LeaderPacifiedEscaping_Event
};

// The escape state after the event p_EventName (unchanged for any other event).
LeaderEscape LeaderEscapeAfter(LeaderEscape p_State, std::string_view p_EventName);

const char* LeaderEscapeName(LeaderEscape p_State); // "none", "escaping", "escaped", "down while escaping"

// --- The fallback (arrange_meeting_fix) ---
//
// The game confirms a meeting (Feature_ArrangeMeeting's success receiver,
// Diana's "meeting arranged") but its phone never sends
// Evergreen_Phone_MeetingStarted, so Arrange Meeting fails. kMeetingFixDelaySeconds
// of game time after the success receiver, the fallback fires the used
// phone's Evergreen_Phone_MeetingStarted .Trigger itself (the vanilla path:
// the contract's state machine completes the objective and pays it).

inline constexpr double kMeetingFixDelaySeconds = 1.0;

// The leader (the showdown's contract target), as the actor reads find it.
// Diagnostics only: the decision fires whatever the leader's state.
enum class MeetingLeader : uint8_t {
    Unknown, // no contract target found (or not readable)
    Alive,
    Down, // dead or knocked out (its alive bit is false)
};

// What the decision needs, read when the delay has passed.
struct MeetingFixFacts {
    bool settingOn = false;                        // arrange_meeting_fix
    std::optional<int32_t> objective;              // the live prestige objective
    bool meetingEventSent = false;                 // Evergreen_Phone_MeetingStarted was seen this load
    MeetingLeader leader = MeetingLeader::Unknown; // not a gate (any leader state fires)
    LeaderEscape escape = LeaderEscape::None;
    bool phoneFound = false; // a picked-up phone's Evergreen_Phone_MeetingStarted entity is known
};

enum class MeetingFixAction : uint8_t {
    Fire,      // fire the phone's Evergreen_Phone_MeetingStarted .Trigger
    NotNeeded, // the event was already sent, or the fallback already fired
    Skip,      // something says not to (why says what)
};

const char* MeetingFixActionName(MeetingFixAction p_Action); // "FIRE", "not needed", "skipped"

struct MeetingFixDecision {
    MeetingFixAction action = MeetingFixAction::Skip;
    std::string why;
};

// The decision for one success receiver, in this order: the event already
// sent or the fallback already fired (not needed); the setting off, the
// objective not 135, the leader escaping, escaped or down while escaping, no
// phone found (skipped); else fire. The leader being alive, dead, knocked out
// or not found does not matter.
MeetingFixDecision DecideMeetingFix(const MeetingFixFacts& p_Facts, bool p_AlreadyFired);

// The fallback's state for one load. The success receiver starts a wait (a
// later one while waiting changes nothing); kMeetingFixDelaySeconds after it,
// Poll decides once. Fire and NotNeeded end it for the load (it never fires
// twice); after Skip, the next success receiver starts a new wait.
class MeetingFix {
public:
    void Reset();

    // The success receiver fired at p_Now (game seconds). True when it starts a wait.
    bool OnSuccessReceiver(double p_Now);

    // Evergreen_Phone_MeetingStarted was sent (by the game or the fallback).
    void OnMeetingStarted() { m_EventSent = true; }

    bool EventSent() const { return m_EventSent; }
    bool Fired() const { return m_Fired; }
    bool Waiting() const { return m_Waiting; }

    // A wait has lasted kMeetingFixDelaySeconds at p_Now (Poll decides now).
    bool Due(double p_Now) const { return m_Waiting && p_Now - m_Since >= kMeetingFixDelaySeconds; }

    // At p_Now: the decision when a wait has lasted kMeetingFixDelaySeconds,
    // else empty. p_Facts' meetingEventSent is or'd with what OnMeetingStarted saw.
    std::optional<MeetingFixDecision> Poll(double p_Now, MeetingFixFacts p_Facts);

private:
    bool m_Waiting = false;
    bool m_Done = false; // fired or not needed: nothing more this load
    bool m_Fired = false;
    bool m_EventSent = false;
    double m_Since = 0.0;
};

// The lines of the brick dump for one template blueprint: each sub-entity
// whose name IsMeetingKeyword ("entity #<index> <id> \"<name>\""), then each
// pin connection or forwarding from or to one of them, or whose pin name is
// a keyword ("link <kind> \"<from>\" (<id>) .<pin> -> \"<to>\" (<id>) .<pin>").
// At most p_MaxLines; a last line says how many more were left out.
// *p_Matched: the matching sub-entities.
std::vector<std::string> MeetingGraphLines(const BriefingGraph& p_Graph, size_t p_MaxLines, size_t* p_Matched);

} // namespace fr
