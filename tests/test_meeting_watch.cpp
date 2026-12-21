#include "doctest.h"

#include "MeetingWatch.h"

#include <initializer_list>
#include <optional>
#include <set>
#include <string>

namespace {

// The watched entity with this sub-entity id, or null.
const fr::MeetingEntity* FindEntity(uint64_t p_Id) {
    for (const fr::MeetingEntity& s_Entity : fr::MeetingWatchEntities()) {
        if (s_Entity.id == p_Id)
            return &s_Entity;
    }

    return nullptr;
}

} // namespace

TEST_CASE("meeting watch: the watched entities are distinct; the success receiver is the setup brick's") {
    std::set<uint64_t> s_Ids;

    for (const fr::MeetingEntity& s_Entity : fr::MeetingWatchEntities()) {
        CHECK(s_Ids.insert(s_Entity.id).second);
        CHECK_FALSE(s_Entity.name.empty());
        // Every other one belongs to a picked-up phone.
        CHECK(s_Entity.instanced == (s_Entity.id != fr::kMeetingSuccessReceiverId));
    }

    REQUIRE(FindEntity(fr::kMeetingSuccessReceiverId) != nullptr);
    CHECK(FindEntity(0x1234) == nullptr);
}

TEST_CASE("meeting watch: the objective text names 135 clearly") {
    CHECK(fr::MeetingObjectiveText(135) == "objective 135 Arrange Meeting: THE ARRANGE MEETING OBJECTIVE");
    CHECK(fr::MeetingObjectiveText(std::nullopt) == "no prestige objective seen");
    const std::string s_Other = fr::MeetingObjectiveText(127);
    CHECK(s_Other.find("not 135") != std::string::npos);
    CHECK(s_Other.find("127") != std::string::npos);
}

TEST_CASE("meeting watch: the phone entities and the burner phone pickup") {
    for (const uint64_t s_Id : std::initializer_list<uint64_t> {
             fr::kMeetingPhoneEventId, fr::kMeetingPhoneStartedId, fr::kMeetingPhoneStepCountId, 0x70ab2c79a5d34c71ull,
             0xe605d968448d0d0bull, 0xcfe1b11d2360d990ull, 0x300f762fa67f2ce0ull}) {
        CAPTURE(s_Id);
        CHECK(fr::IsMeetingPhoneEntity(s_Id));
        REQUIRE(FindEntity(s_Id) != nullptr);
        CHECK(FindEntity(s_Id)->instanced);
    }

    CHECK_FALSE(fr::IsMeetingPhoneEntity(fr::kMeetingSuccessReceiverId));
    CHECK(FindEntity(fr::kMeetingPhoneEventId)->name == fr::kMeetingStartedEvent);
    CHECK(FindEntity(fr::kMeetingSuccessReceiverId)->name == "EventChannelReceiver_void_14");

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

TEST_CASE("meeting fix: it fires when every gate passes, whatever the leader's state; the event already sent wins") {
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
