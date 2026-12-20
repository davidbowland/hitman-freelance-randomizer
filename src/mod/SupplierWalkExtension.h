#pragma once

// What SupplierSites' walk (SupplierSites.h) also feeds: the Randomizer's
// supplier walk (SupplierWalk.h).

#include "EntityWalk.h" // VisitedEntity

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// Every call runs on the game thread inside SupplierSites' guarded entry
// points, except WantsWalk (any thread).
class SupplierWalkExtension {
public:
    virtual ~SupplierWalkExtension() = default;

    // Whether it needs the walk in missions, decided live.
    virtual bool WantsWalk() const = 0;

    // Right before the walk, outside its timing: loads what the walk's
    // handling needs.
    virtual void Walking() = 0;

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
