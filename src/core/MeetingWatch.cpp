#include "MeetingWatch.h"

#include "PrestigeCards.h"
#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdio>
#include <utility>

namespace fr {

namespace {

// Ids and names from build-variants/json/00C681E41ADBD918.TBLU.json (the
// evergreen_setup brick's blueprint) and its graph dump g_evergreen_setup.txt.
constexpr std::array<MeetingEntity, 35> kEntities {{
    // Feature_ArrangeMeeting (Handler Speak): Diana's lines.
    {0x322551f636e00a4dull, "Feature_ArrangeMeeting", "Handler Speak; Diana's meeting lines"},
    {kMeetingSuccessReceiverId, "EventChannelReceiver_void_14",
     "Feature_ArrangeMeeting; meeting SUCCESS receiver -> ED018_MeetArrange_01 .Poll"},
    {0xb19f50becfe7bc99ull, "ED018_MeetArrange_01", "Feature_ArrangeMeeting; Diana's meeting-arranged line"},
    {0xb7fcec72077689a4ull, "EventToken_Evergreen_DianaSpeak_MeetingSuccess", "Feature_ArrangeMeeting"},
    {0x529e6b93e4da375full, "EventChannelReceiver_void_15",
     "Feature_ArrangeMeeting; meeting FAIL receiver -> ED019_MeetFail_01 .Poll"},
    {0xe2a5477e0d6d868aull, "ED019_MeetFail_01", "Feature_ArrangeMeeting; Diana's meeting-failed line"},
    {0x2df108bcede01038ull, "EventToken_Evergreen_DianaSpeak_MeetingFail", "Feature_ArrangeMeeting"},
    // SuspectMeeting_PIPSystem (Target Setups for objectives): the suspects going to the meeting.
    {0x01c1b40d6000ace7ull, "SuspectMeeting_PIPSystem", "Target Setups for objectives"},
    {0x45a5c44a95737f54ull, "EventChannelTransmitter_IActor",
     "SuspectMeeting_PIPSystem; ActorStandIn N .OnGetIActor -> .TransmitEvent"},
    {0xab8e4be3d4d79a9eull, "EventChannelReceiver_IActor",
     "SuspectMeeting_PIPSystem; .EventReceived -> ActorStandIn .SetIActor"},
    {kMeetingSuspectSlotId, "ValueInt", "SuspectMeeting_PIPSystem; suspect slot"},
    {kMeetingSuspectSlot2Id, "ValueInt 2", "SuspectMeeting_PIPSystem; suspect slot"},
    {0x62879f31f90ac86bull, "SuspectGoingToMeeting", "SuspectMeeting_PIPSystem"},
    {0x1b8d9c162a0e77deull, "TimerConditional", "SuspectMeeting_PIPSystem; .TimeOut -> ValueInt_StepCount_01"},
    {0x37f4263d419ffeafull, "ValueInt_Comparator", "SuspectMeeting_PIPSystem"},
    // Showdown identifiers (Evergreen_DianaIntroSpeak): the intro's meeting branch.
    {0x55195899ef8deb52ull, "No meeting",
     "Showdown identifiers; .PollFalse -> AOL_ed051_agenderA, .PollTrue -> AOL_ed029_idA"},
    // The burner phone (prophelper_questitem_phonecall_suspectphone 00784CD1766F2384).
    {0xa5d0d4b6de656dadull, "SignalFork_Void", "burner phone; .Out02 places the phone, .Out06 sends the meeting call",
     true},
    {0xc70e78aec303a36aull, "EventChannelTransmitter_void_01", "burner phone; the meeting call (from .Out06)", true},
    {0xcfe1b11d2360d990ull, "NoMeetingCalled", "burner phone", true},
    {0x300f762fa67f2ce0ull, "HeroReachableCondition", "burner phone", true},
    // Each suspect's tagging helper (helper_evergreen_suspecttagging 000AF2B95F90F1ED, group ArrangeMeeting).
    {0x9f6058f5d34bda93ull, "EventChannelReceiver_void", "suspect tagging; Business call receiver", true},
    {0xdd6301a6b638bbf2ull, "EventChannelReceiver_void_02", "suspect tagging; Social call receiver", true},
    {0xb230823f25d103d6ull, "EventChannelReceiver_void_01", "suspect tagging; Courier call receiver", true},
    {0x62969968dfdf3848ull, "Enable", "suspect tagging; ArrangeMeeting", true},
    {0x1c286ac2ca7560b9ull, "IsActive", "suspect tagging; ArrangeMeeting", true},
    {0xd5f5aaeeb0c8ea68ull, "SetPosition", "suspect tagging; ArrangeMeeting", true},
    {0xd8bf5ebad5aa4923ull, "DramaSituation", "suspect tagging; ArrangeMeeting (start, stop, timeout, done)", true},
    {0x0205c8ab8871a93full, "ActApproachDistanceCondition", "suspect tagging; ArrangeMeeting (4 m)", true},
    // The phone core (006CE51695B184AE).
    {kMeetingPhoneStartedId, "Started", "phone core; .SetTrue when 47 uses this phone", true},
    {kMeetingPhoneStepCountId, "ValueInt_StepCount", "phone core", true},
    {0x70ab2c79a5d34c71ull, "ValueBool_Operation", "phone core (OnTrue / OnFalse)", true},
    {0xe605d968448d0d0bull, "Active playOnce", "phone core", true},
    {kMeetingPhoneEventId, "Evergreen_Phone_MeetingStarted",
     "phone core; the contract event entity (.Trigger from ValueBool_Operation .OnTrue)", true},
    // The payout objective config (helper_evergreen_payoutobjective_configuration 009C220C537C2E03).
    {kMeetingObjectiveEntityId, "Objective", "payout objective config (ZObjectiveCompletedEntity)", true},
    {0x4e7a3ae05bea23efull, "VoidSignalOnce", "payout objective config", true},
}};

// The burner phone's and the phone core's entities in kEntities (a picked-up phone's walk watches them).
constexpr std::array<uint64_t, 9> kPhoneEntities {
    0xa5d0d4b6de656dadull, 0xc70e78aec303a36aull,  0xcfe1b11d2360d990ull,
    0x300f762fa67f2ce0ull, kMeetingPhoneStartedId, kMeetingPhoneStepCountId,
    0x70ab2c79a5d34c71ull, 0xe605d968448d0d0bull,  kMeetingPhoneEventId,
};

constexpr std::array<std::string_view, 4> kKeywords {"Meeting", "Arrange", "Phone", "Call"};

std::string IdText(uint64_t p_Id) {
    char s_Text[24];
    std::snprintf(s_Text, sizeof(s_Text), "%016" PRIx64, p_Id);
    return s_Text;
}

const char* KindText(BriefingLinkKind p_Kind) {
    switch (p_Kind) {
        case BriefingLinkKind::Connection: return "connection";
        case BriefingLinkKind::OutputForwarding: return "output forwarding";
        case BriefingLinkKind::InputForwarding: return "input forwarding";
    }

    return "?";
}

} // namespace

std::span<const MeetingEntity> MeetingWatchEntities() {
    return kEntities;
}

const MeetingEntity* FindMeetingEntity(uint64_t p_Id) {
    for (const MeetingEntity& s_Entity : kEntities) {
        if (s_Entity.id == p_Id)
            return &s_Entity;
    }

    return nullptr;
}

std::string MeetingObjectiveText(const std::optional<int32_t>& p_Objective) {
    if (!p_Objective)
        return "no prestige objective seen";

    std::string s_Text = "objective " + PrestigeChoiceText(*p_Objective);

    if (*p_Objective == kArrangeMeetingObjective)
        return s_Text + ": THE ARRANGE MEETING OBJECTIVE";

    return s_Text + ": not 135";
}

bool IsMeetingKeyword(std::string_view p_Name) {
    return std::any_of(kKeywords.begin(), kKeywords.end(),
                       [&](std::string_view p_Keyword) { return ContainsNoCase(p_Name, p_Keyword); });
}

bool IsMeetingEventAlways(std::string_view p_EventName) {
    return StartsWithNoCase(p_EventName, "PrestigeObjective_") || StartsWithNoCase(p_EventName, "Activate_") ||
           EqualsNoCase(p_EventName, "ObjectiveCompleted") || ContainsNoCase(p_EventName, "Meeting") ||
           ContainsNoCase(p_EventName, "Arrange");
}

bool IsMeetingPhoneEntity(uint64_t p_Id) {
    return std::find(kPhoneEntities.begin(), kPhoneEntities.end(), p_Id) != kPhoneEntities.end();
}

bool IsBurnerPhoneItemName(std::string_view p_ItemName) {
    return ContainsNoCase(p_ItemName, "Burner Phone");
}

LeaderEscape LeaderEscapeAfter(LeaderEscape p_State, std::string_view p_EventName) {
    if (p_EventName == "LeaderEscaping")
        return p_State == LeaderEscape::None ? LeaderEscape::Escaping : p_State;

    if (p_EventName == "LeaderEscaped_Event")
        return LeaderEscape::Escaped;

    if (p_EventName == "LeaderDeadEscaping_Event" || p_EventName == "LeaderPacifiedEscaping_Event")
        return LeaderEscape::DownEscaping;

    return p_State;
}

const char* LeaderEscapeName(LeaderEscape p_State) {
    switch (p_State) {
        case LeaderEscape::None: return "none";
        case LeaderEscape::Escaping: return "escaping";
        case LeaderEscape::Escaped: return "escaped";
        case LeaderEscape::DownEscaping: return "down while escaping";
    }

    return "?";
}

const char* MeetingFixActionName(MeetingFixAction p_Action) {
    switch (p_Action) {
        case MeetingFixAction::Fire: return "FIRE";
        case MeetingFixAction::NotNeeded: return "not needed";
        case MeetingFixAction::Skip: return "skipped";
    }

    return "?";
}

MeetingFixDecision DecideMeetingFix(const MeetingFixFacts& p_Facts, bool p_AlreadyFired) {
    using A = MeetingFixAction;

    if (p_Facts.meetingEventSent)
        return {A::NotNeeded, "Evergreen_Phone_MeetingStarted was already sent (the game started the meeting)"};

    if (p_AlreadyFired)
        return {A::NotNeeded, "the fallback already fired this mission"};

    if (!p_Facts.settingOn)
        return {A::Skip, "arrange_meeting_fix is off"};

    if (p_Facts.objective != kArrangeMeetingObjective)
        return {A::Skip, "the prestige objective is not 135 (" + MeetingObjectiveText(p_Facts.objective) + ")"};

    // The leader's state (found, alive, down) is not a gate: a confirmed call completes the objective either way.
    if (p_Facts.escape == LeaderEscape::Escaping)
        return {A::Skip, "the leader is escaping"};

    if (p_Facts.escape == LeaderEscape::Escaped)
        return {A::Skip, "the leader escaped"};

    if (p_Facts.escape == LeaderEscape::DownEscaping)
        return {A::Skip, "the leader went down while escaping"};

    if (!p_Facts.phoneFound)
        return {A::Skip, "no burner phone 47 picked up is known (its Evergreen_Phone_MeetingStarted entity)"};

    return {A::Fire, "the meeting was confirmed but Evergreen_Phone_MeetingStarted was not sent"};
}

void MeetingFix::Reset() {
    *this = MeetingFix();
}

bool MeetingFix::OnSuccessReceiver(double p_Now) {
    if (m_Done || m_Waiting)
        return false;

    m_Waiting = true;
    m_Since = p_Now;
    return true;
}

std::optional<MeetingFixDecision> MeetingFix::Poll(double p_Now, MeetingFixFacts p_Facts) {
    if (!Due(p_Now))
        return std::nullopt;

    m_Waiting = false;
    p_Facts.meetingEventSent = p_Facts.meetingEventSent || m_EventSent;
    MeetingFixDecision s_Decision = DecideMeetingFix(p_Facts, m_Fired);

    if (s_Decision.action == MeetingFixAction::Fire)
        m_Fired = true;

    if (s_Decision.action != MeetingFixAction::Skip)
        m_Done = true;

    return s_Decision;
}

MeetingEventWindow::MeetingEventWindow(double p_Window, size_t p_MaxBuffered)
    : m_Window(p_Window), m_MaxBuffered(std::max<size_t>(p_MaxBuffered, 1)) {}

bool MeetingEventWindow::Add(double p_Time, std::string p_Text) {
    if (m_HasPin && p_Time >= m_LastPin && p_Time <= m_LastPin + m_Window)
        return true;

    // Too old for any later pin's window: gone without counting as dropped.
    while (!m_Buffer.empty() && m_Buffer.front().time < p_Time - m_Window)
        m_Buffer.pop_front();

    if (m_Buffer.size() >= m_MaxBuffered) {
        m_Buffer.pop_front();
        ++m_Dropped;
    }

    m_Buffer.push_back({p_Time, std::move(p_Text)});
    return false;
}

std::vector<MeetingEvent> MeetingEventWindow::OnPin(double p_Time) {
    std::vector<MeetingEvent> s_Out;

    for (MeetingEvent& s_Event : m_Buffer) {
        if (s_Event.time >= p_Time - m_Window && s_Event.time <= p_Time)
            s_Out.push_back(std::move(s_Event));
    }

    m_Buffer.clear();
    m_HasPin = true;
    m_LastPin = p_Time;
    return s_Out;
}

void MeetingEventWindow::Clear() {
    m_Buffer.clear();
    m_HasPin = false;
    m_LastPin = 0.0;
    m_Dropped = 0;
}

std::vector<std::string> MeetingGraphLines(const BriefingGraph& p_Graph, size_t p_MaxLines, size_t* p_Matched) {
    std::vector<std::string> s_All;
    std::vector<bool> s_Match(p_Graph.ids.size(), false);
    size_t s_Matched = 0;

    for (size_t i = 0; i < p_Graph.ids.size() && i < p_Graph.names.size(); ++i) {
        if (!IsMeetingKeyword(p_Graph.names[i]))
            continue;

        s_Match[i] = true;
        ++s_Matched;
        s_All.push_back("entity #" + std::to_string(i) + " " + IdText(p_Graph.ids[i]) + " \"" + p_Graph.names[i] +
                        "\"");
    }

    const auto s_Name = [&](int32_t p_Index) -> std::string {
        if (p_Index < 0 || static_cast<size_t>(p_Index) >= p_Graph.ids.size())
            return "#" + std::to_string(p_Index);

        const size_t s_At = static_cast<size_t>(p_Index);
        const std::string_view s_Authored = s_At < p_Graph.names.size() ? p_Graph.names[s_At] : std::string_view();
        return "\"" + std::string(s_Authored) + "\" (" + IdText(p_Graph.ids[s_At]) + ")";
    };
    const auto s_Matches = [&](int32_t p_Index) {
        return p_Index >= 0 && static_cast<size_t>(p_Index) < s_Match.size() && s_Match[static_cast<size_t>(p_Index)];
    };

    for (const BriefingLink& s_Link : p_Graph.links) {
        if (!s_Matches(s_Link.from) && !s_Matches(s_Link.to) && !IsMeetingKeyword(s_Link.fromPin) &&
            !IsMeetingKeyword(s_Link.toPin))
            continue;

        s_All.push_back(std::string("link ") + KindText(s_Link.kind) + " " + s_Name(s_Link.from) + " ." +
                        s_Link.fromPin + " -> " + s_Name(s_Link.to) + " ." + s_Link.toPin);
    }

    if (p_Matched)
        *p_Matched = s_Matched;

    if (s_All.size() <= p_MaxLines)
        return s_All;

    const size_t s_Keep = p_MaxLines > 0 ? p_MaxLines - 1 : 0;
    const size_t s_Left = s_All.size() - s_Keep;
    s_All.resize(s_Keep);

    if (p_MaxLines > 0)
        s_All.push_back("... " + std::to_string(s_Left) + " more lines not logged (cap " + std::to_string(p_MaxLines) +
                        ")");

    return s_All;
}

} // namespace fr
