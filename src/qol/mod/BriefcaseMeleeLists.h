#pragma once

// Long melee weapons in a briefcase (long_melee_briefcase, on by default; pure part and the evidence in
// qol/core/BriefcaseMelee.h). In Freelancer scenes, 1 s of game time after eLoading_ScenePlaying and every 5 s after
// (briefcases arrive during the mission: packed, bought, from a supply crate), the game's keyword manager is walked
// and every briefcase's ban list (UnconcealableItems) that still holds a long melee keyword (croquet mallet, katana,
// baseball bat, ...) gets each such node overwritten in place with the list's ITEM_SUITCASE id. The first pass and
// each pass that edits a list or fails a write log it (log_weapons). At the scene's clear (and on mod unload) every
// edited node still where it was and still holding what was written gets its own id back; one the game moved or
// changed is left alone, and an edit no clear put back is dropped at the next scene's start. Every engine read and
// write is guarded; the entry points catch everything.

#include "Feature.h"
#include "BriefcaseMelee.h"

#include <Glacier/ZScene.h>

#include <cstddef>
#include <cstdint>
#include <vector>

class BriefcaseMeleeLists final : public Feature {
public:
    // At config load.
    void Configure(bool p_On) { m_On = p_On; }

    // Game thread, from the SetLoadingStage detour: arms the first pass at eLoading_ScenePlaying of a Freelancer
    // scene.
    void OnLoadingStage(ESceneLoadingStage p_Stage, bool p_Freelancer) noexcept;

    // Game thread, every play-mode frame (game seconds).
    void OnFrame(double p_Seconds) noexcept override;

    // Game thread, at a scene clear (before the briefcases are destroyed) and on mod unload: puts every edited node
    // back, then forgets the scene.
    void Restore(const char* p_When) noexcept override;
    void OnSceneClear(const SceneClear&) noexcept override { Restore("scene clear"); }

private:
    // One node this overwrote.
    struct Edit {
        uintptr_t holder = 0; // the ban list's entity (ZEntityRef::m_pObj)
        fr::HashSetLayout layout;
        uintptr_t node = 0;  // the node's m_data
        int32_t vanilla = 0; // the melee id it held
        int32_t written = 0; // the suitcase id
    };

    void Pass(const char* p_When);
    bool EnsureIds();

    bool m_On = true;

    // Per scene.
    bool m_Armed = false;
    double m_Clock = 0.0;    // game seconds since eLoading_ScenePlaying
    double m_NextPass = 0.0; // game seconds
    size_t m_Passes = 0;
    bool m_IdsRead = false;
    bool m_LoggedNoIds = false;
    fr::BriefcaseBanIds m_Ban;
    std::vector<Edit> m_Edits;
};
