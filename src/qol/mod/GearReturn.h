#pragma once

// Putting gear away after missions (put_gear_away; the rules in qol/core/GearReturn.h), in the Randomizer and
// Essentials.
//
// At a mission's exit (EvergreenExitTriggered) every item that reached 47, and every gear wall item the Randomizer's
// random loadout lent him, gets a plan (with the setting off, only the lent ones). From then until the mission's save
// (its first CpdSet with InventoryItems) the planned items get rounds of signals on evergreen_setup's "Persistent
// items" (the wall), "Transient items" (the tool case) and "Inventory items" (the loadout), and the save is checked
// against the plans. The first round goes out from the exit event itself, in case the save comes before a frame; the
// others from the frame update.
//
// An item's round ends at its first fault (fr::SendGearRound), and the home list comes first: a fault there leaves the
// loadout's copy alone, as it may be the only one.
//
// Nothing outlives the scene, so a pause (Freelancer Essentials) or an unload has nothing to put back.
//
// Threads and locks: the event and game threads call in; m_Mutex guards the state below and comes last: it is only held
// for this class's own reads and writes (and log lines), never while a signal is sent or while ItemOwnership or the
// loadout facts source is called. So any caller may hold any lock when it calls HasPlan, and a signal may raise events
// and pins that come back into this class or take any other feature's lock (see SendRound).
//
// Logged under log_loadout as "gear return..." lines.

#include "Feature.h"
#include "../core/GearReturn.h"
#include "ItemOwnership.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class EventText;

// What the Randomizer's random loadout knows at the exit.
struct GearLoadoutFacts {
    struct Lent {
        fr::Guid id;
        std::string name;
    };
    std::vector<Lent> wall;          // taken from the gear wall for this mission, and the game was asked to create it
    std::vector<Lent> inCase;        // the same, from the tool case
    std::vector<fr::Guid> briefcase; // delivered in a briefcase (or onto 47's back), from either or from neither
    std::vector<fr::Guid> excluded;  // the hand-out guard keeps these out of the save
};

class GearReturn final : public Feature {
public:
    explicit GearReturn(ItemOwnership& p_Ownership) : m_Ownership(p_Ownership) {}
    GearReturn(const GearReturn&) = delete;
    GearReturn& operator=(const GearReturn&) = delete;

    // At config load (put_gear_away); used at the next exit.
    void Configure(fr::PutAway p_Mode);

    // The Randomizer's random loadout, at init (null: none, as in Freelancer Essentials). Called at the exit event,
    // before the loadout sees that event, and without m_Mutex.
    using LoadoutFactsSource = std::function<GearLoadoutFacts()>;
    void SetLoadoutFactsSource(LoadoutFactsSource p_Source);

    // Game thread: a scene loads (LoadScene, or a restart's eLoading_AssetsLoaded).
    void OnSceneLoad(const SceneLoad& p_Load) noexcept override;
    // Game thread, from the SetLoadingStage detour: finds the three lists in a mission.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;
    // Game thread, at a scene clear (and when Freelancer Essentials pauses or runs again).
    void OnSceneClear(const SceneClear&) noexcept override;

    // From the OnEventSent detour, after ItemOwnership's (the ledger is complete and the CpdSet merged) and before the
    // random loadout's (whose save check asks HasPlan).
    void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) noexcept override;
    // Frame update (game thread): the rounds from the exit to the save.
    void OnFrame(double p_GameSeconds) noexcept override;

    // This mission's exit gave p_Id a plan that acts (until the next scene load or clear).
    bool HasPlan(const fr::Guid& p_Id) const;

private:
    struct Item {
        fr::Guid id;
        std::string name;
        fr::GearPlan plan;
    };

    // By fr::GearList.
    using ListEntities = std::array<ZEntityType**, 3>;

    void LoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage);
    void EventSent(uint32_t p_EventIndex, const EventText& p_Event);
    void Exit(uint32_t p_EventIndex);
    void SaveCheck(uint32_t p_EventIndex, const std::string& p_Json);
    void SendRound(bool p_ExitRound);
    void Forget(const char* p_When); // m_Mutex held: the scene's lists, exit and plans

    ItemOwnership& m_Ownership;

    std::atomic<bool> m_Mission {false};          // also read by the event hook without m_Mutex
    std::atomic<bool> m_RoundsOn {false};         // from the exit until the save; also read by OnFrame without m_Mutex
    std::atomic<std::thread::id> m_GameThread {}; // the thread OnFrame runs on (none before the first)

    // Guards everything below.
    mutable std::mutex m_Mutex;

    fr::PutAway m_Mode = fr::PutAway::Owned;
    LoadoutFactsSource m_Source;

    // This scene.
    uint64_t m_SceneGen = 0; // bumped at each scene load and clear: work begun before one stops
    ListEntities m_Lists {};
    bool m_ExitSeen = false;
    bool m_SaveSeen = false;
    std::vector<Item> m_Items; // the plans that act
    double m_Seconds = 0;      // game time since the exit
    double m_SecondsSinceRound = 0;
    uint32_t m_TicksSinceRound = 0;
    size_t m_ExitRounds = 0;
    size_t m_FrameRounds = 0;
};
