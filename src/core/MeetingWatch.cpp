#include "MeetingWatch.h"

#include "PrestigeCards.h"
#include "TextNoCase.h"

#include <algorithm>
#include <array>

namespace fr {

namespace {

// Ids and names from build-variants/json/00C681E41ADBD918.TBLU.json (the
// evergreen_setup brick's blueprint) and its graph dump g_evergreen_setup.txt.
constexpr std::array<MeetingEntity, 10> kEntities {{
    // Feature_ArrangeMeeting (Handler Speak): the meeting SUCCESS receiver -> ED018_MeetArrange_01 .Poll.
    {kMeetingSuccessReceiverId, "EventChannelReceiver_void_14"},
    // The burner phone (prophelper_questitem_phonecall_suspectphone 00784CD1766F2384).
    {0xa5d0d4b6de656dadull, "SignalFork_Void", true}, // .Out02 places the phone, .Out06 sends the meeting call
    {0xc70e78aec303a36aull, "EventChannelTransmitter_void_01", true}, // the meeting call (from .Out06)
    {0xcfe1b11d2360d990ull, "NoMeetingCalled", true},
    {0x300f762fa67f2ce0ull, "HeroReachableCondition", true},
    // The phone core (006CE51695B184AE).
    {kMeetingPhoneStartedId, "Started", true}, // .SetTrue when 47 uses this phone
    {kMeetingPhoneStepCountId, "ValueInt_StepCount", true},
    {0x70ab2c79a5d34c71ull, "ValueBool_Operation", true}, // OnTrue / OnFalse
    {0xe605d968448d0d0bull, "Active playOnce", true},
    // The contract event entity (.Trigger from ValueBool_Operation .OnTrue).
    {kMeetingPhoneEventId, "Evergreen_Phone_MeetingStarted", true},
}};

// The burner phone's and the phone core's entities in kEntities (a picked-up phone's walk watches them).
constexpr std::array<uint64_t, 9> kPhoneEntities {
    0xa5d0d4b6de656dadull, 0xc70e78aec303a36aull,  0xcfe1b11d2360d990ull,
    0x300f762fa67f2ce0ull, kMeetingPhoneStartedId, kMeetingPhoneStepCountId,
    0x70ab2c79a5d34c71ull, 0xe605d968448d0d0bull,  kMeetingPhoneEventId,
};

} // namespace

std::span<const MeetingEntity> MeetingWatchEntities() {
    return kEntities;
}

std::string MeetingObjectiveText(const std::optional<int32_t>& p_Objective) {
    if (!p_Objective)
        return "no prestige objective seen";

    std::string s_Text = "objective " + PrestigeChoiceText(*p_Objective);

    if (*p_Objective == kArrangeMeetingObjective)
        return s_Text + ": THE ARRANGE MEETING OBJECTIVE";

    return s_Text + ": not 135";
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

} // namespace fr
