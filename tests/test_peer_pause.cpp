#include "doctest.h"

#include "Edition.h"
#include "PeerPause.h"

#include <optional>

namespace {

using fr::PeerAction;
using fr::PeerCheck;

struct Row {
    PeerCheck check;
    bool enabled, wasActive, wasPaused, randomizerActive;
    // The plan.
    bool active, paused;
    PeerAction action;
};

constexpr PeerCheck kInit = PeerCheck::EngineInitialized;
constexpr PeerCheck kFirst = PeerCheck::FirstLoadScene;
constexpr PeerCheck kLater = PeerCheck::LoadScene;

// clang-format off
constexpr Row kRows[] = {
    // check  enabled wasActive wasPaused randomizer | active paused action
    // OnEngineInitialized: nothing ran yet, so nothing is put back.
    {kInit,  true,   false,    false,    false,       true,  false, PeerAction::None},
    {kInit,  true,   false,    false,    true,        false, true,  PeerAction::None},
    // Disabled: never active.
    {kInit,  false,  false,    false,    false,       false, false, PeerAction::None},
    {kInit,  false,  false,    false,    true,        false, true,  PeerAction::None},
    // A LoadScene, Randomizer active: a running mod pauses (puts back its changes), a paused one stays so.
    {kFirst, true,   true,     false,    true,        false, true,  PeerAction::Pause},
    {kLater, true,   true,     false,    true,        false, true,  PeerAction::Pause},
    {kFirst, true,   false,    true,     true,        false, true,  PeerAction::None},
    {kLater, true,   false,    true,     true,        false, true,  PeerAction::None},
    // ... after a failed first check (neither running nor paused): paused, nothing to put back.
    {kFirst, true,   false,    false,    true,        false, true,  PeerAction::None},
    // A LoadScene, no active Randomizer: the mod runs.
    {kFirst, true,   true,     false,    false,       true,  false, PeerAction::None},
    {kLater, true,   true,     false,    false,       true,  false, PeerAction::None},
    {kFirst, true,   false,    true,     false,       true,  false, PeerAction::Resume},
    {kLater, true,   false,    true,     false,       true,  false, PeerAction::Resume},
    // ... after a failed first check: it starts (not "running again": nothing was paused).
    {kFirst, true,   false,    false,    false,       true,  false, PeerAction::Start},
    // A LoadScene check while disabled (no detour calls it): the state stays, nothing happens.
    {kLater, false,  false,    true,     false,       false, true,  PeerAction::None},
    {kLater, false,  false,    false,    true,        false, false, PeerAction::None},
};
// clang-format on

} // namespace

TEST_CASE("peer pause: PlanPeerCheck gives each check's state and action") {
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
    }
}

TEST_CASE("peer pause: a pause, then the Randomizer gone, resumes") {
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

TEST_CASE("peer pause: at a normal start the first LoadScene check comes before OnEngineInitialized's") {
    // The main menu's LoadScene checks first: the mod runs.
    const fr::PeerCheckPlan s_First = fr::PlanPeerCheck(PeerCheck::FirstLoadScene, true, false, false, false);
    REQUIRE(s_First.active);
    REQUIRE(s_First.action == PeerAction::Start);

    // OnEngineInitialized then, nothing changed: the mod keeps running, nothing to redo.
    const PeerCheck s_Engine = fr::EngineInitializedCheck(true);
    const fr::PeerCheckPlan s_Same = fr::PlanPeerCheck(s_Engine, true, s_First.active, s_First.paused, false);
    CHECK(s_Same.active);
    CHECK_FALSE(s_Same.paused);
    CHECK(s_Same.action == PeerAction::None);

    // An active Randomizer found then: what the mod patched since the first LoadScene is put back.
    const fr::PeerCheckPlan s_Pause = fr::PlanPeerCheck(s_Engine, true, s_First.active, s_First.paused, true);
    CHECK(s_Pause.paused);
    CHECK_FALSE(s_Pause.active);
    CHECK(s_Pause.action == PeerAction::Pause);

    // The first LoadScene check failed (the mod neither ran nor was paused): it starts, forgetting what the skipped
    // detours left.
    CHECK(fr::PlanPeerCheck(s_Engine, true, false, false, false).action == PeerAction::Start);

    // A mid-session load (no LoadScene first): the session's first check, as before.
    const fr::PeerCheckPlan s_MidSession =
        fr::PlanPeerCheck(fr::EngineInitializedCheck(false), true, false, false, true);
    CHECK(s_MidSession.paused);
    CHECK(s_MidSession.action == PeerAction::None);
}

TEST_CASE("peer pause: a mod pauses beside an active Randomizer, one without the export included") {
    struct Peer {
        bool loaded;
        std::optional<bool> answer; // FrRandomizerActive's; empty: no such export
        bool pauses;
    };
    constexpr Peer kPeers[] = {
        {false, std::nullopt, false}, {true, false, false}, {true, true, true}, {true, std::nullopt, true}};

    for (const Peer& peer : kPeers) {
        CAPTURE(peer.loaded);
        CAPTURE(peer.answer.has_value());
        CAPTURE(peer.pauses);
        const fr::PeerCheckPlan s_Plan = fr::PlanPeerCheck(PeerCheck::LoadScene, true, true, false,
                                                           fr::PeerRandomizerActive(peer.loaded, peer.answer));
        CHECK(s_Plan.paused == peer.pauses);
        CHECK(s_Plan.active == !peer.pauses);
    }
}
