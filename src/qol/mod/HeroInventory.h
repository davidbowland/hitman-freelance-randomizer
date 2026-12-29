#pragma once

// 47 and his inventory subcontroller, read guarded, and CreateItem into it: how the free items and the Randomizer's
// loadout give 47 items (no gear slot is used). Game thread.

#include "Guid.h"

#include <cstdint>
#include <string>

class ZEntityType;
class ZHitman5;

// The local player: his entity and ZHitman5 (null before he spawns).
struct HeroOut {
    ZEntityType** entity;
    ZHitman5* hitman;
};

// Returns 0, or the fault code.
uint32_t SafeHero(HeroOut* p_Out);

// 47's inventory subcontroller: Found (p_Out set), NotYet (47 or his subcontrollers are not there yet) or Failed;
// p_Text says which subcontroller (by class name, else #6 as the SDK's Assets mod) or why.
enum class HeroFind : uint8_t { Found, NotYet, Failed };

struct HeroInventoryRef {
    ZEntityType** hero = nullptr;
    void* inventory = nullptr; // ZCharacterSubcontrollerInventory
};

HeroFind FindHeroInventory(HeroInventoryRef& p_Out, std::string& p_Text);

// ZCharacterSubcontrollerInventory::CreateItem(id, "", {}, type) in `inventory`, as the SDK's Assets mod calls it
// for "Add to inventory"; `result`: the call's result.
struct CreateArgs {
    void* inventory;
    fr::Guid id;
    int32_t type;
    void* result;
};

// Returns 0, or the fault code. While it runs, InOwnCreate() is true on this thread.
uint32_t SafeCreateItem(CreateArgs* p_Args);

// Whether this thread is inside SafeCreateItem: the CreateItem detour tells the mod's own calls from the game's.
bool InOwnCreate();
