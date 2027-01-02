#pragma once

// The supplier walk: what supplier_steer, supplier_steer_gear and
// supplier_force_pick (StockSteer.h) steer. Freelancer missions only. It is
// SupplierSites' extension (SupplierWalkExtension.h), registered by RandomizerMod: that
// walk, and the supplier's scene life, run there.
// - At eLoading_SceneStarted the walk of the loaded bricks hands over each
//   entity; this keeps the option helpers (TBLU fr::kCrateOptionTblu) and the
//   random selectors (fr::IsStockSelectorClass). With the steering off, the
//   options are not set up.
// - Each option is read a few levels deep: its choice's m_Weight and
//   m_Condition, its weight math's m_fA / m_fB, its repository id (named from
//   pro.repo: title, category, rarity, entitlement) and the m_bValue of its
//   flag members (the owned and entitled flags).
// - Each selector's m_Choices are mapped to options, and its m_Seed read.
// - All of it goes to the steering (StockSteer::Prepare). From scene playing
//   on, it passes on the play time, SupplierVisited and every entity
//   activated under an option (its offer).
// Lines start with "supplier walk". Every engine read is guarded; SupplierSites'
// entry points and OnActivateEntity catch whatever their body throws.

#include "Guid.h"
#include "LootMerces.h"
#include "SupplierWalkExtension.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstdint>
#include <map>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class ProRepository;
class StockSteer;

class SupplierWalk : public SupplierWalkExtension {
public:
    explicit SupplierWalk(ProRepository& p_Repo) : m_Repo(p_Repo) {}

    // At config load: the steering fed from the walk (or none).
    void SetSteer(StockSteer* p_Steer) { m_Steer = p_Steer; }

    // SupplierWalkExtension: the walk runs for it while the steering or the force pick is on.
    bool WantsWalk() const override;
    void Walking() override;
    void Visit(const VisitedEntity& p_Entity, uint64_t p_Rid, std::string_view p_Class) override;
    std::string Walked(std::string_view p_Scene, size_t& p_Faults) override;
    void Playing() override;
    void Tick(double p_Play) override;
    void OnSupplierVisited() override;
    void OnSceneClear() override;

    // Any thread, from the ZEntityManager_ActivateEntity detour (a step in
    // RandomizerMod's list): an entity activated under an option during play
    // is that option's offer.
    bool OffersOn() const { return m_OffersOn.load(std::memory_order_relaxed); }

    void OnActivateEntity(const ZEntityRef* p_Entity) noexcept;

private:
    // One entity whose properties were read.
    struct Entry {
        ZEntityType** entity;
        uint64_t id;
    };

    // One raw property value as read at the walk.
    struct Slot {
        size_t entry;
        std::string name;
        uintptr_t address;
        fr::PropKind kind;
        uint8_t bytes[16];
    };

    struct ItemInfo {
        std::string title;
        std::string commonName;
        std::string icon;
        double rarity = 0.0;
        bool hasRarity = false;
        std::string entitlement; // Evergreen_UnlockEntitlement (DLC / location; empty: base game)
    };

    // An option helper found by the walk, and the entity holding it (its
    // wrapper: what a selector's m_Choices points at).
    struct RawOption {
        ZEntityType** entity;
        ZEntityBlueprintFactoryBase* factory;
        ZEntityType** holder;
    };

    struct Option {
        ZEntityType** entity = nullptr;
        ZEntityBlueprintFactoryBase* factory = nullptr;
        ZEntityType** holder = nullptr;
        uint64_t id = 0;
        fr::Guid repo {};
        ZEntityType** choice = nullptr; // its ZRandomSelectorChoice
        size_t weightSlot = SIZE_MAX;
        size_t conditionSlot = SIZE_MAX;  // the choice's m_Condition entity's m_bValue
        std::vector<size_t> boolSlots {}; // the bool members (owned / entitled flags among them)
        std::vector<size_t> mathSlots {}; // the weight math's m_fA and m_fB
        std::string name {};              // its item's title
        bool firearm = false;
    };

    struct Selector {
        ZEntityType** entity;
        std::string label;
        std::vector<int> options;  // per choice: the option, or -1
        uint64_t seedId = 0;       // its m_Seed entity's id (0: none read)
        uintptr_t seedAddress = 0; // that entity's m_nValue (int32), 0 when not found
    };

    void Forget();
    void LoadItems();
    void SetUpOptions(const std::vector<RawOption>& p_Raw, const std::vector<ZEntityType**>& p_Selectors);
    void ReadOption(size_t p_Option);
    void MapSelectors(const std::vector<ZEntityType**>& p_Selectors);
    void BuildLookup();
    int LookupOption(ZEntityType** p_Element) const;
    bool ReadChoices(ZEntityType** p_Selector, std::vector<int>& p_Options) const;
    void HandOver(std::string_view p_Scene);
    size_t AddEntry(ZEntityType** p_Entity, std::string* p_Class = nullptr);
    void ReadSlots(size_t p_Entry);
    const fr::PropKind& KindOf(const void* p_TypeId);

    ProRepository& m_Repo;
    StockSteer* m_Steer = nullptr;

    // Game thread, per load.
    std::vector<RawOption> m_RawOptions;       // collected by Visit, set up by Walked
    std::vector<ZEntityType**> m_RawSelectors; // the same
    size_t m_Faults = 0;
    std::vector<Entry> m_Entries;
    std::vector<Slot> m_Slots;
    std::vector<Option> m_Options;
    std::vector<Selector> m_Selectors;
    std::unordered_map<const void*, size_t> m_LookupByHolder; // option lookup for m_Choices elements
    std::unordered_map<const void*, size_t> m_LookupByChoice;
    std::unordered_map<const void*, size_t> m_LookupByRoot;

    // Game thread, session.
    std::unordered_map<const void*, fr::PropKind> m_Kinds; // property STypeID* -> kind
    std::map<fr::Guid, ItemInfo> m_Items;                  // pro.repo items
    bool m_ItemsReady = false;

    // Any thread.
    std::atomic<bool> m_OffersOn {false};
    mutable std::shared_mutex m_OfferMutex;
    std::unordered_map<const void*, uint32_t> m_OptionRoots; // option entity -> option index (under m_OfferMutex)
};
