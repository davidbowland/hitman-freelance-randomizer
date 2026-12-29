#pragma once

// The supplier's sites in Freelancer missions: the walk that finds them and
// the supplier's scene life, for supplier_small_zone (SupplierZone.h) and an
// extension (the Randomizer's supplier walk, SupplierWalk.h).
// - At eLoading_SceneStarted one walk of the loaded bricks collects the
//   supplier package helpers (TBLU fr::kSupplierPackageTblu) and the box
//   volumes, and hands every other entity to the extension. It runs once per
//   mission when the zone needs it (on, or boxes to restore) or the extension
//   wants it.
// - From scene playing on, the play time and each SupplierVisited event go to
//   the zone's diagnostics and the extension.
// - The main menu forgets the zone's session memory.
// Lines start with "supplier walk". Every engine read is guarded; the entry
// points catch whatever their body throws.

#include "Feature.h"
#include "SupplierWalkExtension.h"
#include "SupplierZone.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>

class EventText;

class SupplierSites final : public Feature {
public:
    // At start-up (or none).
    void SetExtension(SupplierWalkExtension* p_Extension) { m_Extension = p_Extension; }

    // At config load: supplier_small_zone.
    void Configure(bool p_SmallZone) { m_Zone.Configure(p_SmallZone); }

    // Whether the walk runs, decided live: the zone needs it or the extension
    // wants it. Nothing runs when off. Any thread.
    bool On() const;

    // Game thread. The entry points catch and log whatever their body throws.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;
    void OnFrame(double p_GameSeconds) noexcept override;
    // Runs even when off now: the settings may have been turned off mid-mission.
    void OnSceneClear(const SceneClear&) noexcept override;

    // Any thread.
    void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) noexcept override;

    // Freelancer Essentials pausing (game thread) or the mod unloading (any thread, after the detours are removed):
    // the zone's boxes back to their originals (SupplierZone::RestoreAll). p_GameThread: pausing.
    void RestoreZones(const char* p_Why, bool p_GameThread) noexcept { m_Zone.RestoreAll(p_Why, p_GameThread); }
    void Restore(const char* p_When) noexcept override { RestoreZones(p_When, false); }

private:
    void Stage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage);
    void Tick(double p_GameSeconds);
    void Clear();
    void EventSent(const EventText& p_Event);

    void Arm(bool p_Mission, std::string_view p_Scene);
    void Forget();
    void Walk(const TArray<SBrickAllocationInfo>& p_Bricks);
    const std::string& ClassNameOf(ZEntityType* p_Type);

    SupplierWalkExtension* m_Extension = nullptr;
    SupplierZone m_Zone;

    // Game thread, per load.
    std::string m_Scene;
    bool m_Mission = false;
    bool m_Found = false;
    bool m_Playing = false;
    double m_Play = 0.0;

    // Game thread, session.
    std::unordered_map<const void*, std::string> m_ClassNames; // class STypeID* -> name

    // Any thread.
    std::atomic<bool> m_EventsOn {false};
    std::atomic<bool> m_VisitPending {false};
};
