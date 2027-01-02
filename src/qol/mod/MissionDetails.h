#pragma once

// Mission details (mission_details_stay, on by default): the targets, safes, couriers and suppliers on the safehouse's
// big screen stay there after the player picks a prestige objective. Lines: "mission details:" under log_safehouse,
// none with the setting off.
//
// The game hides the objective cards and the details together, through a visibility controller whose target is the
// container of both. In the Freelancer safehouse, at eLoading_SceneAllocated, that target becomes the cards' own
// container, so the game hides and shows the cards alone. Only then, the details' black backing is made a little
// taller: with the cards hidden, icons of the screen's background video would touch the details.
//
// Nothing is kept or put back: the entities go with the scene. Every engine read and write is guarded.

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
    void LoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) const;

    bool m_On = false;
};
