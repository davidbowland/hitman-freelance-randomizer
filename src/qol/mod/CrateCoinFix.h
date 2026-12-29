#pragma once

// Supply crate coin (supply_crate_coin, on by default): in the safehouse's supply crate, the Outstanding Service coin
// is a stash item like the crate's other items, not a reward crate item. The flags, their ids and what is written are
// in qol/core/SupplyCrateCoin.h. Lines: "supply crate:" under log_safehouse, one per pass, none with the setting off.
//
// In the Freelancer safehouse, at eLoading_SceneStarted and again at eLoading_ScenePlaying, the coin's option is looked
// up under the crate in the safehouse brick and its two flags are set. The option first reads them when the crate is
// opened, during play. The second pass is there because the game sets other values in this brick between the two stages
// (GearSlotTotal.h); it writes only if the flags changed back.
//
// No entity is kept, and nothing is undone on a pause or unload: every load makes new entities with the game's values.
// Every engine read and write is guarded, and the entry point catches everything.

#include "Feature.h"
#include <Glacier/ZScene.h>

class CrateCoinFix final : public Feature {
public:
    // At config load. A visit under way keeps what it loaded with.
    void Configure(bool p_On) { m_On = p_On; }

    // Game thread, from the SetLoadingStage detour.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;

private:
    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context);

    bool m_On = false;
};
