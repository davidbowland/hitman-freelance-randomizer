#pragma once

// Guarded engine reads and calls shared by many features: entity-reference properties, positions, spawning an entity,
// property writes and listings. The spawn and the writes return 0 or the structured-exception code of a fault; the
// reads report a fault in what they return.

#include "Guid.h"

#include <Glacier/ZEntity.h>

#include <Common.h> // DWORD

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class IEntityFactory;
class ZHM5Item;
class ZObjectRef;
struct STypeID;

// An entity-reference property (ZEntityRef or TEntityRef<...>) read raw: its
// entity, or why not (missing, other type, fault).
struct RefRead {
    ZEntityType** entity = nullptr;
    std::string why; // empty when read
};

RefRead ReadEntityRefProperty(ZEntityType** p_Entity, std::string_view p_Name);

// The entities of a TArray of entity references, read raw, or why not.
struct RefArrayRead {
    std::vector<ZEntityType**> entities;
    std::string why; // empty when read
};

// At most p_MaxCount elements (more is implausible and reported as such).
RefArrayRead ReadEntityRefArray(ZEntityType** p_Entity, std::string_view p_Name, size_t p_MaxCount = 4'096);

// ZEntityManager::NewEntity under p_Parent, as the SDK's QuickSave mod creates its level-control entity.
uint32_t SpawnEntity(IEntityFactory* p_Factory, const ZEntityRef& p_Parent, ZEntityRef* p_Out);

// Writes a float32 property through the engine property setter (change handlers run).
uint32_t WriteFloatProperty(ZEntityType** p_Entity, std::string_view p_Name, float p_Value, bool* p_Ok);

// Writes an int32 property through the engine property setter (change handlers run).
uint32_t WriteInt32Property(ZEntityType** p_Entity, std::string_view p_Name, int32_t p_Value, bool* p_Ok);

// A bool property read raw; empty when it is missing, has a getter, isn't one byte, or reading it faults.
std::optional<bool> ReadBoolProperty(ZEntityType** p_Entity, std::string_view p_Name);

// Writes a bool property through the engine property setter (change handlers run).
uint32_t WriteBoolProperty(ZEntityType** p_Entity, std::string_view p_Name, bool p_Value, bool* p_Ok);

// Writes an EAIEventType property (a ZAISoundEventDescriptor's m_eType) through the engine property setter.
uint32_t WriteAIEventTypeProperty(ZEntityType** p_Entity, std::string_view p_Name, int32_t p_Value, bool* p_Ok);

// Writes a ZValueBool_Operation_Signal's m_eEvaluation (an EEvaluationType) through the engine property setter (change
// handlers run: the engine works the operation's value out again).
uint32_t WriteBoolOperationType(ZEntityType** p_Entity, std::string_view p_Name, int32_t p_Value, bool* p_Ok);

// A spatial entity's transform under its parent (m_eidParent): the
// m_mTransform property (SMatrix43: rows X, Y, Z, then the position) through
// the engine property setter (change handlers run); *p_Ok is SetProperty's
// result. Read the world transform back (ReadPosition) to see it took.
uint32_t WriteLocalTransform(ZEntityType** p_Entity, const std::array<float, 12>& p_Rows, bool* p_Ok);

// A spatial entity's world transform (rows X, Y, Z, then the position)
// through ZSpatialEntity::SetObjectToWorldMatrixFromEditor (the SDK editor's
// way to move an entity; the engine stores it under the parent); *p_Found:
// the entity has the spatial interface.
uint32_t WriteWorldTransform(ZEntityType** p_Entity, const std::array<float, 12>& p_Rows, bool* p_Found);

// One float32 property of an entity: read raw, or through its getter.
struct NamedFloat {
    std::string name; // "<no name>" when unreadable
    uint32_t id;
    std::optional<float> value; // empty when the getter read failed
    bool throughGetter;
};

// An entity's float32 properties, from its type's property table (at most
// p_Max entries looked at). Properties with a getter are read through it
// (ZEntityRef::GetProperty<float>, guarded). On a fault while listing, the
// properties read before it are kept.
struct FloatProperties {
    size_t total = 0;      // properties in the table (looked at: at most p_Max)
    size_t withGetter = 0; // float32 properties read through a getter
    std::vector<NamedFloat> floats;
    uint32_t faultCode = 0;
};

FloatProperties ReadFloatProperties(ZEntityType** p_Entity, size_t p_Max = 256);

// One ZString property of an entity, read raw, or through its getter.
struct NamedString {
    std::string name; // "<no name>" when unreadable
    uint32_t id;
    std::string value; // at most 127 characters; empty when not read
    bool read;         // false when the value could not be read
    bool throughGetter;
};

// An entity's ZString properties, from its type's property table (at most
// p_Max entries looked at), read guarded: raw storage, or the getter
// (ZEntityRef::GetProperty<ZString>) when the property has one. On a fault
// while listing, the properties read before it are kept.
struct StringProperties {
    std::vector<NamedString> strings;
    uint32_t faultCode = 0;
};

StringProperties ReadStringProperties(ZEntityType** p_Entity, size_t p_Max = 256);

// An entity's cached world position, read raw and guarded (no engine call):
// "at (x, y, z)" (with " (dirty)" when the cache is stale), "not spatial", or
// why not.
std::string PositionText(ZEntityType** p_Entity);

// The same position as numbers: empty for no entity, not spatial, a stale
// (dirty) cache or a fault.
struct WorldPosition {
    float x;
    float y;
    float z;
};

std::optional<WorldPosition> ReadWorldPosition(ZEntityType** p_Entity);

// An entity's world position, read guarded. A stale (dirty) cached world
// transform is never returned: with p_Refresh it is first refreshed as
// ZSpatialEntity::GetObjectToWorldMatrix does (the engine's
// ZSpatialEntity_UpdateCachedWorldMat composes the parent chain into the cache
// and clears the flag, nothing else; game thread only); without, it is left
// stale and reported so. Static set dressing can keep a dirty, all-zero cache
// well into play.
struct PositionRead {
    std::optional<WorldPosition> at; // empty: no entity, not spatial, stale or a fault
    // With at: the world rotation, the X, Y and Z axes (x, y, z each; Z is world up).
    std::optional<std::array<float, 9>> axes;
    bool spatial = false;   // the entity has the spatial interface
    bool stale = false;     // the cache is stale (not refreshed, or still dirty after)
    bool refreshed = false; // the engine refreshed a stale cache for this read
    uint32_t faultCode = 0;
};

PositionRead ReadPosition(ZEntityType** p_Entity, bool p_Refresh);

// A model's bounds, read guarded: a ZGeomEntity's primitive resource
// (m_ResourceID, its ZRenderPrimitiveResource m_vMin and m_vMax: the model's
// own bounds in its axes) times its m_PrimitiveScale (left out when not a
// plain positive scale). Only a resource of type PRIM is read.
struct GeomBoundsRead {
    std::optional<std::array<float, 6>> bounds; // min x, y, z, then max x, y, z (m); empty: unread
    bool geom = false;                          // the entity has the ZGeomEntity interface
    bool loaded = false;                        // its primitive resource has data
    uint32_t resourceType = 0;                  // that resource's type (with data)
    uint32_t faultCode = 0;
};

GeomBoundsRead ReadGeomBounds(ZEntityType** p_Entity);

// 47's entity (null before he exists, or on a fault), read guarded.
ZEntityType** ReadHeroEntity();

// One property of an entity's type table: name, engine type, size, whether it
// has a getter, and its first (up to 16) bytes of storage when it has none.
struct TableProperty {
    std::string name;     // "<no name>" when unreadable
    bool hasName = false; // the name was read
    uint32_t id = 0;
    std::string typeName;
    uint16_t typeSize = 0;
    bool hasGetter = false;
    uint8_t bytes[16] {};
    uint8_t byteCount = 0; // bytes read (0 with a getter)
    int64_t offset = 0;    // the storage's offset from the entity pointer (ZEntityRef::m_pObj)
};

// Every property of an entity's type table (at most p_Max), read guarded. On a
// fault while listing, the properties read before it are kept.
struct EntityPropertyTable {
    size_t total = 0;
    std::vector<TableProperty> properties;
    uint32_t faultCode = 0;
};

EntityPropertyTable ListEntityProperties(ZEntityType** p_Entity, size_t p_Max = 256);

// An item entity's ZHM5Item (by the registered type), owner and repository id
// (m_pItemConfigDescriptor->m_ItemID), read by ItemOf; SafeItem is its guard.
struct ItemOut {
    ZHM5Item* item;
    ZEntityType** owner;
    uint8_t id[16];
    bool hasId;
};

void ItemOf(ZEntityType** p_Entity, ItemOut* p_Out);
DWORD SafeItem(ZEntityType** p_Entity, ItemOut* p_Out);

// An item entity's repository id (SafeItem, then the id when it has one); empty
// for no item, no id or a fault (*p_Fault, when given, gets the fault code or 0).
std::optional<fr::Guid> ReadItemRepositoryId(ZEntityType** p_Entity, DWORD* p_Fault = nullptr);

// A pin payload: its type and, when it holds an entity reference (ZEntityRef
// or TEntityRef<...>, the entity first), the entity. SafeEntityPayload reads it guarded.
struct EntityPayloadOut {
    const STypeID* type;
    char typeName[96];
    uint16_t size;
    ZEntityType** entity;
};

DWORD SafeEntityPayload(const ZObjectRef* p_Data, EntityPayloadOut* p_Out);

// A type's name (IType::pszTypeName), read guarded: at most 127 characters of
// printable ASCII; any other character empties it (a garbage pointer, not a
// name). Returns 0 or the fault code.
struct TypeNameOut {
    char name[128];
};

DWORD SafeTypeName(const STypeID* p_TypeId, TypeNameOut* p_Out);
