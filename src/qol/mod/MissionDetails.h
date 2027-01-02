#pragma once

// Mission details (mission_details_stay, on by default): the targets, safes, couriers and suppliers on the safehouse's
// big screen stay there after the player picks a prestige objective. Lines: "mission details:" under log_safehouse,
// none with the setting off.
//
// The game hides the objective cards and the details together, through a visibility controller whose target is the
// container of both. In the Freelancer safehouse, at eLoading_SceneAllocated, that target becomes the cards' own
// container, so the game hides and shows the cards alone. If that worked, the details' container is made a little
// taller at eLoading_ScenePlaying, and their black backing stretches to its height: with the cards hidden, icons of the
// screen's background video would touch the details. The size goes through the game's property setter, so that the game
// lays the container's children out again.
//
// The normal game shows neither the cards nor the details before a first syndicate is completed. Here the details show
// then too, once a destination is selected.
//
// No entity is kept and nothing is put back: the entities go with the scene. Every entity read and write is guarded.

#include "Feature.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

class MissionDetails final : public Feature {
public:
    // At config load. A change counts from the next safehouse load.
    void Configure(bool p_On) { m_On = p_On; }

    // Game thread, from the SetLoadingStage detour.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;

private:
    void LoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage);

    bool m_On = false;
    bool m_Pointed = false; // this load's controller points at the cards, and the details' height is still to do
};
