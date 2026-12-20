#pragma once

// Guarded reads of a template instance's blueprint (STemplateEntityBlueprint, behind
// ZTemplateEntityBlueprintFactory::m_pTemplateEntityBlueprint): the blueprint of a template instance or factory, its
// sub-entities' ids and authored names, and one sub-entity of the template that owns an entity. Game thread.
// BlueprintRead.h (the Randomizer's) adds the pin connection reads.

#include <Glacier/ZEntity.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct STemplateEntityBlueprint;

// More sub-entities or connections than this in one blueprint means the read is garbage.
inline constexpr size_t kMaxBlueprintElements = 100'000;

// The template blueprint of the template instance p_Root is the root of
// (its own blueprint factory), or null with *p_Why set. The factory is taken
// as a ZTemplateEntityBlueprintFactory only when its blueprint's sub-entity
// count and root index match the factory's.
const STemplateEntityBlueprint* TemplateBlueprintOf(ZEntityType** p_Root, std::string* p_Why);

// The same for a blueprint factory in hand: e.g. a nested template instance's
// (EntityWalk's LookUpSubEntity), whose entity has no factory of its own.
const STemplateEntityBlueprint* TemplateBlueprintOfFactory(ZEntityBlueprintFactoryBase* p_Factory, std::string* p_Why);

// One sub-entity of the template instance that owns p_Entity (its owning
// entity's template): its blueprint, its index, its authored name and the
// int32 constants of the pin connections from and to it.
struct OwnedSubEntity {
    const STemplateEntityBlueprint* blueprint = nullptr; // the owning template's
    ZEntityType** owner = nullptr;                       // the owning template instance's root
    int index = -1;
    std::string name;
    std::vector<int32_t> connectionConstants;
};

// p_Entity as a sub-entity of its owning entity's template, matched by its
// sub-entity id p_Id (the blueprint's entry at that index must carry the id),
// or empty with *p_Why set.
std::optional<OwnedSubEntity> ReadOwnedSubEntity(ZEntityType** p_Entity, uint64_t p_Id, std::string* p_Why);

// The blueprint's sub-entity at p_Index: its id and its authored name (cut to fit).
struct BlueprintSubName {
    uint64_t id;
    char name[160];
};

// Read guarded. Returns 0, or the fault code.
uint32_t ReadBlueprintSubName(const STemplateEntityBlueprint* p_Blueprint, size_t p_Index, BlueprintSubName* p_Out);
