#include "doctest.h"

#include "MeetingWatch.h"

#include <optional>
#include <set>
#include <string>
#include <vector>

TEST_CASE("meeting watch: the watched entities are distinct and include the researched ids") {
    std::set<uint64_t> s_Ids;

    for (const fr::MeetingEntity& s_Entity : fr::MeetingWatchEntities()) {
        CHECK(s_Ids.insert(s_Entity.id).second);
        CHECK_FALSE(s_Entity.name.empty());
    }

    for (const uint64_t s_Id :
         {0xbe29f7d3805aea64ull, 0x529e6b93e4da375full, 0x45a5c44a95737f54ull, 0x163a428e82a69f65ull,
          0xdee57a48fb68cb80ull, 0x55195899ef8deb52ull, 0xb19f50becfe7bc99ull, 0xe2a5477e0d6d868aull})
        CHECK(fr::FindMeetingEntity(s_Id) != nullptr);

    CHECK(fr::FindMeetingEntity(0x1234) == nullptr);
    CHECK_FALSE(fr::FindMeetingEntity(0xbe29f7d3805aea64ull)->instanced);
    CHECK(fr::FindMeetingEntity(fr::kMeetingObjectiveEntityId)->instanced);
    CHECK(fr::FindMeetingEntity(0xd8bf5ebad5aa4923ull)->name == "DramaSituation");
    CHECK(fr::FindMeetingEntity(fr::kMeetingSuspectSlot2Id)->name == "ValueInt 2");
}

TEST_CASE("meeting watch: the objective text names 135 clearly") {
    CHECK(fr::MeetingObjectiveText(135) == "objective 135 Arrange Meeting: THE ARRANGE MEETING OBJECTIVE");
    CHECK(fr::MeetingObjectiveText(std::nullopt) == "no prestige objective seen");
    const std::string s_Other = fr::MeetingObjectiveText(127);
    CHECK(s_Other.find("not 135") != std::string::npos);
    CHECK(s_Other.find("127") != std::string::npos);
}

TEST_CASE("meeting watch: keywords and always-logged events") {
    CHECK(fr::IsMeetingKeyword("Feature_ArrangeMeeting"));
    CHECK(fr::IsMeetingKeyword("PhoneRing"));
    CHECK(fr::IsMeetingKeyword("callTarget"));
    CHECK_FALSE(fr::IsMeetingKeyword("ValueInt 2"));

    CHECK(fr::IsMeetingEventAlways("PrestigeObjective_Completed"));
    CHECK(fr::IsMeetingEventAlways("prestigeobjective_failed"));
    CHECK(fr::IsMeetingEventAlways("MeetingArranged"));
    CHECK(fr::IsMeetingEventAlways("Evergreen_Phone_MeetingStarted"));
    CHECK(fr::IsMeetingEventAlways("ObjectiveCompleted"));
    CHECK(fr::IsMeetingEventAlways("Activate_Showdown"));
    CHECK(fr::IsMeetingEventAlways("Leader_In_Meeting"));
    CHECK(fr::IsMeetingEventAlways("LeaderKilledGoingToMeeting"));
    CHECK_FALSE(fr::IsMeetingEventAlways("ObjectiveCompletedLater"));
    CHECK_FALSE(fr::IsMeetingEventAlways("Kill"));
    CHECK_FALSE(fr::IsMeetingEventAlways("ObjectivePrestige"));
}

TEST_CASE("meeting watch: the event window logs 60 s before and after a pin") {
    fr::MeetingEventWindow s_Window(60.0, 100);

    // Before any pin: buffered; the one more than 60 s before the pin is not handed back.
    CHECK_FALSE(s_Window.Add(10.0, "a"));
    CHECK_FALSE(s_Window.Add(50.0, "b"));
    CHECK_FALSE(s_Window.Add(100.0, "c"));

    const std::vector<fr::MeetingEvent> s_Before = s_Window.OnPin(105.0);
    REQUIRE(s_Before.size() == 2);
    CHECK(s_Before[0].text == "b");
    CHECK(s_Before[1].text == "c");
    CHECK(s_Window.Buffered() == 0);

    // After the pin: logged at once until 60 s after it, then buffered again.
    CHECK(s_Window.Add(110.0, "d"));
    CHECK(s_Window.Add(165.0, "e"));
    CHECK_FALSE(s_Window.Add(166.0, "f"));
    CHECK(s_Window.Buffered() == 1);

    // The next pin hands back what came after the window closed.
    const std::vector<fr::MeetingEvent> s_Next = s_Window.OnPin(200.0);
    REQUIRE(s_Next.size() == 1);
    CHECK(s_Next[0].text == "f");
    CHECK(s_Window.Dropped() == 0);
}

TEST_CASE("meeting watch: the event buffer is bounded") {
    fr::MeetingEventWindow s_Window(60.0, 3);

    for (int i = 0; i < 10; ++i)
        CHECK_FALSE(s_Window.Add(1.0 + i * 0.1, std::to_string(i)));

    CHECK(s_Window.Buffered() == 3);
    CHECK(s_Window.Dropped() == 7);

    const std::vector<fr::MeetingEvent> s_Out = s_Window.OnPin(5.0);
    REQUIRE(s_Out.size() == 3);
    CHECK(s_Out[0].text == "7");
    CHECK(s_Out[2].text == "9");

    // Events too old for any pin's window leave without counting as dropped.
    fr::MeetingEventWindow s_Aging(60.0, 3);
    CHECK_FALSE(s_Aging.Add(0.0, "old"));
    CHECK_FALSE(s_Aging.Add(100.0, "new"));
    CHECK(s_Aging.Buffered() == 1);
    CHECK(s_Aging.Dropped() == 0);

    s_Aging.Clear();
    CHECK(s_Aging.Buffered() == 0);
    CHECK_FALSE(s_Aging.Add(1.0, "x")); // no pin since the clear
}

TEST_CASE("meeting watch: graph lines list keyword entities and their links, capped") {
    fr::BriefingGraph s_Graph;
    s_Graph.ids = {0x1, 0x2, 0x3, 0x4};
    s_Graph.names = {"Feature_ArrangeMeeting", "ValueInt", "ED018_MeetArrange_01", "Other"};
    s_Graph.links = {
        {1, "Out", 2, "Poll", fr::BriefingLinkKind::Connection},
        {3, "Out", 1, "In", fr::BriefingLinkKind::Connection},
        {3, "PhoneCall", 1, "In", fr::BriefingLinkKind::Connection},
        {-1, "In", 0, "Start", fr::BriefingLinkKind::InputForwarding},
    };

    size_t s_Matched = 0;
    const std::vector<std::string> s_Lines = fr::MeetingGraphLines(s_Graph, 100, &s_Matched);
    CHECK(s_Matched == 2);
    REQUIRE(s_Lines.size() == 5);
    CHECK(s_Lines[0] == "entity #0 0000000000000001 \"Feature_ArrangeMeeting\"");
    CHECK(s_Lines[1] == "entity #2 0000000000000003 \"ED018_MeetArrange_01\"");
    CHECK(s_Lines[2] ==
          "link connection \"ValueInt\" (0000000000000002) .Out -> \"ED018_MeetArrange_01\" (0000000000000003) .Poll");
    CHECK(s_Lines[3].find(".PhoneCall") != std::string::npos);
    CHECK(s_Lines[4] == "link input forwarding #-1 .In -> \"Feature_ArrangeMeeting\" (0000000000000001) .Start");

    const std::vector<std::string> s_Capped = fr::MeetingGraphLines(s_Graph, 3, nullptr);
    REQUIRE(s_Capped.size() == 3);
    CHECK(s_Capped[2] == "... 3 more lines not logged (cap 3)");
}

TEST_CASE("meeting watch: the phone entities and the burner phone pickup") {
    for (const uint64_t s_Id : std::initializer_list<uint64_t> {
             fr::kMeetingPhoneEventId, fr::kMeetingPhoneStartedId, fr::kMeetingPhoneStepCountId, 0x70ab2c79a5d34c71ull,
             0xe605d968448d0d0bull, 0xcfe1b11d2360d990ull, 0x300f762fa67f2ce0ull}) {
        CAPTURE(s_Id);
        CHECK(fr::IsMeetingPhoneEntity(s_Id));
        REQUIRE(fr::FindMeetingEntity(s_Id) != nullptr);
        CHECK(fr::FindMeetingEntity(s_Id)->instanced);
    }

    CHECK_FALSE(fr::IsMeetingPhoneEntity(fr::kMeetingSuccessReceiverId));
    CHECK_FALSE(fr::IsMeetingPhoneEntity(fr::kMeetingObjectiveEntityId));
    CHECK(fr::FindMeetingEntity(fr::kMeetingPhoneEventId)->name == fr::kMeetingStartedEvent);
    CHECK(fr::FindMeetingEntity(fr::kMeetingSuccessReceiverId)->name == "EventChannelReceiver_void_14");

    CHECK(fr::IsBurnerPhoneItemName("Secret Burner Phone"));
    CHECK(fr::IsBurnerPhoneItemName("burner phone business"));
    CHECK_FALSE(fr::IsBurnerPhoneItemName("Suspect Camera"));
    CHECK_FALSE(fr::IsBurnerPhoneItemName("Burner"));
}

TEST_CASE("meeting watch: the leader's escape from the contract events") {
    using E = fr::LeaderEscape;
    CHECK(fr::LeaderEscapeAfter(E::None, "Kill") == E::None);
    CHECK(fr::LeaderEscapeAfter(E::None, "LeaderEscaping") == E::Escaping);
    CHECK(fr::LeaderEscapeAfter(E::Escaping, "LeaderEscaping") == E::Escaping);
    CHECK(fr::LeaderEscapeAfter(E::Escaping, "LeaderEscaped_Event") == E::Escaped);
    CHECK(fr::LeaderEscapeAfter(E::Escaping, "LeaderDeadEscaping_Event") == E::DownEscaping);
    CHECK(fr::LeaderEscapeAfter(E::Escaping, "LeaderPacifiedEscaping_Event") == E::DownEscaping);
    // An escape that ended stays ended.
    CHECK(fr::LeaderEscapeAfter(E::Escaped, "LeaderEscaping") == E::Escaped);
    CHECK(std::string(fr::LeaderEscapeName(E::Escaping)) == "escaping");
}

namespace {

// Everything says fire.
fr::MeetingFixFacts FireFacts() {
    fr::MeetingFixFacts s_Facts;
    s_Facts.settingOn = true;
    s_Facts.objective = fr::kArrangeMeetingObjective;
    s_Facts.leader = fr::MeetingLeader::Alive;
    s_Facts.phoneFound = true;
    return s_Facts;
}

} // namespace

TEST_CASE("meeting fix: the decision") {
    using A = fr::MeetingFixAction;
    CHECK(fr::DecideMeetingFix(FireFacts(), false).action == A::Fire);

    fr::MeetingFixFacts s_Facts = FireFacts();
    s_Facts.meetingEventSent = true;
    CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::NotNeeded);
    CHECK(fr::DecideMeetingFix(FireFacts(), true).action == A::NotNeeded);

    s_Facts = FireFacts();
    s_Facts.settingOn = false;
    CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::Skip);
    CHECK(fr::DecideMeetingFix(s_Facts, false).why.find("arrange_meeting_fix") != std::string::npos);

    for (const std::optional<int32_t> s_Objective : {std::optional<int32_t>(127), std::optional<int32_t>()}) {
        s_Facts = FireFacts();
        s_Facts.objective = s_Objective;
        CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::Skip);
    }

    // The leader's state is not a gate: alive, dead or knocked out (Down) and not found (Unknown) all fire.
    for (const fr::MeetingLeader s_Leader :
         {fr::MeetingLeader::Alive, fr::MeetingLeader::Down, fr::MeetingLeader::Unknown}) {
        s_Facts = FireFacts();
        s_Facts.leader = s_Leader;
        CAPTURE(static_cast<int>(s_Leader));
        CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::Fire);
    }

    // The other gates still apply with the leader down or not found.
    for (const fr::MeetingLeader s_Leader : {fr::MeetingLeader::Down, fr::MeetingLeader::Unknown}) {
        CAPTURE(static_cast<int>(s_Leader));
        s_Facts = FireFacts();
        s_Facts.leader = s_Leader;
        s_Facts.objective = 127;
        CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::Skip);

        s_Facts = FireFacts();
        s_Facts.leader = s_Leader;
        s_Facts.escape = fr::LeaderEscape::Escaped;
        CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::Skip);

        s_Facts = FireFacts();
        s_Facts.leader = s_Leader;
        s_Facts.phoneFound = false;
        CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::Skip);

        s_Facts = FireFacts();
        s_Facts.leader = s_Leader;
        CHECK(fr::DecideMeetingFix(s_Facts, true).action == A::NotNeeded);
    }

    for (const fr::LeaderEscape s_Escape :
         {fr::LeaderEscape::Escaping, fr::LeaderEscape::Escaped, fr::LeaderEscape::DownEscaping}) {
        s_Facts = FireFacts();
        s_Facts.escape = s_Escape;
        CAPTURE(fr::LeaderEscapeName(s_Escape));
        CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::Skip);
    }

    s_Facts = FireFacts();
    s_Facts.phoneFound = false;
    CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::Skip);

    // The event already sent wins over everything, the setting too.
    s_Facts = fr::MeetingFixFacts {};
    s_Facts.meetingEventSent = true;
    CHECK(fr::DecideMeetingFix(s_Facts, false).action == A::NotNeeded);
}

TEST_CASE("meeting fix: it waits a second of game time and fires once") {
    fr::MeetingFix s_Fix;
    CHECK_FALSE(s_Fix.Poll(5.0, FireFacts()).has_value()); // nothing to wait for

    CHECK(s_Fix.OnSuccessReceiver(10.0));
    CHECK_FALSE(s_Fix.OnSuccessReceiver(10.0)); // the other suspects' receivers, same frame
    CHECK(s_Fix.Waiting());
    CHECK_FALSE(s_Fix.Poll(10.5, FireFacts()).has_value());
    CHECK_FALSE(s_Fix.Due(10.0 + fr::kMeetingFixDelaySeconds - 0.01));
    CHECK_FALSE(s_Fix.Poll(10.0 + fr::kMeetingFixDelaySeconds - 0.01, FireFacts()).has_value());
    CHECK(s_Fix.Due(10.0 + fr::kMeetingFixDelaySeconds));

    const auto s_Decision = s_Fix.Poll(10.0 + fr::kMeetingFixDelaySeconds, FireFacts());
    REQUIRE(s_Decision.has_value());
    CHECK(s_Decision->action == fr::MeetingFixAction::Fire);
    CHECK(s_Fix.Fired());

    // Never twice: a later meeting changes nothing.
    CHECK_FALSE(s_Fix.OnSuccessReceiver(20.0));
    CHECK_FALSE(s_Fix.Poll(30.0, FireFacts()).has_value());
    CHECK(fr::DecideMeetingFix(FireFacts(), s_Fix.Fired()).action == fr::MeetingFixAction::NotNeeded);
}

TEST_CASE("meeting fix: the event sent while waiting means not needed, for the rest of the load") {
    fr::MeetingFix s_Fix;
    CHECK(s_Fix.OnSuccessReceiver(10.0));
    s_Fix.OnMeetingStarted();

    const auto s_Decision = s_Fix.Poll(11.0, FireFacts());
    REQUIRE(s_Decision.has_value());
    CHECK(s_Decision->action == fr::MeetingFixAction::NotNeeded);
    CHECK_FALSE(s_Fix.Fired());
    CHECK_FALSE(s_Fix.OnSuccessReceiver(40.0));
    CHECK_FALSE(s_Fix.Poll(50.0, FireFacts()).has_value());
}

TEST_CASE("meeting fix: after a skip the next confirmed meeting is decided again; Reset starts over") {
    fr::MeetingFix s_Fix;
    fr::MeetingFixFacts s_Escaping = FireFacts();
    s_Escaping.escape = fr::LeaderEscape::Escaping;

    CHECK(s_Fix.OnSuccessReceiver(10.0));
    const auto s_First = s_Fix.Poll(11.0, s_Escaping);
    REQUIRE(s_First.has_value());
    CHECK(s_First->action == fr::MeetingFixAction::Skip);
    CHECK_FALSE(s_Fix.Waiting());

    CHECK(s_Fix.OnSuccessReceiver(30.0));
    const auto s_Second = s_Fix.Poll(31.0, FireFacts());
    REQUIRE(s_Second.has_value());
    CHECK(s_Second->action == fr::MeetingFixAction::Fire);

    s_Fix.Reset();
    CHECK_FALSE(s_Fix.Fired());
    CHECK_FALSE(s_Fix.EventSent());
    CHECK(s_Fix.OnSuccessReceiver(1.0));
}
