#include "doctest.h"

#include "EssentialsPause.h"

#include <string_view>

namespace {

using fr::PeerAction;
using fr::PeerCheck;

struct Row {
    PeerCheck check;
    bool enabled, wasActive, wasPaused, randomizerActive;
    // The plan.
    bool active, paused;
    PeerAction action;
    bool startUpdates;
};

constexpr PeerCheck kInit = PeerCheck::EngineInitialized;
constexpr PeerCheck kFirst = PeerCheck::FirstLoadScene;
constexpr PeerCheck kLater = PeerCheck::LoadScene;

// clang-format off
constexpr Row kRows[] = {
    // check  enabled wasActive wasPaused randomizer | active paused action               updates
    // OnEngineInitialized: nothing ran yet, so nothing is put back.
    {kInit,  true,   false,    false,    false,       true,  false, PeerAction::None,    false},
    {kInit,  true,   false,    false,    true,        false, true,  PeerAction::None,    false},
    // Disabled: never active; its update check starts here unless the Randomizer is active.
    {kInit,  false,  false,    false,    false,       false, false, PeerAction::None,    true},
    {kInit,  false,  false,    false,    true,        false, true,  PeerAction::None,    false},
    // A LoadScene, Randomizer active: a running Essentials pauses (puts back its changes), a paused one stays so.
    {kFirst, true,   true,     false,    true,        false, true,  PeerAction::Pause,   false},
    {kLater, true,   true,     false,    true,        false, true,  PeerAction::Pause,   false},
    {kFirst, true,   false,    true,     true,        false, true,  PeerAction::None,    false},
    {kLater, true,   false,    true,     true,        false, true,  PeerAction::None,    false},
    // ... after a failed first check (neither running nor paused): paused, nothing to put back.
    {kFirst, true,   false,    false,    true,        false, true,  PeerAction::None,    false},
    // A LoadScene, no active Randomizer: Essentials runs and starts its update check.
    {kFirst, true,   true,     false,    false,       true,  false, PeerAction::None,    true},
    {kLater, true,   true,     false,    false,       true,  false, PeerAction::None,    true},
    {kFirst, true,   false,    true,     false,       true,  false, PeerAction::Resume,  true},
    {kLater, true,   false,    true,     false,       true,  false, PeerAction::Resume,  true},
    // ... after a failed first check: it starts (not "running again": nothing was paused).
    {kFirst, true,   false,    false,    false,       true,  false, PeerAction::Start,   true},
    // A LoadScene check while disabled (no detour calls it): the state stays, nothing happens.
    {kLater, false,  false,    true,     false,       false, true,  PeerAction::None,    false},
    {kLater, false,  false,    false,    true,        false, false, PeerAction::None,    false},
};
// clang-format on

} // namespace

TEST_CASE("essentials pause: PlanPeerCheck gives each check's state, action and update start") {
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

TEST_CASE("essentials pause: at a normal start the first LoadScene check comes before OnEngineInitialized's") {
    // The main menu's LoadScene checks first: Essentials runs and starts its update check.
    const fr::PeerCheckPlan s_First = fr::PlanPeerCheck(PeerCheck::FirstLoadScene, true, false, false, false);
    REQUIRE(s_First.active);
    REQUIRE(s_First.action == PeerAction::Start);

    // OnEngineInitialized then, nothing changed: Essentials keeps running, nothing to redo.
    const PeerCheck s_Engine = fr::EngineInitializedCheck(true);
    const fr::PeerCheckPlan s_Same = fr::PlanPeerCheck(s_Engine, true, s_First.active, s_First.paused, false);
    CHECK(s_Same.active);
    CHECK_FALSE(s_Same.paused);
    CHECK(s_Same.action == PeerAction::None);

    // An active Randomizer found then: what Essentials patched since the first LoadScene is put back.
    const fr::PeerCheckPlan s_Pause = fr::PlanPeerCheck(s_Engine, true, s_First.active, s_First.paused, true);
    CHECK(s_Pause.paused);
    CHECK_FALSE(s_Pause.active);
    CHECK(s_Pause.action == PeerAction::Pause);

    // The first LoadScene check failed (Essentials ran neither): it starts, forgetting what the skipped detours left.
    CHECK(fr::PlanPeerCheck(s_Engine, true, false, false, false).action == PeerAction::Start);

    // A mid-session load (no LoadScene first): the session's first check, as before.
    const fr::PeerCheckPlan s_MidSession =
        fr::PlanPeerCheck(fr::EngineInitializedCheck(false), true, false, false, true);
    CHECK(s_MidSession.paused);
    CHECK(s_MidSession.action == PeerAction::None);
    CHECK(fr::PlanPeerCheck(fr::EngineInitializedCheck(false), false, false, false, false).startUpdates);
}

TEST_CASE("essentials pause: UpdateCheckWaitText follows when the plan starts the update check") {
    // Paused and disabled: no later check of the session starts the updates, and the text says so.
    for (const bool s_RandomizerActive : {true, false})
        CHECK_FALSE(fr::PlanPeerCheck(PeerCheck::LoadScene, false, false, true, s_RandomizerActive).startUpdates);
    const std::string_view s_Never = fr::UpdateCheckWaitText(false, true);
    CHECK(s_Never.starts_with("no check this session"));

    // Paused and enabled: a scene load without an active Randomizer runs Essentials and starts the check.
    const fr::PeerCheckPlan s_Resumed = fr::PlanPeerCheck(PeerCheck::LoadScene, true, false, true, false);
    CHECK(s_Resumed.active);
    CHECK(s_Resumed.startUpdates);

    // Not paused: enabled waits for the first scene load; disabled starts at OnEngineInitialized.
    CHECK(fr::PlanPeerCheck(PeerCheck::FirstLoadScene, true, false, false, false).startUpdates);
    CHECK(fr::PlanPeerCheck(PeerCheck::EngineInitialized, false, false, false, false).startUpdates);
    CHECK(fr::UpdateCheckWaitText(true, false).find("first scene load") != std::string_view::npos);
    CHECK(fr::UpdateCheckWaitText(false, false).find("game finishes starting") != std::string_view::npos);

    // Only the paused, disabled state promises nothing.
    for (const bool s_Enabled : {true, false})
        for (const bool s_Paused : {true, false})
            CHECK((fr::UpdateCheckWaitText(s_Enabled, s_Paused).find("starts") != std::string_view::npos) ==
                  (s_Enabled || !s_Paused));
}

TEST_CASE("essentials pause: PausedCalloutText differs only in the older Randomizer's way back") {
    const fr::PausedCalloutCopy s_Current = fr::PausedCalloutText(false);
    const fr::PausedCalloutCopy s_Older = fr::PausedCalloutText(true);

    for (const fr::PausedCalloutCopy& s_Text : {s_Current, s_Older}) {
        CHECK_FALSE(s_Text.title.empty());
        CHECK_FALSE(s_Text.body.empty());
        CHECK_FALSE(s_Text.uninstall.empty());
    }

    // The heading and the uninstall paragraph are the same either way.
    CHECK(s_Current.title == s_Older.title);
    CHECK(s_Current.uninstall == s_Older.uninstall);

    // The body's opening sentences are shared; only the sentences after them differ, and both end a sentence.
    CHECK(s_Current.body != s_Older.body);
    size_t s_Shared = 0;

    while (s_Shared < s_Current.body.size() && s_Shared < s_Older.body.size() &&
           s_Current.body[s_Shared] == s_Older.body[s_Shared])
        ++s_Shared;

    const std::string_view s_Prefix = s_Current.body.substr(0, s_Current.body.rfind(". ", s_Shared) + 2);
    CHECK(s_Prefix.size() > 2);
    CHECK(s_Older.body.starts_with(s_Prefix));
    CHECK(s_Current.body.size() > s_Prefix.size());
    CHECK(s_Older.body.size() > s_Prefix.size());
    CHECK(s_Current.body.ends_with('.'));
    CHECK(s_Older.body.ends_with('.'));
}
