// The back attach points of long melee weapons (see BackAttach.h). Raw-pointer steps follow the guard pattern in
// Guard.h.

#include "BackAttach.h"

#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "Guard.h"
#include "LogTopics.h"
#include "LongMeleeHolster.h"
#include "ModLog.h"
#include "PinIds.h"
#include "SpatialProps.h"

#include <Globals.h>

#include <Glacier/Hash.h>
#include <Glacier/Reflection.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZSpatialEntity.h>
#include <Glacier/ZString.h>
#include <Glacier/ZTypeRegistry.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <optional>
#include <string_view>

namespace {

constexpr std::string_view kTag = "back attach";
constexpr std::string_view kBackAttach = "m_PosBackAttach";
constexpr uint64_t kEmitterId = 0xdfb265221c4bf4c1; // the 3D audio emitter in VR_CloseCombat_SoundSetup
constexpr size_t kMaxQueue = 4096;                  // NPCs' items raise these pins too
constexpr size_t kMaxNodes = 128;
constexpr int kMaxDepth = 8;

const STypeID* SpatialType() {
    static const STypeID* s_Type = nullptr;

    if (!s_Type && Globals::TypeRegistry && *Globals::TypeRegistry)
        s_Type = (*Globals::TypeRegistry)->GetTypeID(ZString(std::string_view("ZSpatialEntity")));

    return s_Type;
}

struct Node {
    ZEntityType** entity;
    const ZSpatialEntity* spatial;
    const ZSpatialEntity* parent; // its transform parent
    int depth;
};

struct Nodes {
    size_t count;
    Node node[kMaxNodes];
};

struct WalkArgs {
    ZEntityType** from;
    const STypeID* spatialType;
    bool up; // the transform parents instead of the subtree
};

void AddNode(Nodes* p_Out, const ZSpatialEntity* p_Spatial, int p_Depth) {
    ZEntityRef s_Ref;
    p_Spatial->GetID(s_Ref);
    p_Out->node[p_Out->count++] = {s_Ref.m_pObj, p_Spatial, p_Spatial->m_pTransformParent, p_Depth};
}

__declspec(noinline) void WalkOf(const WalkArgs* p_Args, Nodes* p_Out) {
    const auto* s_Start =
        static_cast<const ZSpatialEntity*>(ZEntityRef(p_Args->from).QueryInterface(p_Args->spatialType));

    if (!s_Start)
        return;

    AddNode(p_Out, s_Start, 0);

    for (size_t i = 0; i < p_Out->count; ++i) {
        const Node s_Node = p_Out->node[i];

        if (s_Node.depth >= kMaxDepth)
            break; // breadth first: the rest are as deep

        if (p_Args->up) {
            if (s_Node.parent)
                AddNode(p_Out, s_Node.parent, s_Node.depth + 1);
            continue;
        }

        for (const ZSpatialEntity* s_Child = s_Node.spatial->m_pTransformChildren; s_Child && p_Out->count < kMaxNodes;
             s_Child = s_Child->m_pTransformNext)
            AddNode(p_Out, s_Child, s_Node.depth + 1);
    }
}

__declspec(noinline) DWORD SafeWalk(const WalkArgs* p_Args, Nodes* p_Out) {
    DWORD s_Code = 0;

    __try {
        WalkOf(p_Args, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// An entity and, breadth first, its transform subtree, or with p_Up its transform parents, nearest first. A fault
// (added to *p_Faults) keeps what was read before it. Empty for no entity or one that is not spatial.
std::vector<Node> Walk(ZEntityType** p_From, bool p_Up, std::string* p_Faults) {
    const WalkArgs s_Args {p_From, SpatialType(), p_Up};

    if (!s_Args.from || !s_Args.spatialType)
        return {};

    Nodes s_Nodes {};

    if (const DWORD s_Code = SafeWalk(&s_Args, &s_Nodes))
        *p_Faults += fmt::format("; walking the transforms: {}", FaultText(s_Code));

    return {s_Nodes.node, s_Nodes.node + s_Nodes.count};
}

// The item's top: the nearest entity at or above both its hand attach point and its geometry. Both belong to the item,
// so this does too, and nothing of 47's (the item hangs from his hand) is under it. Null when they don't meet below 47.
ZEntityType** TopOf(ZEntityType** p_Hand, ZEntityType** p_Geom, ZEntityType** p_Hero, std::string* p_Faults) {
    const std::vector<Node> s_GeomUp = Walk(p_Geom, true, p_Faults);

    for (const Node& s_Node : Walk(p_Hand, true, p_Faults)) {
        if (s_Node.entity == p_Hero)
            break;

        if (std::any_of(s_GeomUp.begin(), s_GeomUp.end(),
                        [&](const Node& p_Other) { return p_Other.spatial == s_Node.spatial; }))
            return s_Node.entity;
    }

    return nullptr;
}

// The emitter in the item's transform tree and its transform parent, the item art; null when it is not there.
struct EmitterRead {
    ZEntityType** emitter = nullptr;
    ZEntityType** art = nullptr;
};

EmitterRead FindEmitter(ZEntityType** p_Top, std::string* p_Faults) {
    const std::vector<Node> s_Tree = Walk(p_Top, false, p_Faults);

    for (const Node& s_Node : s_Tree) {
        std::string s_Class;
        uint64_t s_Id = 0;

        if (s_Node.depth == 0 || ReadEntityClassName(s_Node.entity, s_Class, &s_Id) || s_Id != kEmitterId)
            continue;

        for (const Node& s_Parent : s_Tree)
            if (s_Parent.spatial == s_Node.parent)
                return {s_Node.entity, s_Parent.entity};
    }

    return {};
}

// The item's model in the art's axes.
std::optional<fr::ModelBounds> ModelIn(const fr::SpatialTransform& p_Art, ZEntityType** p_Geom) {
    const GeomBoundsRead s_Read = ReadGeomBounds(p_Geom);
    const std::optional<fr::SpatialTransform> s_Geom = ReadSpatial(p_Geom);

    if (!s_Read.bounds || !s_Geom)
        return std::nullopt;

    return fr::BoundsInArt(fr::LocalTransform(p_Art, *s_Geom), *s_Read.bounds);
}

// A TEntityRef<ZSpatialEntity> as it is stored.
struct RawRef {
    ZEntityType** entity;
    void* spatial;
};

struct SetRefArgs {
    ZEntityType** item;
    const STypeID* spatialType;
    RawRef ref; // the entity given, its spatial interface found
    bool ok;
};

// Through the engine's property setter, with the property's own type.
__declspec(noinline) void SetBackAttachOf(SetRefArgs* p_Args) {
    p_Args->ref.spatial = ZEntityRef(p_Args->ref.entity).QueryInterface(p_Args->spatialType);

    if (!p_Args->ref.spatial)
        return;

    const uint32_t s_Id = Hash::Crc32(kBackAttach.data(), kBackAttach.size());
    ZEntityRef s_Item(p_Args->item);
    const auto* s_Property = s_Item->GetType()->FindProperty(s_Id);

    if (!s_Property || !s_Property->m_pPropertyInfo || !s_Property->m_pPropertyInfo->m_Type)
        return;

    ZObjectRef s_Value;
    s_Value.Assign(s_Property->m_pPropertyInfo->m_Type, &p_Args->ref);
    p_Args->ok = s_Item.SetProperty(s_Id, s_Value);
}

__declspec(noinline) DWORD SafeSetBackAttach(SetRefArgs* p_Args) {
    DWORD s_Code = 0;

    __try {
        SetBackAttachOf(p_Args);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// Gives a weapon in 47's hands its attach point, unless it has one. Empty, or why it has none. *p_Done: what was set,
// for the log; left empty for a weapon that has an attach point: its template's (Excalibur), or the one set here at an
// earlier pickup.
std::string SetUp(ZEntityType** p_Item, const PropertyLocation& p_Back, ZEntityType** p_Hero, std::string* p_Done) {
    if (p_Back.status != PropertyLocation::Status::Ok || p_Back.typeSize != sizeof(RawRef) ||
        !std::string_view(p_Back.typeName).starts_with("TEntityRef<"))
        return fmt::format("{} is not a plain entity reference (status {}, type \"{}\", {} bytes)", kBackAttach,
                           static_cast<int>(p_Back.status), p_Back.typeName, p_Back.typeSize);

    RawRef s_Now {};

    if (const uint32_t s_Code = ReadEngineBytes(p_Back.address, &s_Now, sizeof(s_Now)))
        return fmt::format("{} unread: {}", kBackAttach, FaultText(s_Code));

    if (s_Now.entity && s_Now.spatial)
        return {};

    const RefRead s_Hand = ReadEntityRefProperty(p_Item, "m_PosHandAttach");
    const RefRead s_Geom = ReadEntityRefProperty(p_Item, "m_rGeomentity");
    std::string s_Faults;
    ZEntityType** const s_Top = TopOf(s_Hand.entity, s_Geom.entity, p_Hero, &s_Faults);

    if (!s_Top)
        return fmt::format("its hand attach point {}{} and its geometry {}{} share no parent below 47{}",
                           EntityText(s_Hand.entity), s_Hand.why, EntityText(s_Geom.entity), s_Geom.why, s_Faults);

    const EmitterRead s_Found = FindEmitter(s_Top, &s_Faults);

    if (!s_Found.emitter)
        return fmt::format("no audio emitter {} under {}{}", IdText(kEmitterId), EntityText(s_Top), s_Faults);

    const std::optional<fr::SpatialTransform> s_Art = ReadSpatial(s_Found.art);

    if (!s_Art)
        return "the item art's transform was not read";

    const std::optional<fr::ModelBounds> s_Bounds = ModelIn(*s_Art, s_Geom.entity);
    const fr::SpatialTransform s_Pose = fr::BackPose(s_Bounds);
    std::string s_How;

    // Placed before the weapon points at it.
    if (!WriteSpatialTransform(s_Found.emitter, fr::WorldTransform(*s_Art, s_Pose), &s_How))
        return "the attach point was not placed: " + s_How;

    SetRefArgs s_Set {p_Item, SpatialType(), {s_Found.emitter, nullptr}, false};
    const DWORD s_Code = SafeSetBackAttach(&s_Set);

    if (ReadEngineBytes(p_Back.address, &s_Now, sizeof(s_Now)) || s_Now.entity != s_Set.ref.entity || !s_Now.spatial ||
        s_Now.spatial != s_Set.ref.spatial)
        return fmt::format("{} did not read back (SetProperty {})", kBackAttach,
                           s_Code     ? FaultText(s_Code)
                           : s_Set.ok ? "true"
                                      : "false");

    *p_Done = fmt::format("attach point set at ({:.3f}, {:.3f}, {:.3f}) in its art's axes, {}", s_Pose.at[0],
                          s_Pose.at[1], s_Pose.at[2],
                          s_Bounds ? fmt::format("its model z {:.3f} to {:.3f}", (*s_Bounds)[2], (*s_Bounds)[5])
                                   : std::string("the katana's place (no usable model bounds)"));
    return {};
}

} // namespace

void BackAttach::SetItems(const std::set<fr::Guid>& p_Ids) noexcept {
    Contained(kTag, "setting the weapons", [&] {
        m_On.store(false, std::memory_order_relaxed);
        m_Ids = p_Ids;
        m_On.store(!m_Ids.empty(), std::memory_order_relaxed);
    });
}

void BackAttach::OnOutputPin(const ZEntityRef& p_Entity, uint32_t p_PinId) noexcept {
    if (p_PinId != fr::kPinOnAttach && p_PinId != fr::kPinEquipped && p_PinId != fr::kPinWeaponPlayerEquipped)
        return;

    Contained(kTag, "output pin", [&] {
        ItemOut s_Item {};

        if (SafeItem(p_Entity.m_pObj, &s_Item) || !s_Item.item || !s_Item.hasId)
            return;

        Pickup s_Pickup {p_Entity.m_pObj, s_Item.item, {}};
        std::memcpy(&s_Pickup.id, s_Item.id, sizeof(s_Pickup.id));
        std::lock_guard s_Lock(m_QueueMutex);

        if (m_Queue.size() < kMaxQueue)
            m_Queue.push_back(s_Pickup);
    });
}

void BackAttach::Fail(const fr::Guid& p_Id, const std::string& p_Why) {
    if (m_Failed.insert(p_Id).second)
        LogTo(fr::LogTopic::Weapons,
              "back attach: {}: no attach point, it stands upright on 47's back: {}; tried again at each pickup",
              fr::FormatGuid(p_Id), p_Why);
}

void BackAttach::Tick() noexcept {
    if (!PinsOn())
        return;

    Contained(kTag, "tick", [&] {
        std::vector<Pickup> s_Queue;
        {
            std::lock_guard s_Lock(m_QueueMutex);
            s_Queue.swap(m_Queue);
        }

        if (s_Queue.empty())
            return;

        ZEntityType** const s_Hero = ReadHeroEntity();

        if (!s_Hero)
            return;

        // One pickup raises several pins, from the weapon and from entities above it. They are one weapon by its
        // ZHM5Item, handled once, through an entity that has the property.
        std::set<ZHM5Item*> s_Handled;
        std::map<ZHM5Item*, fr::Guid> s_Without;

        for (const Pickup& s_Pickup : s_Queue) {
            if (!m_Ids.contains(s_Pickup.id) || s_Handled.contains(s_Pickup.item))
                continue;

            // The entity may be gone, or another item's, since the pin.
            ItemOut s_Live {};

            if (SafeItem(s_Pickup.entity, &s_Live) || s_Live.item != s_Pickup.item || !s_Live.hasId ||
                std::memcmp(s_Live.id, &s_Pickup.id, sizeof(s_Live.id)) != 0 || s_Live.owner != s_Hero)
                continue;

            const PropertyLocation s_Back = LocateProperty(s_Pickup.entity, kBackAttach);

            if (s_Back.status == PropertyLocation::Status::Missing) {
                s_Without.emplace(s_Pickup.item, s_Pickup.id);
                continue;
            }

            s_Handled.insert(s_Pickup.item);
            std::string s_Done;

            if (const std::string s_Why = SetUp(s_Pickup.entity, s_Back, s_Hero, &s_Done); !s_Why.empty())
                Fail(s_Pickup.id, s_Why);
            else if (!s_Done.empty())
                LogTo(fr::LogTopic::Weapons, "back attach: {}: {}", fr::FormatGuid(s_Pickup.id), s_Done);
        }

        for (const auto& [s_Item, s_Id] : s_Without)
            if (!s_Handled.contains(s_Item))
                Fail(s_Id, fmt::format("no entity of it has {}", kBackAttach));
    });
}

void BackAttach::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        m_Failed.clear();
        std::lock_guard s_Lock(m_QueueMutex);
        m_Queue.clear();
    });
}
