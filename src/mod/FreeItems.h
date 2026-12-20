#pragma once

// Free items (grant_coin, grant_fish, grant_lethal_poison, grant_makeshift_explosive; core/ItemGrants.h) and the
// lockpick grant's giving (lockpick_grant, lockpick_nails; core/LockpickGrant.h), in both editions.
//
// Once a Freelancer mission plays, the packed items are in ("Inventory items" OnDone) and the edition's random
// loadout has created its items (fr::DecideGrantStart; Freelancer Essentials has none), 47's items are counted by
// the item ledger (fr::HeroItemLedger: the packed items, the mod's CreateItems and the game's item events). Each asked
// item he carries none of (by kind), and the lockpick give when he carries no lockpick-like item, is created in his
// inventory with CreateItem (HeroInventory.h; no gear slot). The item grants' ids, and the lockpick give's when it
// guards the save (the Randomizer's slow lockpick; never the nails), are kept out of "Inventory items": the
// SignalInputPin hook blocks their pushes and removes, from just before the first CreateItem to the scene's end, but
// for this mod's own signals (OwnListSignal). Each mission CpdSet is checked for them (log only). The item grants'
// items need no exit removal: none of them has a rarity, and the game drops every such item before the safehouse.
// The Randomizer's exit rounds for its slow lockpick stay in RandomLoadout (GuardedLockpickGiven).
//
// Logged under log_loadout as "loadout item grant..." and "loadout lockpick grant..." lines.
//
// Threads and locks: the event, pin and game threads all call in; m_Mutex guards everything below. This lock comes
// before RandomLoadout's. The two nest in one place only: CreateItem runs under m_Mutex on the game thread, and the
// Randomizer's CreateItem detour takes RandomLoadout's m_Mutex inside it. No other thread ever holds both.
// RandomLoadout reads GuardedLockpickGiven and Lockpicks only before it takes its own lock, never while holding it.
// The edition's inputs (SetLoadoutPending, SetPackedCreateType) are called under m_Mutex and must take no lock (the
// Randomizer's read atomics). The ledger hook takes m_Mutex and then calls ItemOwnership, whose lock comes after this
// one.

#include "ItemGrants.h"
#include "ItemOwnership.h"
#include "LockpickGrant.h"
#include "Repository.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZScene.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

class EventText;

class FreeItems {
public:
    // Takes p_Ownership's ledger hook (its one slot); the destructor gives it back.
    FreeItems(ProRepository& p_Repo, ItemOwnership& p_Ownership);
    ~FreeItems();
    FreeItems(const FreeItems&) = delete;
    FreeItems& operator=(const FreeItems&) = delete;

    // At config load: which items are asked (by fr::GrantItemIndex), and what 47 gets when he carries no lockpick
    // (empty: nothing). Used from the next scene load.
    void ConfigureItems(const std::array<bool, fr::kGrantItemCount>& p_On);
    void SetLockpickGive(std::optional<fr::LockpickGive> p_Give);

    // The edition's random loadout, at init (before any detour; null: none): whether it is still before its
    // CreateItems (the grants wait for it), and the create type the game used for a packed item this mission (empty:
    // unknown; contract is used). Called under m_Mutex: they must take no lock.
    void SetLoadoutPending(std::function<bool()> p_Pending);
    void SetPackedCreateType(std::function<std::optional<int32_t>()> p_Type);

    // Whether the SignalInputPin detour is needed: an item grant is on, or the lockpick give guards the save.
    bool WantsInputPin() const;

    // Game thread: a scene loads (LoadScene, or a restart's eLoading_AssetsLoaded), after ItemOwnership::OnSceneLoad
    // and before its BuildPickupJudge: the censuses, and the given ids kept out of the pickup judge.
    void OnSceneLoad(const std::string& p_Scene, const std::string& p_Type, const char* p_When) noexcept;
    // Game thread, from the SetLoadingStage detour: "Inventory items" found; the grants armed at eLoading_ScenePlaying.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept;
    // Game thread, at a scene clear (and when Freelancer Essentials pauses): the summaries, then everything forgotten.
    void OnSceneClear() noexcept;
    // From the OnEventSent detour: a mission CpdSet's save checks.
    void OnEventSent(uint32_t p_EventIndex, const EventText& p_Event) noexcept;
    // Frame update (game thread): the grants' timing, giving and confirmation.
    void Tick(double p_GameSeconds) noexcept;

    // SignalOutputPin detour (hot: one relaxed load until "Inventory items" is found): its OnDone or NoValue (the
    // packed items are in).
    bool OutputPinsOn() const { return m_ListWatch.load(std::memory_order_relaxed) != nullptr; }
    void OnOutputPin(const ZEntityRef& p_Entity, uint32_t p_PinId) noexcept;

    // SignalInputPin detour (hot: one relaxed load while nothing is given). True: block this signal (a push or remove
    // of a guarded id on "Inventory items").
    bool InputPinsOn() const { return m_GuardOn.load(std::memory_order_relaxed); }
    bool OnInputPin(const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept;

    // The Randomizer's exit rounds: the lockpick give's id when it guards the save and was created this scene.
    std::optional<fr::Guid> GuardedLockpickGiven() const;

    // The Randomizer's pick timing (DoorLockShuffle): 47's lockpick-like items by the item ledger (his own and the
    // given ones), and the pro.repo ids that count as lockpicks this scene (with fr::IsLockpickId's).
    struct LockpickView {
        fr::LockpickCarry carry;
        std::set<fr::Guid> ids;
        std::optional<fr::Guid> given; // the given lockpick's id, once created this scene (not his own)
    };
    LockpickView Lockpicks() const;

private:
    // The lockpick grant, this scene.
    struct LockpickJob {
        enum class Step : uint8_t { Idle, Wait, Give, Confirm, Done };
        Step step = Step::Idle;
        double timer = 0;
        double scanTimer = 0;
        int32_t created = 0; // CreateItem calls that did not fault
        size_t pushesBlocked = 0;
        size_t removesBlocked = 0;
        size_t unread = 0; // pins of "Inventory items" whose payload could not be read
        std::string outcome;
    };

    // One item grant, this scene.
    struct ItemJob {
        fr::Guid id;              // fr::GrantItemId
        int32_t created = 0;      // CreateItem calls that did not fault
        bool confirmDone = false; // its confirmation was logged
        size_t pushesBlocked = 0;
        size_t removesBlocked = 0;
        std::string outcome;
    };

    // The item grants, this scene: one timing for all of them.
    struct ItemJobs {
        enum class Step : uint8_t { Idle, Wait, Give, Confirm, Done };
        Step step = Step::Idle;
        double timer = 0;
        double scanTimer = 0;
        std::array<ItemJob, fr::kGrantItemCount> items {};
    };

    void SceneLoad(const std::string& p_Scene, const std::string& p_Type, const char* p_When);
    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context);
    void EventSent(uint32_t p_EventIndex, const EventText& p_Event);
    void FindList(ZEntitySceneContext* p_Context, const char* p_Stage);
    void Forget();
    bool AnyItem() const;
    bool AnyGrant() const;
    void ResetItems();
    bool GrantScan(std::vector<RepoLoadoutEntry>& p_Entries, std::string& p_Why);
    std::string OwnedText(const fr::Guid& p_Id) const;
    std::string NameOf(const fr::Guid& p_Id) const;
    bool IsLockpickLike(const fr::Guid& p_Id) const;
    fr::LockpickCarry LedgerCarry() const;
    bool IsGrantKind(fr::GrantItem p_Item, const fr::Guid& p_Id) const;
    fr::LockpickCarry KindCarry(fr::GrantItem p_Item) const;
    void LockpickCensus(const char* p_When, const std::vector<RepoLoadoutEntry>* p_Entries, const std::string& p_Why);
    void ItemCensus(const char* p_When, const std::vector<RepoLoadoutEntry>* p_Entries, const std::string& p_Why);
    // fr::DecideGrantStart for a waiting grant ("loadout lockpick grant" or "loadout item grant"); logs a timeout.
    bool StartReady(double p_Timer, const char* p_What) const;
    fr::LoadoutItemTypeChoice CreateType() const;
    void LockpickTick(double p_Seconds);
    void LockpickGive();
    void LockpickConfirm(bool p_Final);
    void LockpickSaveCheck(uint32_t p_EventIndex, const std::string& p_Json);
    void ItemTick(double p_Seconds);
    void ItemGive();
    void ItemConfirm(bool p_Final);
    void ItemSaveCheck(uint32_t p_EventIndex, const std::string& p_Json);
    // ItemOwnership's ledger hook: the lockpick and item grant lines around the event's p_Apply.
    void LedgerEvent(fr::HeroItemEvent p_Event, uint32_t p_EventIndex, const fr::Guid& p_Id, double p_At,
                     std::string_view p_Json, const std::function<void()>& p_Apply);

    ProRepository& m_Repo;
    ItemOwnership& m_Ownership;

    // Guards everything below (events, pins and the game thread). Recursive: the ledger hook may run inside a
    // CreateItem this class makes.
    mutable std::recursive_mutex m_Mutex;

    // Config.
    std::array<bool, fr::kGrantItemCount> m_ItemOn {};
    std::optional<fr::LockpickGive> m_LockpickGive;
    std::function<bool()> m_LoadoutPending;
    std::function<std::optional<int32_t>()> m_PackedCreateType;

    // This scene.
    bool m_Mission = false;
    std::optional<fr::LockpickGive> m_Give;           // the lockpick give this scene (m_LockpickGive at the scene load)
    std::array<bool, fr::kGrantItemCount> m_Items {}; // the asked items this scene (m_ItemOn at the scene load)
    std::map<fr::Guid, std::string> m_Names;          // pro.repo names (the censuses' scan)
    std::set<fr::Guid> m_LockpickIds;                 // lockpick-like pro.repo items (the census), with the given id
    std::map<fr::Guid, std::string> m_LockpickNames;
    std::map<fr::Guid, fr::GrantItem> m_GrantKinds; // pro.repo items of the asked kinds (the item census)
    std::map<fr::Guid, std::string> m_GrantKindNames;
    bool m_ListFound = false;
    bool m_ListDone = false; // "Inventory items" OnDone or NoValue: the packed items are in
    ZEntityType** m_Hero = nullptr;
    void* m_HeroInventory = nullptr;
    LockpickJob m_Pick;
    ItemJobs m_Jobs;
    std::set<fr::Guid> m_GuardedIds; // given ids "Inventory items" takes no push or remove of
    uint32_t m_LedgerLines = 0;      // the item ledger's lines this scene

    // Read by the hooks without m_Mutex.
    std::atomic<bool> m_Armed {false};                // a grant waits or runs: Tick works
    std::atomic<bool> m_GuardOn {false};              // given items exist: the "Inventory items" pins are watched
    std::atomic<ZEntityType**> m_List {nullptr};      // "Inventory items" this scene
    std::atomic<ZEntityType**> m_ListWatch {nullptr}; // the same, until its OnDone
    std::atomic<const void*> m_RepoIdType {nullptr};  // ZRepositoryID's STypeID
};
