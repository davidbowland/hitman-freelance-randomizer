#include "doctest.h"

#include "ShowdownSelect.h"

#include <array>
#include <optional>
#include <vector>

namespace {

using Reading = fr::ShowdownReading;
using Step = fr::ShowdownStep;

constexpr double kPoll = 0.25;

// The showdown there to select: data loaded, one mission left, nothing selected, map closed.
constexpr Reading kReady {true, true, false, false};
constexpr Reading kSelected {true, true, true, false};
constexpr Reading kMapOpen {true, true, false, true};

// Each value of a reading, to change one at a time.
constexpr std::array kValues {&Reading::dataLoaded, &Reading::showdownActive, &Reading::anySelected, &Reading::mapOpen};

Reading With(Reading reading, std::optional<bool> Reading::* value, std::optional<bool> to) {
    reading.*value = to;
    return reading;
}

// The steps other than None over `seconds` of the same reading, one call per kPoll.
std::vector<Step> Run(fr::ShowdownSelector& selector, const Reading& reading, double seconds) {
    std::vector<Step> steps;

    for (double at = 0.0; at < seconds; at += kPoll) {
        if (const Step step = selector.Next(reading, kPoll); step != Step::None)
            steps.push_back(step);
    }

    return steps;
}

// A selector that has just returned Select.
fr::ShowdownSelector Selecting() {
    fr::ShowdownSelector selector;
    CHECK(selector.Next(kReady, kPoll) == Step::None);
    REQUIRE(selector.Next(kReady, 5.0) == Step::Select);
    CHECK_FALSE(selector.Done());
    return selector;
}

} // namespace

TEST_CASE("showdown select: selects once the showdown has been there for five seconds") {
    fr::ShowdownSelector selector;
    CHECK(selector.Next(kReady, kPoll) == Step::None); // ready from here on

    CHECK(Run(selector, kReady, 4.75).empty());
    CHECK(selector.Next(kReady, kPoll) == Step::Select);
}

TEST_CASE("showdown select: the seconds count, not the calls") {
    fr::ShowdownSelector selector;
    // However long the visit took to get here, the first ready reading starts the wait.
    CHECK(selector.Next(kReady, 60.0) == Step::None);
    CHECK(selector.Next(kReady, 0.5) == Step::None);
    CHECK(selector.Next(kReady, 3.0) == Step::None);
    CHECK(selector.Next(kReady, 0.0) == Step::None);
    CHECK(selector.Next(kReady, 1.25) == Step::None);
    CHECK(selector.Next(kReady, 0.5) == Step::Select);
}

TEST_CASE("showdown select: never selects while a condition isn't met, and the five seconds then start over") {
    const std::array blockers {With(kReady, &Reading::dataLoaded, false), With(kReady, &Reading::showdownActive, false),
                               kMapOpen};

    for (const Reading& blocked : blockers) {
        CAPTURE(*blocked.dataLoaded);
        CAPTURE(*blocked.showdownActive);
        CAPTURE(*blocked.mapOpen);
        fr::ShowdownSelector selector;
        CHECK(Run(selector, blocked, 60.0).empty());

        // Ready for a moment short of five seconds, then blocked by one reading.
        CHECK(selector.Next(kReady, kPoll) == Step::None);
        CHECK(selector.Next(kReady, 4.75) == Step::None);
        CHECK(selector.Next(blocked, kPoll) == Step::None);
        CHECK(selector.Next(kReady, kPoll) == Step::None);
        CHECK(selector.Next(kReady, 4.75) == Step::None);
        CHECK(selector.Next(kReady, kPoll) == Step::Select);
    }
}

TEST_CASE("showdown select: a selection seen before the showdown is active or loaded doesn't end the wait") {
    fr::ShowdownSelector selector;
    CHECK(Run(selector, With(kSelected, &Reading::showdownActive, false), 10.0).empty());
    CHECK(Run(selector, With(kSelected, &Reading::dataLoaded, false), 10.0).empty());
    CHECK_FALSE(selector.Done());
    CHECK(Run(selector, kReady, 6.0) == std::vector {Step::Select});
}

TEST_CASE("showdown select: selects at most once, also when the player cancels it") {
    fr::ShowdownSelector selector = Selecting();
    CHECK(selector.Next(kSelected, kPoll) == Step::SetShowdownState);
    CHECK(selector.Done());

    CHECK(Run(selector, kReady, 30.0).empty());
    CHECK(Run(selector, kSelected, 30.0).empty());
    CHECK(Run(selector, kReady, 30.0).empty());
    CHECK(selector.Done());
}

TEST_CASE("showdown select: a showdown the player selected first is left alone") {
    // Before the wait, during it, and with the map still open.
    for (const Reading& selected : {kSelected, With(kMapOpen, &Reading::anySelected, true)}) {
        for (const double waited : {0.0, 3.0}) {
            CAPTURE(*selected.mapOpen);
            CAPTURE(waited);
            fr::ShowdownSelector selector;
            CHECK(Run(selector, kReady, waited).empty());
            CHECK(selector.Next(selected, kPoll) == Step::AlreadySelected);
            CHECK(selector.Done());
            // Canceled afterwards: still not selected again.
            CHECK(Run(selector, kReady, 30.0).empty());
        }
    }
}

TEST_CASE("showdown select: the showdown state is set only once the selection is seen") {
    fr::ShowdownSelector selector = Selecting();
    CHECK(selector.Next(kReady, 1.0) == Step::None);
    CHECK(selector.Next(kReady, 0.75) == Step::None);
    CHECK(selector.Next(kSelected, kPoll) == Step::SetShowdownState);
}

TEST_CASE("showdown select: a selection that doesn't show within two seconds wasn't taken") {
    fr::ShowdownSelector selector = Selecting();
    CHECK(selector.Next(kReady, 1.75) == Step::None);
    CHECK(selector.Next(kReady, kPoll) == Step::NotTaken);
    CHECK(selector.Done());
    // Neither the state nor another selection follows.
    CHECK(selector.Next(kSelected, kPoll) == Step::None);
    CHECK(Run(selector, kReady, 30.0).empty());
}

TEST_CASE("showdown select: any unreadable value while waiting ends the visit without a selection") {
    for (const auto value : kValues) {
        fr::ShowdownSelector selector;
        CHECK(Run(selector, kReady, 4.0).empty());
        CHECK(selector.Next(With(kReady, value, std::nullopt), kPoll) == Step::Unreadable);
        CHECK(selector.Done());
        CHECK(Run(selector, kReady, 30.0).empty());
    }
}

TEST_CASE("showdown select: an unreadable selection while confirming ends the visit without the showdown state") {
    fr::ShowdownSelector selector = Selecting();
    CHECK(selector.Next(With(kReady, &Reading::anySelected, std::nullopt), kPoll) == Step::Unreadable);
    CHECK(selector.Done());
    CHECK(selector.Next(kSelected, kPoll) == Step::None);
}

TEST_CASE("showdown select: only the selection matters while confirming") {
    fr::ShowdownSelector selector = Selecting();
    CHECK(selector.Next({std::nullopt, std::nullopt, true, std::nullopt}, kPoll) == Step::SetShowdownState);
}

TEST_CASE("showdown select: the showdown is the one location that is hot, or none") {
    using Hot = std::vector<std::optional<bool>>;
    CHECK(fr::OnlyShowdown(Hot {true, false, false}) == 0u);
    CHECK(fr::OnlyShowdown(Hot {false, false, true}) == 2u);

    CHECK_FALSE(fr::OnlyShowdown(Hot {}).has_value());
    CHECK_FALSE(fr::OnlyShowdown(Hot {false, false, false}).has_value());
    CHECK_FALSE(fr::OnlyShowdown(Hot {true, false, true}).has_value());
    // Unreadable before or after the true one.
    CHECK_FALSE(fr::OnlyShowdown(Hot {std::nullopt, true, false}).has_value());
    CHECK_FALSE(fr::OnlyShowdown(Hot {false, true, std::nullopt}).has_value());
}
