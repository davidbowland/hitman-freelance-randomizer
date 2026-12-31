#pragma once

// Showdown selection (showdown_auto_select, on by default): when the showdown is the only mission left, the safehouse
// selects its location as if the player picked it on the map, which stays closed. When to select and which location
// are in qol/core/ShowdownSelect.h. Lines: "showdown select:" under log_safehouse, none with the setting off.
//
// In the Freelancer safehouse, at eLoading_ScenePlaying, the entities are looked up by id in the safehouse brick. While
// the visit's selector runs, four of their bools are read every quarter second. To select, the location's transmitter
// in the map gets SetTravelDestination true, as on a pick; once the game has the selection, the safehouse's showdown
// state is set, which the game does itself only when the player leaves the map.
//
// The entities are kept for the visit only: forgotten at the next load, a scene clear, a pause and an unload. The
// selection is the game's and stays. Every engine read and signal is guarded, and every entry point catches everything.

#include "Feature.h"
#include "../core/ShowdownSelect.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <cstdint>
#include <optional>
#include <string>

class ShowdownSelect final : public Feature {
public:
    // At config load. A visit under way keeps what it loaded with.
    void Configure(bool p_On) { m_On = p_On; }

    // Game thread, from the SetLoadingStage detour.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;
    // Game thread, every play-mode frame but while the next scene loads (QolFeatures::m_ShowdownFrame).
    void Tick(double p_Dt) noexcept;
    void OnSceneClear(const SceneClear&) noexcept override { m_Visit.reset(); }
    void Restore(const char* p_Why) noexcept override;

private:
    // The entities of one safehouse visit, all found.
    struct Visit {
        ZEntityType** dataLoaded = nullptr;
        ZEntityType** showdownActive = nullptr;
        ZEntityType** anySelected = nullptr;
        ZEntityType** mapOpen = nullptr;
        ZEntityType** campaign = nullptr;      // CampaignStatus
        ZEntityType** showdownState = nullptr; // VBB_LeaderCorneredStateActive
        ZEntityType** map = nullptr;
        ZEntityBlueprintFactoryBase* mapFactory = nullptr;

        fr::ShowdownSelector selector;
        bool running = true;    // false: nothing more this visit
        double sincePoll = 0.0; // game seconds
        std::optional<fr::ShowdownReading> logged;
        int changesLogged = 0;
    };

    // The showdown's transmitter in the map, or why there is none to signal.
    struct Target {
        ZEntityType** transmitter = nullptr;
        std::string what; // the location's destination number and how it was found
        std::string why;  // empty when found
    };

    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context);
    void Find(ZEntitySceneContext* p_Context);
    static void Poll(Visit& p_Visit, double p_Seconds);
    static void LogChange(Visit& p_Visit, const fr::ShowdownReading& p_Reading);
    static Target FindTarget(const Visit& p_Visit);
    static void Select(Visit& p_Visit);
    static void ShowState(const Visit& p_Visit);

    bool m_On = false;
    std::optional<Visit> m_Visit; // empty outside the safehouse, with the setting off or with something missing
};
