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

#include "EntityWalk.h" // VisitedEntity
#include "SupplierZone.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>

class EventText;

// What the walk also feeds. Every call runs on the game thread inside
// SupplierSites' guarded entry points, except WantsWalk (any thread).
class SupplierWalkExtension {
public:
    virtual ~SupplierWalkExtension() = default;

    // Whether it needs the walk in missions, decided live.
    virtual bool WantsWalk() const = 0;

    // During the walk: each entity the walk doesn't keep as a supplier package
    // helper, with its blueprint's TBLU (0: none read) and its class name
    // (empty when unread).
    virtual void Visit(const VisitedEntity& p_Entity, uint64_t p_Rid, std::string_view p_Class) = 0;

    // Right after the walk, before the zone is fitted: sets up what Visit
    // collected for p_Scene. Adds the faults its own reads hit to p_Faults and
    // returns its counts for the walk's line.
    virtual std::string Walked(std::string_view p_Scene, size_t& p_Faults) = 0;

    // Scene playing, once per walked mission.
    virtual void Playing() = 0;

    // Each frame from scene playing on: the play time (s).
    virtual void Tick(double p_Play) = 0;

    // A SupplierVisited event, on the next frame (after Tick).
    virtual void OnSupplierVisited() = 0;

    // A scene clear or a new load: the mission's state goes. Runs even when it
    // doesn't want the walk now.
    virtual void OnSceneClear() = 0;
};

class SupplierSites {
public:
    // At start-up (or none).
    void SetExtension(SupplierWalkExtension* p_Extension) { m_Extension = p_Extension; }

    // At config load: supplier_small_zone.
    void Configure(bool p_SmallZone) { m_Zone.Configure(p_SmallZone); }

    // Whether the walk runs, decided live: the zone needs it or the extension
    // wants it. Nothing runs when off. Any thread.
    bool On() const;

    // Game thread. The entry points catch and log whatever their body throws.
    void LoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept;
    void FrameTick(double p_GameSeconds) noexcept;
    // Runs even when off now: the settings may have been turned off mid-mission.
    void SceneClear() noexcept;

    // Any thread.
    void OnEventSent(uint32_t p_EventIndex, const EventText& p_Event) noexcept;

    SupplierZone& Zone() { return m_Zone; }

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
