#pragma once

// What the player owns and what 47 carries, for the pickup notice (pickup_notice), the NPC labels (npc_item_labels),
// the Arrange Meeting fix, putting gear away (put_gear_away) and the randomizer's own features.
//
// State: every CpdSet and gear slot event of a Freelancer scene is merged into fr::LoadoutState (PersistentItems: the
// gear wall; TransientItems: the Freelancer tools; InventoryItems: what 47 packs; OptinPayoutObjective), kept in
// the edition's mods/<mod name>-loadout.txt so a game restart between the safehouse and the mission keeps it. A mission
// load freezes it as the departure snapshot (a restart keeps the snapshot). The file's other lines (the random
// loadout's wall loans) come from SetStateSections.
//
// The hand-out (fr::HandoutList): in every Freelancer scene, evergreen_setup's "Inventory items" hands 47 the game's
// own saved InventoryItems (OnRepositoryId each, then OnDone). Once it finishes, the stored InventoryItems is made to
// match what it handed out (fr::OwnershipState::HealInventoryItems): the state file can go stale (the save changed
// while this mod was off, or with another edition's file), and the random loadout plans from it before the hand-out.
//
// The item ledger (fr::HeroItemLedger): 47's items by the game's item events in a mission, from the saved items the
// hand-out gives him (never the stored record), the items the mod gives him (LedgerExpect) and the game's
// ItemPickedUp, ItemRemovedFromInventory, ItemDropped and ItemThrown. A supplier's placement into an ICA Briefcase
// ("Purchased item actions".Item) is noted, not counted: that item's count may be short (fr::LedgerDoubts).
//
// The pickup judge (fr::PickupNoticeJudge): built at a mission's load from pro.repo and the CPD's owned lists, less the
// items the mod hands 47 itself (SetExcluded, Exclude). Each ItemPickedUp of a mission, and each item the supplier
// places into an ICA Briefcase ("Purchased item actions".Item), is judged; a notice's lines go to the pickup sink. The
// NPC labels ask it for each NPC's items (NpcLabelLines).
//
// Threads and locks: the event, pin and game threads all call in; every member below is guarded by m_Mutex. No stored
// callback (SetOwnEntity, SetExcluded, SetStateSections, SetLedgerHook, the pickup sink, the key sightings) is ever
// called with m_Mutex held: what it needs is copied, the lock released, the callback called, and the lock taken again.
// Those callbacks take RandomLoadout's m_Mutex or FreeItems' (the ledger hook; and the sinks' own locks), so a caller
// of SaveState, MarkCaseStale (it saves), LoadState, OnSceneLoad (it saves), BuildPickupJudge, NpcLabelLines, OnFrame,
// OnEvent or OnOutputPin must hold no lock that RandomLoadout or FreeItems code takes after its own. RandomLoadout
// and FreeItems may hold their mutex while they call the other methods (those locks come first): FreeItems' ledger
// hook takes FreeItems' lock and then calls the ledger methods here.

#include "Feature.h"
#include "../core/NpcItemLabels.h"
#include "HandoutList.h"
#include "HeroItemLedger.h"
#include "LoadoutState.h"
#include "OwnershipState.h"
#include "PickupNotice.h"
#include "Repository.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

class EventText;

class ItemOwnership final : public Feature {
public:
    explicit ItemOwnership(ProRepository& p_Repo) : m_Repo(p_Repo) {}

    // --- the state ---

    // Reads: f runs under ItemOwnership's mutex with the live state and the departure state (empty: none); copy out
    // what you keep. f must not call back into a caller that holds its own lock, nor take one.
    void ReadState(const std::function<void(const fr::LoadoutState& p_Live,
                                            const std::optional<fr::LoadoutState>& p_Departure)>& f) const;
    // A CPD value as the CpdSets merged so far left it (the live state), or empty when none carried it.
    std::optional<int32_t> LiveInt(std::string_view p_Key) const;
    // OptinPayoutObjective of the live state (the prestige shuffle's log, the Arrange Meeting fix, the timed objectives'
    // status).
    std::optional<int32_t> LiveOptinObjective() const;
    // The items the CPD says the player owns as the CpdSets merged so far left them (the live state):
    // PersistentItems (the gear wall), TransientItems (the Freelancer tools), InventoryItems (packed) and
    // AwardedItems, or empty when none was seen. For crate_items: no item listed here is offered by a crate.
    std::optional<std::vector<fr::Guid>> OwnedItemIds() const;
    // Whether this scene's load froze a new departure snapshot (OnSceneLoad; false outside a mission).
    bool DepartureFrozenThisLoad() const;

    // Init: reads the state file (the live and departure lines here; the rest goes to the load section).
    void LoadState() noexcept;
    // Writes the state file: the header, the live and departure lines, then the save section's text. Never call it
    // with m_Mutex held (it calls the save section). A file LoadState couldn't load is moved aside first
    // (fr::MoveUnreadAside); while that fails, nothing is saved.
    void SaveState(const char* p_Why);
    // The mod stops acting from here on (Freelancer Essentials pauses, or starts paused): the stored tool cases are
    // marked stale (fr::OwnershipState::MarkCaseStale) and the state file is saved, unless they were already or nothing
    // is stored.
    void MarkCaseStale(const char* p_Why) noexcept;
    // The same at a start with the mod off, in place of LoadState: on this edition's state file alone, whose other
    // lines are kept. No file, or one that can't be read whole, is left as it is.
    void MarkFileCaseStale() noexcept;
    // At init: the state file's other lines. p_Save gives them (each ending in '\n'); p_Load gets the whole file text
    // at LoadState.
    void SetStateSections(std::function<std::string()> p_Save, std::function<void(std::string_view)> p_Load);

    // --- the item ledger ---

    size_t LedgerOwn(const fr::Guid& p_Id) const;
    size_t LedgerGiven(const fr::Guid& p_Id) const;
    // Given items whose ItemPickedUp has not come (yet).
    size_t LedgerGivenPending(const fr::Guid& p_Id) const;
    // Why 47's own copies of p_Id may be more than LedgerOwn says (fr::HeroItemLedger::Doubts).
    fr::LedgerDoubts LedgerDoubts(const fr::Guid& p_Id) const;
    // Where 47's own copies of p_Id came from (the grants' log).
    fr::OwnSources LedgerSources(const fr::Guid& p_Id) const;
    // Every id 47 carries now (fr::HeroItemLedger::Carried).
    std::vector<fr::Guid> LedgerCarried() const;
    // Every id of his own that reached 47 this mission, whether or not he still has it (fr::HeroItemLedger::Touched).
    std::vector<fr::Guid> LedgerTouched() const;
    // 47's items with an id p_IsKind accepts (run under m_Mutex: it must take no lock).
    fr::LockpickCarry LedgerCarry(const std::function<bool(const fr::Guid&)>& p_IsKind) const;
    // Around a CreateItem of the mod's in 47's inventory (Retract: it faulted). p_Push: whether the game may push the
    // item onto "Inventory items" (Blocked for the ids FreeItems' save guard keeps off it).
    void LedgerExpect(const fr::Guid& p_Id, bool p_Given = false, fr::ListPush p_Push = fr::ListPush::Possible);
    void LedgerRetract(const fr::Guid& p_Id, bool p_Given = false, fr::ListPush p_Push = fr::ListPush::Possible);
    // Each item event of a mission: called (without m_Mutex) with p_Apply, which applies the event to the ledger under
    // m_Mutex; the hook calls it exactly once (if it does not, the event is applied after the hook returns). Without a
    // hook the event is applied at once. One slot: FreeItems holds it.
    using LedgerHook = std::function<void(fr::HeroItemEvent, uint32_t p_EventIndex, const fr::Guid&, double p_At,
                                          std::string_view p_Json, const std::function<void()>& p_Apply)>;
    void SetLedgerHook(LedgerHook p_Hook);

    // --- pro.repo ---

    // What putting gear away (GearReturn.h) asks of pro.repo about one item.
    struct GearItemFacts {
        std::string name;      // Title, else CommonName
        bool storable = false; // fr::PickupItemKeepable
        bool tool = false;     // fr::IsFreelancerTool
    };
    // The facts of each of p_Ids that pro.repo knows, from one scan (the pickup judge isn't needed: it is only built
    // for the notice and the labels). False, with p_Why, when pro.repo isn't ready or the scan faults. Takes no lock.
    bool GearFactsOf(std::span<const fr::Guid> p_Ids, std::map<fr::Guid, GearItemFacts>& p_Out, std::string& p_Why);

    // --- the pickup judge and the NPC labels ---

    // pickup_notice, at config load: each ItemPickedUp of a Freelancer mission is judged (fr::PickupNoticeJudge,
    // against the CPD's owned lists and the mod's own deliveries) and a notice's lines go to the sink.
    void ConfigurePickupNotice(bool p_On);
    // At init. Called on the event or game thread with the item's id, the notice's lines and the item for the log.
    using PickupSink = std::function<void(fr::Guid p_Id, fr::PickupNoticeLines p_Lines, std::string p_What)>;
    void SetPickupSink(PickupSink p_Sink);

    // npc_item_labels, at config load: this mission's pickup judge is built for the labels too (with pickup_notice
    // off, no notice is posted).
    void ConfigureNpcLabels(bool p_On);
    // npc_item_labels, game thread: one NPC's items judged against this mission's judge, the CPD's owned lists and
    // what 47 carries (the item ledger, read and folded once per walk: when p_NewWalk); nullopt unless a Freelancer
    // mission's judge is ready. The labels name each item as the game does (its pro.repo Name_LOC through the game's
    // text lookup, UiText.h: a found name kept for the session, a miss tried once per mission), else by pro.repo's
    // name. p_All (probe_npc_item_labels_all): owned and carried items and every key are named too.
    std::optional<fr::NpcLabelReply> NpcLabelLines(std::span<const fr::Guid> p_Items, bool p_Keys, bool p_All,
                                                   bool p_NewWalk);
    // pro.repo's name of an item (the judge's), for the labels' log; empty when unknown.
    std::string NpcItemName(const fr::Guid& p_Id);
    // At init: the NPCs the labels saw carrying a key this mission, for the "47 picked up key" line.
    using KeySightings = std::function<std::string(const fr::Guid& p_Id)>;
    void SetNpcKeySightings(KeySightings p_Sightings);

    // At init: the mod's own items this mission, pulled at each judge build (without it, none). Called without
    // m_Mutex.
    using Excluded = std::function<void(std::set<fr::Guid>& p_Ids)>;
    void SetExcluded(Excluded p_Excluded);
    // An item the mod hands 47 itself, known after the judge was built (the random loadout's plan).
    void Exclude(const fr::Guid& p_Id);
    // At init: true for an item entity of the mod's own deliveries (its supplier briefcase pin is not the supplier's
    // sale). Without it, none. Called without m_Mutex.
    using OwnEntity = std::function<bool(ZEntityType** p_Entity)>;
    void SetOwnEntity(OwnEntity p_Own);

    // --- the scene ---

    // Game thread, a scene loads (LoadScene, or a restart's eLoading_AssetsLoaded), before the random loadout's: the
    // scene's state is cleared; in a mission the departure snapshot is frozen (or kept).
    void OnSceneLoad(const SceneLoad& p_Load) noexcept override;
    // Game thread, after the random loadout's scene load: this mission's pickup judge (when either feature is on;
    // else built at the first need once one is switched on).
    void BuildPickupJudge(const char* p_When) noexcept;
    // Game thread, from the SetLoadingStage detour: finds "Inventory items" in a Freelancer scene and "Purchased item
    // actions" in a mission.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;
    // Game thread, at a scene clear.
    void OnSceneClear(const SceneClear&) noexcept override;
    // Frame update (game thread): the ledger's clock; a healed state saved; the supplier's briefcase items placed since
    // the last, judged.
    void OnFrame(double p_GameSeconds) noexcept override;

    // From the OnEventSent detour: CpdSet, GearSlotsTotal, GearSlotsUsed and the item events.
    void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) noexcept override;

    // SignalOutputPin detour (hot: one relaxed load, null until "Purchased item actions" is found in a mission).
    bool OutputPinsOn() const override { return m_Purchased.load(std::memory_order_relaxed) != nullptr; }
    // "Purchased item actions".Item with an item none of the mod's deliveries made: the supplier's sale of a large
    // item, about to be placed into the ICA Briefcase 47 gets (its own ItemPickedUp comes only when he takes it out).
    // Noted in the ledger; judged for the notice with pickup_notice on.
    bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept override;

    // --- the hand-out ---

    // SignalOutputPin detour (hot: one relaxed load while "Inventory items" is watched): its OnRepositoryId, OnDone
    // and NoValue until the hand-out ends.
    bool HandoutPinsOn() const { return m_HandoutWatch.load(std::memory_order_relaxed) != nullptr; }
    void OnHandoutPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept;
    // This scene's hand-out: the list found, finished, copies handed out (all) and the saved ones among them.
    struct HandoutProgress {
        bool found = false;
        bool done = false;
        size_t handedOut = 0;
        size_t saved = 0;
    };
    HandoutProgress Handout() const;
    // This scene's hand-out was seen whole and the stored InventoryItems compared with it (and healed if need be).
    bool HandoutChecked() const;
    // The random loadout is about to take p_Id off "Inventory items" itself (RemoveRepositoryId): the heal keeps its
    // stored copies, though the list does not hand them out.
    void HandoutModRemoved(const fr::Guid& p_Id);
    // "Inventory items" this scene (null until found).
    ZEntityType** HandoutListEntity() const;

private:
    std::filesystem::path StatePath() const;
    // The state file's text; empty (and logged) when it can't be read whole.
    static std::optional<std::string> ReadStateFile(const std::filesystem::path& p_Path);
    // m_FileMutex held, before a save: a file LoadState couldn't load is moved aside. False when it couldn't be: it is
    // still there and must not be replaced.
    bool KeepUnreadFile(const std::filesystem::path& p_Path, const char* p_Why);
    // m_FileMutex held: the state file replaced by p_Text, through a temporary file.
    static void WriteStateFile(const std::filesystem::path& p_Path, const std::string& p_Text, const char* p_Why);
    bool RepoScan(std::vector<RepoLoadoutEntry>& p_Entries, std::string& p_Why);
    void EventSent(uint32_t p_EventIndex, const EventText& p_Event);
    // m_Mutex not held: applied only while the scene is still p_SceneGen's (read with the caller's mission check).
    void LedgerEvent(fr::HeroItemEvent p_Event, uint32_t p_EventIndex, const std::string& p_Json, uint64_t p_SceneGen);
    // m_Mutex not held: a judge from pro.repo and the CPD, less the excluded items, for the scene of p_SceneGen (read
    // with the caller's mission check; dropped when the scene changed meanwhile).
    void BuildJudge(const char* p_When, uint64_t p_SceneGen);
    // m_Mutex not held, game thread: the judge of a mission loaded with both features off, once either is on.
    void PickupLateBuild();
    void JudgePickup(uint32_t p_EventIndex, const std::string& p_Json);
    void NpcLabelKeyPickup(uint32_t p_EventIndex, const std::string& p_Json);
    void PickupBriefcasePin(const fr::Guid& p_Id, ZEntityType** p_Entity); // m_Mutex held
    void PickupBriefcaseTick();
    void HandoutFindList(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage);
    void HandoutEnded();      // m_Mutex held
    void HandoutUnfinished(); // m_Mutex held: the scene goes; logged when the list was found but sent no OnDone
    void ResolveGameNames(std::span<const fr::Guid> p_Items); // m_Mutex held

    ProRepository& m_Repo;

    // Guards everything below (events, pins and the game thread). Recursive: ReadState's f and LedgerCarry's
    // p_IsKind may read through these methods again.
    mutable std::recursive_mutex m_Mutex;

    // The callbacks (copied under m_Mutex, called without it).
    std::function<std::string()> m_SaveSection;
    std::function<void(std::string_view)> m_LoadSection;
    LedgerHook m_LedgerHook;
    Excluded m_Excluded;
    OwnEntity m_OwnEntity;
    PickupSink m_PickupSink;
    KeySightings m_KeySightings;

    // The merged CPD (live), the snapshot frozen at the last departure and the safehouse's change since it.
    fr::OwnershipState m_State;
    bool m_FrozenThisLoad = false;

    // The state file's writes: each save's number, taken with its text; a save older than the last written is
    // dropped (the threads' saves may finish out of order once the save section is read without m_Mutex).
    uint64_t m_SaveSeq = 0;
    std::mutex m_FileMutex; // the file's writes and the two below (no callback is called under it)
    uint64_t m_WrittenSeq = 0;
    bool m_FileUnread = false; // the state file is there but LoadState couldn't load it: KeepUnreadFile

    // This scene.
    uint64_t m_SceneGen = 0;                // bumped at each scene load and clear: a judge built across one is dropped
    std::atomic<bool> m_Freelancer {false}; // also read by the event hook without m_Mutex
    bool m_Mission = false;
    bool m_Safehouse = false;
    bool m_EmptyPlacementLogged = false;              // a supplier placement without an item, logged once per scene
    bool m_PurchasedSearched = false;                 // the evergreen_setup walk for it succeeded this scene
    std::atomic<ZEntityType**> m_Purchased {nullptr}; // "Purchased item actions" (read by the pin hook)

    // 47's items by the game's item events (the world inventory scan sees none; see HeroItemLedger.h).
    fr::HeroItemLedger m_Ledger;

    // The hand-out.
    fr::HandoutList m_Handout;
    ZEntityType** m_HandoutEntity = nullptr;             // "Inventory items" this scene
    std::atomic<ZEntityType**> m_HandoutWatch {nullptr}; // the same, until its hand-out ends (read by the pin hook)
    std::atomic<const void*> m_RepoIdType {nullptr};     // ZRepositoryID's STypeID
    std::vector<fr::Guid> m_HandoutModRemoved;           // ids the random loadout took off the list this scene
    bool m_HandoutChecked = false;                       // HandoutChecked
    bool m_HandoutFoundLate = false;                     // found at or after the stage its hand-out begins
    bool m_InventoryCpdThisScene = false;                // a CpdSet carried InventoryItems this scene
    const char* m_SavePending = nullptr;                 // a heal to save at the next OnFrame (why)

    // pickup_notice.
    std::atomic<bool> m_PickupOn {false}; // also read by the pin hook without m_Mutex
    bool m_PickupReady = false; // this mission's judge has its items (kept when both features are switched off)
    // Neither feature was on at this mission's load, so its judge was not built: built at the first need once one is
    // switched on mid-mission (PickupLateBuild), tried once.
    bool m_PickupLate = false;
    fr::PickupNoticeJudge m_Pickup;
    std::set<fr::Guid> m_ExcludedIds; // this scene's Exclude calls (kept across a judge build)
    // The supplier's briefcase deliveries this mission (noticed at the placing, so the take-out shows none), and the
    // purchased items placed since the last OnFrame, not yet judged.
    fr::PickupBriefcaseMarks m_PickupBriefcase;
    std::vector<fr::Guid> m_PickupBriefcasePending;

    // npc_item_labels.
    bool m_LabelsOn = false;
    std::optional<fr::PickupCarried> m_LabelCarried; // what 47 carried at the labels' latest walk, folded
    // The game's names of the items NPCs carried (ResolveGameNames), for the session: the text, or empty when pro.repo
    // has no Name_LOC (the label keeps pro.repo's name).
    std::map<fr::Guid, std::string> m_GameNames;
    // The items whose lookup found nothing or faulted in this mission (cleared at each judge build, so each is tried
    // once per mission).
    std::set<fr::Guid> m_GameNameTried;
    bool m_GameNameWaitLogged = false;        // "no Globals::UIText yet" logged
    bool m_GameNameUnavailableLogged = false; // "the UI text lookup is unavailable" logged (once a session)
};
