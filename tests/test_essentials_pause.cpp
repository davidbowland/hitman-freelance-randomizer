#include "doctest.h"

#include "EssentialsPause.h"
#include "UtcText.h"

#include <chrono>

namespace {

using fr::PeerAction;
using fr::PeerCheck;

struct Row {
    PeerCheck check;
    bool enabled, wasActive, wasPaused, randomizerActive;
    // The plan.
    bool active, paused;
    PeerAction action;
    bool writeLastActive, startUpdates;
};

constexpr PeerCheck kInit = PeerCheck::EngineInitialized;
constexpr PeerCheck kFirst = PeerCheck::FirstLoadScene;
constexpr PeerCheck kLater = PeerCheck::LoadScene;

// clang-format off
constexpr Row kRows[] = {
    // check  enabled wasActive wasPaused randomizer | active paused action               lastActive updates
    // OnEngineInitialized: nothing ran yet, so nothing is put back; last_active waits for a LoadScene.
    {kInit,  true,   false,    false,    false,       true,  false, PeerAction::None,    false,     false},
    {kInit,  true,   false,    false,    true,        false, true,  PeerAction::None,    false,     false},
    // Disabled: never active; its update check starts here unless the Randomizer is active.
    {kInit,  false,  false,    false,    false,       false, false, PeerAction::None,    false,     true},
    {kInit,  false,  false,    false,    true,        false, true,  PeerAction::None,    false,     false},
    // A LoadScene, Randomizer active: a running Essentials pauses (puts back its changes), a paused one stays so.
    {kFirst, true,   true,     false,    true,        false, true,  PeerAction::Pause,   false,     false},
    {kLater, true,   true,     false,    true,        false, true,  PeerAction::Pause,   false,     false},
    {kFirst, true,   false,    true,     true,        false, true,  PeerAction::None,    false,     false},
    {kLater, true,   false,    true,     true,        false, true,  PeerAction::None,    false,     false},
    // ... after a failed first check (neither running nor paused): paused, nothing to put back.
    {kFirst, true,   false,    false,    true,        false, true,  PeerAction::None,    false,     false},
    // A LoadScene, no active Randomizer: Essentials runs, writes last_active and starts its update check.
    {kFirst, true,   true,     false,    false,       true,  false, PeerAction::None,    true,      true},
    {kLater, true,   true,     false,    false,       true,  false, PeerAction::None,    true,      true},
    {kFirst, true,   false,    true,     false,       true,  false, PeerAction::Resume,  true,      true},
    {kLater, true,   false,    true,     false,       true,  false, PeerAction::Resume,  true,      true},
    // ... after a failed first check: it starts (not "running again": nothing was paused).
    {kFirst, true,   false,    false,    false,       true,  false, PeerAction::Start,   true,      true},
    // A LoadScene check while disabled (no detour calls it): the state stays, nothing happens.
    {kLater, false,  false,    true,     false,       false, true,  PeerAction::None,    false,     false},
    {kLater, false,  false,    false,    true,        false, false, PeerAction::None,    false,     false},
};
// clang-format on

} // namespace

TEST_CASE("essentials pause: PlanPeerCheck") {
    for (const Row& r : kRows) {
        CAPTURE(static_cast<int>(r.check));
        CAPTURE(r.enabled);
        CAPTURE(r.wasActive);
        CAPTURE(r.wasPaused);
        CAPTURE(r.randomizerActive);
        const fr::PeerCheckPlan s_Plan =
            fr::PlanPeerCheck(r.check, r.enabled, r.wasActive, r.wasPaused, r.randomizerActive);
        CHECK(s_Plan.active == r.active);
        CHECK(s_Plan.paused == r.paused);
        CHECK(s_Plan.action == r.action);
        CHECK(s_Plan.writeLastActive == r.writeLastActive);
        CHECK(s_Plan.startUpdates == r.startUpdates);
    }
}

TEST_CASE("essentials pause: a pause, then the Randomizer gone, resumes") {
    // Running, then the Randomizer loads mid-session, then it is unloaded again.
    fr::PeerCheckPlan s_Plan = fr::PlanPeerCheck(PeerCheck::EngineInitialized, true, false, false, false);
    s_Plan = fr::PlanPeerCheck(PeerCheck::LoadScene, true, s_Plan.active, s_Plan.paused, true);
    CHECK(s_Plan.action == PeerAction::Pause);
    s_Plan = fr::PlanPeerCheck(PeerCheck::LoadScene, true, s_Plan.active, s_Plan.paused, true);
    CHECK(s_Plan.action == PeerAction::None);
    s_Plan = fr::PlanPeerCheck(PeerCheck::LoadScene, true, s_Plan.active, s_Plan.paused, false);
    CHECK(s_Plan.action == PeerAction::Resume);
    CHECK(s_Plan.active);
    CHECK_FALSE(s_Plan.paused);
}

TEST_CASE("essentials pause: UtcText") {
    using namespace std::chrono;
    CHECK(fr::UtcText(system_clock::time_point {}) == "1970-01-01T00:00:00Z");
    // A leap day, late in the day; the fraction of a second is dropped.
    const sys_days s_LeapDay = year {2024} / February / 29;
    CHECK(fr::UtcText(s_LeapDay + hours {23} + minutes {59} + seconds {58} + milliseconds {999}) ==
          "2024-02-29T23:59:58Z");
    // The day after a leap day is March 1.
    CHECK(fr::UtcText(s_LeapDay + days {1}) == "2024-03-01T00:00:00Z");
}
