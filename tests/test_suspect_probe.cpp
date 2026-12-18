#include "doctest.h"

#include "SuspectProbe.h"

#include <array>
#include <bit>
#include <vector>

TEST_CASE("suspects are told by their outfit") {
    CHECK(fr::IsSuspectOutfit(*fr::ParseGuid("f3f9061f-a630-4904-a825-f2b1bd09ab4d")));
    CHECK(fr::IsSuspectOutfit(*fr::ParseGuid("F7B58ECA-996C-426F-81A2-1A16310B5194")));
    CHECK_FALSE(fr::IsSuspectOutfit(*fr::ParseGuid("f7b58eca-996c-426f-81a2-1a16310b5195")));
    CHECK_FALSE(fr::IsSuspectOutfit(fr::Guid {}));
}

TEST_CASE("the probe takes the looks and glow events only") {
    CHECK(fr::IsSuspectProbeEvent("Evergreen_Suspect_Looks"));
    CHECK(fr::IsSuspectProbeEvent("AddSuspectGlow"));
    CHECK(fr::IsSuspectProbeEvent("RemoveSuspectGlow"));
    CHECK_FALSE(fr::IsSuspectProbeEvent("Pacify"));
    CHECK_FALSE(fr::IsSuspectProbeEvent(""));
}

TEST_CASE("LineCap stops at its cap and counts the rest") {
    fr::LineCap cap(2);
    CHECK(cap.Take());
    CHECK(cap.Take());
    CHECK_FALSE(cap.Take());
    CHECK_FALSE(cap.Take());
    CHECK(cap.Suppressed() == 2);
    cap.Reset();
    CHECK(cap.Suppressed() == 0);
    CHECK(cap.Take());
}

TEST_CASE("PollTimer is due once per period, and once after a long frame") {
    fr::PollTimer timer(0.25);
    CHECK(timer.Due(0.0));
    CHECK_FALSE(timer.Due(0.1));
    CHECK(timer.Due(0.25));
    CHECK(timer.Due(5.0));
    CHECK_FALSE(timer.Due(5.1));
    CHECK(timer.Due(5.25));

    timer.Restart(10.0);
    CHECK_FALSE(timer.Due(10.2));
    CHECK(timer.Due(10.25));
}

TEST_CASE("ChangeGate passes changes at once and repeats only after the wait") {
    fr::ChangeGate<int> gate(2.0);
    CHECK(gate.Accept(0.0, 1));
    CHECK_FALSE(gate.Accept(1.0, 1));
    CHECK(gate.Accept(1.25, 2));
    CHECK_FALSE(gate.Accept(3.0, 2)); // 1.75 s since the last line
    CHECK(gate.Accept(3.25, 2));
    CHECK(gate.Accept(3.5, 1));
}

TEST_CASE("ChangeGate without a repeat passes changes only") {
    fr::ChangeGate<std::string> gate;
    CHECK(gate.Accept(0.0, "a"));
    CHECK_FALSE(gate.Accept(1'000.0, "a"));
    CHECK(gate.Accept(1'000.0, "b"));
}

TEST_CASE("SignalWatch ignores a signal never seen off") {
    fr::SignalWatch always;
    CHECK_FALSE(always.On(true));
    CHECK_FALSE(always.On(true));
    CHECK_FALSE(always.On(false));
    CHECK(always.On(true));
    CHECK_FALSE(always.On(false));
}

TEST_CASE("UsualValue is the value seen most, the first one on a tie") {
    fr::UsualValue<int> usual;
    CHECK_FALSE(usual.Usual());
    usual.Add(1);
    usual.Add(2);
    CHECK(usual.Usual() == 1);
    usual.Add(2);
    CHECK(usual.Usual() == 2);
}

TEST_CASE("FovWatch reports steps over a degree, slow drift included") {
    fr::FovWatch fov;
    CHECK(fov.Add(50.0f));
    CHECK_FALSE(fov.Add(50.6f));
    CHECK_FALSE(fov.Add(51.0f));
    CHECK(fov.Add(51.2f)); // 1.2 from the last one reported
    CHECK_FALSE(fov.Add(50.5f));
}

TEST_CASE("FovWatch is zoomed only well under the usual view") {
    fr::FovWatch fov;
    CHECK_FALSE(fov.Zoomed());

    for (int i = 0; i < 5; ++i)
        fov.Add(50.0f);

    CHECK_FALSE(fov.Zoomed());
    fov.Add(47.0f);
    CHECK_FALSE(fov.Zoomed());
    fov.Add(20.0f);
    CHECK(fov.Zoomed());
    fov.Add(60.0f);
    CHECK_FALSE(fov.Zoomed());
    CHECK(fov.Usual() == 50);
}

TEST_CASE("TimeStats keeps the smallest, the average and the largest") {
    fr::TimeStats stats;
    CHECK(stats.Text() == "none");
    stats.Add(4.0);
    stats.Add(1.0);
    stats.Add(10.0);
    CHECK(stats.Text() == "min 1.0, avg 5.0, max 10.0 us over 3");
    stats.Reset();
    CHECK(stats.Count() == 0);
    stats.Add(7.0);
    CHECK(stats.Text() == "min 7.0, avg 7.0, max 7.0 us over 1");
}

TEST_CASE("RawValueText shows known types by value and the rest as bytes") {
    const std::array<uint8_t, 1> one {1};
    const std::array<uint8_t, 1> zero {0};
    const auto minusTwo = std::bit_cast<std::array<uint8_t, 4>>(int32_t {-2});
    const auto half = std::bit_cast<std::array<uint8_t, 4>>(0.5f);
    const fr::Guid id = *fr::ParseGuid("f3f9061f-a630-4904-a825-f2b1bd09ab4d");
    const auto idBytes = std::bit_cast<std::array<uint8_t, 16>>(id);

    CHECK(fr::RawValueText("bool", one) == "true");
    CHECK(fr::RawValueText("bool", zero) == "false");
    CHECK(fr::RawValueText("int32", minusTwo) == "-2");
    CHECK(fr::RawValueText("uint32", minusTwo) == "4294967294");
    CHECK(fr::RawValueText("float32", half) == "0.5");
    CHECK(fr::RawValueText("ZRepositoryID", idBytes) == "f3f9061f-a630-4904-a825-f2b1bd09ab4d");
    CHECK(fr::RawValueText("EColor", minusTwo) == "bytes fe ff ff ff (int32 -2)");
    CHECK(fr::RawValueText("EFlag", one) == "bytes 01");
    CHECK(fr::RawValueText("int32", {}) == "<not read>");
}

TEST_CASE("events about tells, agendas and suspects get their payload logged") {
    CHECK(fr::IsTellProbeEvent("Evergreen_Suspect_Looks"));
    CHECK(fr::IsTellProbeEvent("AddSuspectGlow"));
    CHECK(fr::IsTellProbeEvent("TellFound"));
    CHECK(fr::IsTellProbeEvent("intel_discovered"));
    CHECK(fr::IsTellProbeEvent("SecretMeetingStarted"));
    CHECK(fr::IsTellProbeEvent("ClueCollected"));
    CHECK(fr::IsTellProbeEvent("TRAIT_SMOKER"));
    CHECK(fr::IsTellProbeEvent("AgendaShown"));
    CHECK_FALSE(fr::IsTellProbeEvent("Pacify"));
    CHECK_FALSE(fr::IsTellProbeEvent("Spotted"));
    CHECK_FALSE(fr::IsTellProbeEvent(""));
}

TEST_CASE("DiffKeywords names what was added and removed, whatever the order") {
    const std::array<int32_t, 4> before {5, -3, 9, 5};
    const std::array<int32_t, 3> after {12, 9, -7};
    const fr::KeywordChange change = fr::DiffKeywords(before, after);
    CHECK(change.added == std::vector<int32_t> {-7, 12});
    CHECK(change.removed == std::vector<int32_t> {-3, 5});
    CHECK_FALSE(change.Empty());

    const std::array<int32_t, 3> same {9, 5, -3};
    CHECK(fr::DiffKeywords(before, same).Empty());
    CHECK(fr::DiffKeywords({}, {}).Empty());
    CHECK(fr::DiffKeywords({}, same).added == std::vector<int32_t> {-3, 5, 9});
}

TEST_CASE("StillListed marks the cached entries the live list still has") {
    const std::array<int, 3> cached {4, 8, 15};
    const std::array<int, 4> live {15, 16, 23, 4};
    CHECK(fr::StillListed<int>(cached, live) == std::vector<bool> {true, false, true});
    CHECK(fr::StillListed<int>(cached, {}) == std::vector<bool> {false, false, false});
    CHECK(fr::StillListed<int>({}, live).empty());
}

TEST_CASE("NearestToCenter picks the visible suspect nearest the center") {
    const std::array<fr::ScreenSuspect, 3> suspects {{
        {0, 500.0f, 500.0f, false}, // nearest, but hidden
        {1, 700.0f, 500.0f, true},
        {2, 300.0f, 400.0f, true},
    }};
    CHECK(fr::NearestToCenter(suspects, 520.0f, 500.0f) == 1u);
    CHECK(fr::NearestToCenter(suspects, 320.0f, 420.0f) == 2u);

    const std::array<fr::ScreenSuspect, 2> hidden {{{0, 1.0f, 1.0f, false}, {1, 2.0f, 2.0f, false}}};
    CHECK_FALSE(fr::NearestToCenter(hidden, 0.0f, 0.0f));
    CHECK_FALSE(fr::NearestToCenter({}, 0.0f, 0.0f));

    const std::array<fr::ScreenSuspect, 2> tie {{{7, 10.0f, 0.0f, true}, {3, -10.0f, 0.0f, true}}};
    CHECK(fr::NearestToCenter(tie, 0.0f, 0.0f) == 7u);
}
