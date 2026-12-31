#pragma once

// The timed prestige objectives' limits (timed_*; core/TimedLimits.h, core/TimedFetch.h). The limits exist only in the
// contract the server sends, so they are changed there: the detour of GetForPlay2, which fetches a contract for every
// mission load, restarts included, wraps its onOk. The wrapper hands the game a changed deep copy that it keeps until
// the game's onOk returns, or the response itself on any doubt. With timed_objectives off, nothing is wrapped.
//
// Missions won with a timed objective are timed from the game's events (fr::RunTimer), whatever the settings, and kept
// in FreelancerTimes.txt in the mods folder, which both mods with this feature share.
//
// Threads: the detour and the wrapper may each run on any. The detour takes everything the wrapper needs into one
// snapshot, and the wrapper uses only that and State, which it shares: never this object, which it may outlive.

#include "Feature.h"
#include "TimedFetch.h"

#include <Hooks.h>
#include <IPluginInterface.h> // DECLARE_PLUGIN_DETOUR

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

class FreelancerMod;

class TimedObjectives final : public Feature {
public:
    // The mission's prestige objective (OptinPayoutObjective) for StatusText, safe on any thread. Without a source it is
    // the one RunTimer saw activated.
    using ObjectiveSource = std::function<std::optional<int32_t>()>;
    explicit TimedObjectives(FreelancerMod& p_Core, ObjectiveSource p_Objective = {});

    // Before AddDetour (the Randomizer): the random change as the settings' texts and the campaign have it now. Called
    // at each fetch, on its thread, so it must be safe on any and must not call the SDK's settings.
    using ChangeSource = std::function<fr::TimedChange(const std::map<std::string, std::string>& p_Texts)>;
    void SetChangeSource(ChangeSource p_Source) { m_ChangeSource = std::move(p_Source); }

    // Game thread, once the settings are published to the menu.
    void AddDetour();
    // At unload. While the game still holds a wrapper, the DLL stays loaded: the wrapper's code is in it.
    void RemoveDetour();

    // Any thread: the mission's limit and where it comes from, when its prestige objective is a timed one; else empty.
    std::string StatusText() const;

    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;
    // Forgets the run alone: the old scene clears after the next mission's contract was fetched.
    void OnSceneClear(const SceneClear&) noexcept override;
    // Sent events only: the game also receives other sessions' ContractFailed for the same contract.
    void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) noexcept override;

private:
    DECLARE_PLUGIN_DETOUR(TimedObjectives, void, ZUserChannelContractsProxyBase_GetForPlay2, const ZString& id,
                          const ZString& locationId, const ZDynamicObject& extraGameChangedIds, int difficulty,
                          const std::function<void(const ZDynamicObject&)>& onOk,
                          const std::function<void(int)>& onError, ZAsyncContext* ctx,
                          const SHttpRequestBehavior& behavior);

    struct State;
    std::function<void(const ZDynamicObject&)> Wrap(std::string_view p_ContractId,
                                                    const std::function<void(const ZDynamicObject&)>& p_OnOk);

    FreelancerMod& m_Core;
    const ObjectiveSource m_Objective;
    ChangeSource m_ChangeSource;
    // Held by each wrapper too, every copy of one included, so its use count tells whether any is alive.
    const std::shared_ptr<State> m_State;
    std::atomic<bool> m_Mission {false}; // a Freelancer mission is loaded or loading
    bool m_Hooked = false;               // game thread
};
