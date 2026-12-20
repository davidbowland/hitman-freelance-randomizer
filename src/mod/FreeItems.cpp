// Free items and the lockpick grant's giving (see FreeItems.h). Engine reads and pin signals go through guarded steps
// (Guard.h, HeroInventory.h, InventoryList.h).

#include "FreeItems.h"

#include "EngineText.h" // FaultText
#include "EntityWalk.h" // FindSetupBrickEntities
#include "EventName.h"
#include "EventText.h"
#include "HeroInventory.h"
#include "InventoryList.h"
#include "JsonScan.h" // fr::JsonStringField
#include "LoadoutState.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "PinIds.h"
#include "Scene.h"

#include <Globals.h>

#include <Glacier/ZString.h>
#include <Glacier/ZTypeRegistry.h>

#include <algorithm>

namespace {

constexpr std::string_view kTag = "free items";

const char* StageName(ESceneLoadingStage p_Stage) {
    switch (p_Stage) {
        case ESceneLoadingStage::eLoading_SceneAllocated: return "eLoading_SceneAllocated";
        case ESceneLoadingStage::eLoading_SceneStarted: return "eLoading_SceneStarted";
        case ESceneLoadingStage::eLoading_SceneActivated: return "eLoading_SceneActivated";
        case ESceneLoadingStage::eLoading_ScenePlaying: return "eLoading_ScenePlaying";
        default: return nullptr;
    }
}

} // namespace

FreeItems::FreeItems(ProRepository& p_Repo, ItemOwnership& p_Ownership) : m_Repo(p_Repo), m_Ownership(p_Ownership) {
    ResetItems();
    m_Ownership.SetLedgerHook([this](fr::HeroItemEvent p_Event, uint32_t p_EventIndex, const fr::Guid& p_Id,
                                     double p_At, std::string_view p_Json, const std::function<void()>& p_Apply) {
        LedgerEvent(p_Event, p_EventIndex, p_Id, p_At, p_Json, p_Apply);
    });
}

FreeItems::~FreeItems() {
    // No thread still holds a copy: ~FreelancerMod removes the detours and joins its threads before its members go.
    m_Ownership.SetLedgerHook(nullptr);
}

// --- config ----------------------------------------------------------------------------------

void FreeItems::ConfigureItems(const std::array<bool, fr::kGrantItemCount>& p_On) {
    std::lock_guard s_Lock(m_Mutex);
    m_ItemOn = p_On;
}

void FreeItems::SetLockpickGive(std::optional<fr::LockpickGive> p_Give) {
    std::lock_guard s_Lock(m_Mutex);
    m_LockpickGive = p_Give;
}

void FreeItems::SetLoadoutPending(std::function<bool()> p_Pending) {
    std::lock_guard s_Lock(m_Mutex);
    m_LoadoutPending = std::move(p_Pending);
}

void FreeItems::SetPackedCreateType(std::function<std::optional<int32_t>()> p_Type) {
    std::lock_guard s_Lock(m_Mutex);
    m_PackedCreateType = std::move(p_Type);
}

bool FreeItems::WantsInputPin() const {
    std::lock_guard s_Lock(m_Mutex);
    return std::any_of(m_ItemOn.begin(), m_ItemOn.end(), [](bool p_On) { return p_On; }) ||
           (m_LockpickGive && m_LockpickGive->guardSave);
}

bool FreeItems::AnyItem() const {
    return std::any_of(m_Items.begin(), m_Items.end(), [](bool p_On) { return p_On; });
}

bool FreeItems::AnyGrant() const {
    return AnyItem() || m_Give.has_value();
}

void FreeItems::ResetItems() {
    m_Jobs = ItemJobs {};

    for (const fr::GrantItem s_Item : fr::kGrantItems)
        m_Jobs.items[fr::GrantItemIndex(s_Item)].id = fr::GrantItemId(s_Item);
}

// --- scene lifecycle -------------------------------------------------------------------------

void FreeItems::OnSceneLoad(const std::string& p_Scene, const std::string& p_Type, const char* p_When) noexcept {
    Contained(kTag, "scene load", [&] { SceneLoad(p_Scene, p_Type, p_When); });
}

void FreeItems::SceneLoad(const std::string& p_Scene, const std::string& p_Type, const char* p_When) {
    std::lock_guard s_Lock(m_Mutex);
    Forget();
    m_Mission = fr::IsFreelancerMission(p_Type, p_Scene);
    m_Give = m_LockpickGive;
    m_Items = m_ItemOn;

    if (!m_Mission || !AnyGrant())
        return;

    if (!m_RepoIdType.load(std::memory_order_relaxed) && Globals::TypeRegistry && *Globals::TypeRegistry)
        m_RepoIdType.store((*Globals::TypeRegistry)->GetTypeID(ZString("ZRepositoryID")), std::memory_order_release);

    // One pro.repo scan for both censuses.
    std::vector<RepoLoadoutEntry> s_Entries;
    std::string s_Why;
    const bool s_Scanned = GrantScan(s_Entries, s_Why);

    if (s_Scanned) {
        for (const RepoLoadoutEntry& s_Entry : s_Entries)
            m_Names.emplace(s_Entry.guid, s_Entry.title);
    }

    if (m_Give)
        LockpickCensus(p_When, s_Scanned ? &s_Entries : nullptr, s_Why);
    if (AnyItem())
        ItemCensus(p_When, s_Scanned ? &s_Entries : nullptr, s_Why);

    // The item ledger: the packed items reach 47 at the start (ItemOwnership::OnSceneLoad expects them).
    if (m_Give) {
        std::optional<fr::LoadoutState> s_Departure;
        m_Ownership.ReadState([&](const fr::LoadoutState&, const std::optional<fr::LoadoutState>& p_Departure) {
            s_Departure = p_Departure;
        });

        if (const auto* s_Packed = s_Departure ? s_Departure->List("InventoryItems") : nullptr) {
            std::string s_Picks;
            for (const fr::Guid& s_Id : *s_Packed) {
                if (IsLockpickLike(s_Id))
                    s_Picks += fmt::format("{}{}", s_Picks.empty() ? "" : ", ", fr::FormatGuid(s_Id));
            }
            LogTo(fr::LogTopic::Loadout,
                  "loadout lockpick ledger: {}: {} packed items expected; lockpicks among them: [{}]", p_When,
                  s_Packed->size(), s_Picks);
        }
    }

    // The given ids are the mod's own: never an "unowned" pickup notice (the judge is built after this).
    if (m_Give)
        m_Ownership.Exclude(m_Give->id);
    for (const fr::GrantItem s_Item : fr::kGrantItems) {
        if (m_Items[fr::GrantItemIndex(s_Item)])
            m_Ownership.Exclude(fr::GrantItemId(s_Item));
    }
}

void FreeItems::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    Contained(kTag, "loading stage", [&] { LoadingStage(p_Stage, p_Context); });
}

void FreeItems::LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) {
    std::lock_guard s_Lock(m_Mutex);

    if (!m_Mission || !AnyGrant())
        return;

    const char* const s_StageName = StageName(p_Stage);

    if (!s_StageName)
        return;

    if (p_Context && !m_ListFound)
        FindList(p_Context, s_StageName);

    if (p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
        return;

    // The edition's random loadout armed its delivery at this stage, just before this (StageStep::AfterOwnership).
    const bool s_Pending = m_LoadoutPending && m_LoadoutPending();

    if (m_Give && m_Pick.step == LockpickJob::Step::Idle) {
        m_Pick.step = LockpickJob::Step::Wait;
        LogTo(fr::LogTopic::Loadout,
              "loadout lockpick grant: eLoading_ScenePlaying: mode {}: once the packed items are in{} and {:.0f} s "
              "have passed, 47 gets {} {} if he carries no lockpick",
              m_Give->name, s_Pending ? " and the random loadout has created its items" : "", fr::kGrantDelaySeconds,
              m_Give->count, fr::FormatGuid(m_Give->id));
    }

    if (AnyItem() && m_Jobs.step == ItemJobs::Step::Idle) {
        m_Jobs.step = ItemJobs::Step::Wait;
        std::string s_Asked;
        for (const fr::GrantItem s_Item : fr::kGrantItems) {
            if (m_Items[fr::GrantItemIndex(s_Item)])
                s_Asked +=
                    fmt::format("{}{} {} (if he carries no {})", s_Asked.empty() ? "" : ", ", fr::GrantItemName(s_Item),
                                fr::FormatGuid(fr::GrantItemId(s_Item)), fr::GrantKindName(s_Item));
        }
        LogTo(fr::LogTopic::Loadout,
              "loadout item grant: eLoading_ScenePlaying: once the packed items are in{} and {:.0f} s have passed, 47 "
              "gets: {}",
              s_Pending ? " and the random loadout has created its items" : "", fr::kGrantDelaySeconds, s_Asked);
    }

    m_Armed.store(true, std::memory_order_release);
}

// evergreen_setup's "Inventory items": its OnDone says the packed items are in, and the save guard watches its pins.
void FreeItems::FindList(ZEntitySceneContext* p_Context, const char* p_Stage) {
    const std::array<uint64_t, 1> s_Ids {kInventoryItemsId};
    std::vector<ZEntityType**> s_Found;
    const std::string s_Why = FindSetupBrickEntities(p_Context->m_aLoadedBricks, s_Ids, s_Found);

    if (!s_Why.empty() || s_Found.empty() || !s_Found[0]) {
        LogTo(fr::LogTopic::Loadout,
              "loadout free items: {}: \"Inventory items\" not found ({}); tried again at the next stage", p_Stage,
              s_Why.empty() ? std::string("not in the loaded bricks") : s_Why);
        return;
    }

    m_ListFound = true;
    m_List.store(s_Found[0], std::memory_order_release);

    if (!m_ListDone)
        m_ListWatch.store(s_Found[0], std::memory_order_release);
}

void FreeItems::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        std::lock_guard s_Lock(m_Mutex);

        if (m_Mission && m_Give && m_Pick.step != LockpickJob::Step::Idle)
            LogTo(fr::LogTopic::Loadout,
                  "loadout lockpick grant summary: mode {}: {}; \"Inventory items\": {} pushes and {} removes of {} "
                  "blocked",
                  m_Give->name, m_Pick.outcome.empty() ? std::string("not finished") : m_Pick.outcome,
                  m_Pick.pushesBlocked, m_Pick.removesBlocked, fr::FormatGuid(m_Give->id));

        if (m_Mission && m_Jobs.step != ItemJobs::Step::Idle) {
            for (const fr::GrantItem s_Item : fr::kGrantItems) {
                const ItemJob& s_Job = m_Jobs.items[fr::GrantItemIndex(s_Item)];
                if (m_Items[fr::GrantItemIndex(s_Item)])
                    LogTo(fr::LogTopic::Loadout,
                          "loadout item grant summary: {} {}: {}; \"Inventory items\": {} pushes and {} removes of it "
                          "blocked",
                          fr::GrantItemName(s_Item), fr::FormatGuid(s_Job.id),
                          s_Job.outcome.empty() ? std::string("not finished") : s_Job.outcome, s_Job.pushesBlocked,
                          s_Job.removesBlocked);
            }
        }

        Forget();
    });
}

void FreeItems::Forget() {
    m_Armed.store(false, std::memory_order_release);
    m_GuardOn.store(false, std::memory_order_release);
    m_List.store(nullptr, std::memory_order_release);
    m_ListWatch.store(nullptr, std::memory_order_release);
    m_Mission = false;
    m_Names.clear();
    m_LockpickIds.clear();
    m_LockpickNames.clear();
    m_GrantKinds.clear();
    m_GrantKindNames.clear();
    m_ListFound = false;
    m_ListDone = false;
    m_Hero = nullptr;
    m_HeroInventory = nullptr;
    m_Pick = LockpickJob {};
    ResetItems();
    m_GuardedIds.clear();
    m_LedgerLines = 0; // (ItemOwnership::OnSceneLoad clears the ledger itself)
}

// --- censuses ----------------------------------------------------------------------------------

// The pro.repo items for the censuses (one scan for the lockpick grant and the item grants); false, with p_Why, when
// pro.repo isn't ready or the scan faults.
bool FreeItems::GrantScan(std::vector<RepoLoadoutEntry>& p_Entries, std::string& p_Why) {
    std::string s_Why;

    if (!m_Repo.Ready(s_Why)) {
        p_Why = "pro.repo: " + s_Why;
        return false;
    }

    size_t s_Overflow = 0;
    size_t s_Scanned = 0;

    if (const uint32_t s_Code = m_Repo.ScanLoadoutItems(p_Entries, &s_Overflow, &s_Scanned)) {
        p_Why = fmt::format("the pro.repo item scan faulted ({})", FaultText(s_Code));
        return false;
    }

    return true;
}

// Where the player owns an item (per the last CpdSet), for the censuses.
std::string FreeItems::OwnedText(const fr::Guid& p_Id) const {
    std::string s_Where;

    m_Ownership.ReadState([&](const fr::LoadoutState& p_Live, const std::optional<fr::LoadoutState>&) {
        for (const char* s_Key : {"InventoryItems", "PersistentItems", "TransientItems"}) {
            const auto* s_List = p_Live.List(s_Key);
            const size_t s_Count = s_List ? static_cast<size_t>(std::count(s_List->begin(), s_List->end(), p_Id)) : 0;

            if (s_Count)
                s_Where += fmt::format("{}{} x{}", s_Where.empty() ? "" : ", ", s_Key, s_Count);
        }
    });

    return s_Where.empty() ? std::string("not owned") : "owned: " + s_Where;
}

std::string FreeItems::NameOf(const fr::Guid& p_Id) const {
    const auto s_It = m_Names.find(p_Id);
    return s_It == m_Names.end() ? std::string("?") : s_It->second;
}

bool FreeItems::IsLockpickLike(const fr::Guid& p_Id) const {
    return fr::IsLockpickId(p_Id) || m_LockpickIds.contains(p_Id);
}

fr::LockpickCarry FreeItems::LedgerCarry() const {
    return m_Ownership.LedgerCarry([this](const fr::Guid& p_Id) { return IsLockpickLike(p_Id); });
}

bool FreeItems::IsGrantKind(fr::GrantItem p_Item, const fr::Guid& p_Id) const {
    if (fr::IsGrantKindId(p_Item, p_Id))
        return true;

    const auto s_It = m_GrantKinds.find(p_Id);
    return s_It != m_GrantKinds.end() && s_It->second == p_Item;
}

// 47's items of the kind by the item ledger: his own, and the given ones.
fr::LockpickCarry FreeItems::KindCarry(fr::GrantItem p_Item) const {
    return m_Ownership.LedgerCarry([this, p_Item](const fr::Guid& p_Id) { return IsGrantKind(p_Item, p_Id); });
}

// The lockpick-like pro.repo items (for the log, and for telling 47's own lockpicks), and whether the given item is in
// pro.repo. p_Entries: null when the scan gave none (p_Why).
void FreeItems::LockpickCensus(const char* p_When, const std::vector<RepoLoadoutEntry>* p_Entries,
                               const std::string& p_Why) {
    m_LockpickIds.clear();
    m_LockpickNames.clear();
    m_LockpickIds.insert(m_Give->id);

    if (!p_Entries) {
        LogTo(fr::LogTopic::Loadout,
              "loadout lockpick grant: {}: {}; only Lockpick Mk III, the Collector's Lockpick and the given id count "
              "as lockpicks",
              p_When, p_Why);
        return;
    }

    const RepoLoadoutEntry* s_GrantEntry = nullptr;

    for (const RepoLoadoutEntry& s_Entry : *p_Entries) {
        if (s_Entry.guid == m_Give->id)
            s_GrantEntry = &s_Entry;
    }

    for (const RepoLoadoutEntry& s_Entry : *p_Entries) {
        if (!fr::IsLockpickLikeName(s_Entry.title, s_Entry.commonName) && !fr::IsLockpickId(s_Entry.guid) &&
            s_Entry.guid != m_Give->id)
            continue;

        m_LockpickIds.insert(s_Entry.guid);
        m_LockpickNames[s_Entry.guid] = s_Entry.commonName[0] ? s_Entry.commonName : s_Entry.title;

        // The other lockpick-like items are counted in the line below.
        if (s_Entry.guid != m_Give->id)
            continue;

        LogTo(fr::LogTopic::Loadout,
              "loadout lockpick grant: {}: lockpick-like item {} \"{}\" / \"{}\": type {}, traits [{}], rarity {}, "
              "capacity {}; {}{}",
              p_When, fr::FormatGuid(s_Entry.guid), s_Entry.title, s_Entry.commonName,
              s_Entry.itemType[0] ? s_Entry.itemType : "-", s_Entry.traits,
              s_Entry.hasRarity ? fmt::format("{}", s_Entry.rarity) : "-",
              s_Entry.hasCapacity ? fmt::format("{}", s_Entry.capacity) : "-", OwnedText(s_Entry.guid),
              " (THE GIVEN ITEM)");
    }

    LogTo(fr::LogTopic::Loadout,
          "loadout lockpick grant: {}: mode {}: {} lockpick-like items of {} pro.repo items count as 47's own "
          "lockpicks; the given item {} is {}",
          p_When, m_Give->name, m_LockpickIds.size(), p_Entries->size(), fr::FormatGuid(m_Give->id),
          s_GrantEntry ? "in pro.repo" : "NOT among pro.repo's items (CreateItem may fail)");
}

// The pro.repo items of each asked kind (for the log, and for telling what 47 already carries), and whether each
// given item is in pro.repo.
void FreeItems::ItemCensus(const char* p_When, const std::vector<RepoLoadoutEntry>* p_Entries,
                           const std::string& p_Why) {
    m_GrantKinds.clear();
    m_GrantKindNames.clear();

    if (!p_Entries) {
        LogTo(fr::LogTopic::Loadout, "loadout item grant: {}: {}; only the known ids count for each kind", p_When,
              p_Why);
        return;
    }

    std::array<size_t, fr::kGrantItemCount> s_Counts {};
    std::array<bool, fr::kGrantItemCount> s_GivenFound {};

    for (const RepoLoadoutEntry& s_Entry : *p_Entries) {
        for (const fr::GrantItem s_Item : fr::kGrantItems) {
            const size_t s_Index = fr::GrantItemIndex(s_Item);
            const bool s_Given = s_Entry.guid == fr::GrantItemId(s_Item);

            if (!m_Items[s_Index] || (!s_Given && !fr::IsGrantKindId(s_Item, s_Entry.guid) &&
                                      !fr::IsGrantKindItem(s_Item, s_Entry.title, s_Entry.commonName, s_Entry.traits)))
                continue;

            // An item of two kinds (none seen) counts as the first.
            m_GrantKinds.emplace(s_Entry.guid, s_Item);
            m_GrantKindNames[s_Entry.guid] = s_Entry.commonName[0] ? s_Entry.commonName : s_Entry.title;
            s_GivenFound[s_Index] = s_GivenFound[s_Index] || s_Given;

            ++s_Counts[s_Index];

            // The kind's other items are counted in the per-kind line below.
            if (s_Given)
                LogTo(fr::LogTopic::Loadout,
                      "loadout item grant: {}: {} item {} \"{}\" / \"{}\": type {}, traits [{}], rarity {}, capacity "
                      "{}; {}{}",
                      p_When, fr::GrantKindName(s_Item), fr::FormatGuid(s_Entry.guid), s_Entry.title,
                      s_Entry.commonName, s_Entry.itemType[0] ? s_Entry.itemType : "-", s_Entry.traits,
                      s_Entry.hasRarity ? fmt::format("{}", s_Entry.rarity) : "-",
                      s_Entry.hasCapacity ? fmt::format("{}", s_Entry.capacity) : "-", OwnedText(s_Entry.guid),
                      " (THE GIVEN ITEM)");
            break;
        }
    }

    for (const fr::GrantItem s_Item : fr::kGrantItems) {
        const size_t s_Index = fr::GrantItemIndex(s_Item);

        if (m_Items[s_Index])
            LogTo(fr::LogTopic::Loadout,
                  "loadout item grant: {}: {}: {} items of {} pro.repo items count as 47's own {}; the given item {} "
                  "\"{}\" is {}",
                  p_When, fr::GrantItemSetting(s_Item), s_Counts[s_Index], p_Entries->size(), fr::GrantKindName(s_Item),
                  fr::FormatGuid(fr::GrantItemId(s_Item)), fr::GrantItemName(s_Item),
                  s_GivenFound[s_Index] ? "in pro.repo" : "NOT among pro.repo's items (CreateItem may fail)");
    }
}

// --- timing ------------------------------------------------------------------------------------

bool FreeItems::StartReady(double p_Timer, const char* p_What) const {
    const bool s_ListDone = m_ListDone || p_Timer >= fr::kGrantListWaitSeconds;
    // The edition's random loadout: its CreateItems are in the item ledger once it is past them.
    const bool s_LoadoutPending = m_LoadoutPending && m_LoadoutPending();
    const fr::GrantStartVerdict s_Verdict = fr::DecideGrantStart({p_Timer, s_ListDone, s_LoadoutPending});

    if (s_Verdict == fr::GrantStartVerdict::GoTimedOut)
        LogTo(fr::LogTopic::Loadout, "{}: {} after {:.1f} s of game time: {}{}", p_What,
              fr::GrantStartVerdictName(s_Verdict), p_Timer,
              s_ListDone ? "" : "the packed items were not seen in (no OnDone from \"Inventory items\"); ",
              s_LoadoutPending ? "the random loadout has not created its items yet (it may still bring one)"
                               : "the random loadout is done");

    return s_Verdict != fr::GrantStartVerdict::Wait;
}

fr::LoadoutItemTypeChoice FreeItems::CreateType() const {
    return fr::ChooseLoadoutItemType(m_PackedCreateType ? m_PackedCreateType() : std::nullopt);
}

void FreeItems::Tick(double p_GameSeconds) noexcept {
    if (!m_Armed.load(std::memory_order_relaxed))
        return;

    Contained(kTag, "frame update", [&] {
        std::lock_guard s_Lock(m_Mutex);
        const double s_Seconds = p_GameSeconds > 0 ? p_GameSeconds : 0;
        LockpickTick(s_Seconds);
        ItemTick(s_Seconds);
    });
}

// --- the lockpick grant ------------------------------------------------------------------------

void FreeItems::LockpickTick(double p_Seconds) {
    LockpickJob& s_Pick = m_Pick;

    if (s_Pick.step == LockpickJob::Step::Idle || s_Pick.step == LockpickJob::Step::Done)
        return;

    s_Pick.timer += p_Seconds;

    switch (s_Pick.step) {
        case LockpickJob::Step::Wait:
            // After the packed items and the random loadout's CreateItems (it may plan a lockpick).
            if (StartReady(s_Pick.timer, "loadout lockpick grant")) {
                s_Pick.step = LockpickJob::Step::Give;
                s_Pick.timer = 0;
            }
            break;

        case LockpickJob::Step::Give:
            LockpickGive();

            if (s_Pick.step == LockpickJob::Step::Give && s_Pick.timer >= fr::kGrantHeroWaitSeconds) {
                if (s_Pick.outcome.empty())
                    s_Pick.outcome = "47 or his inventory was not found";
                LogTo(fr::LogTopic::Loadout,
                      "loadout lockpick grant: gave up after {:.0f} s of game time: {}; nothing given",
                      fr::kGrantHeroWaitSeconds, s_Pick.outcome);
                s_Pick.step = LockpickJob::Step::Done;
            }
            break;

        case LockpickJob::Step::Confirm:
            s_Pick.scanTimer += p_Seconds;

            if (s_Pick.scanTimer >= fr::kGrantScanEverySeconds || s_Pick.timer >= fr::kGrantConfirmSeconds) {
                s_Pick.scanTimer = 0;
                LockpickConfirm(s_Pick.timer >= fr::kGrantConfirmSeconds);
            }
            break;

        default: break;
    }
}

// 47 carries no lockpick-like item: the give's items are created in his inventory. Stays in Give while 47 or his
// inventory are not there.
void FreeItems::LockpickGive() {
    std::string s_Found;
    HeroInventoryRef s_Hero;
    const HeroFind s_Find = FindHeroInventory(s_Hero, s_Found);

    if (s_Find == HeroFind::NotYet)
        return;

    if (s_Find == HeroFind::Failed) {
        m_Pick.outcome = s_Found;
        LogTo(fr::LogTopic::Loadout, "loadout lockpick grant: {}; nothing given", s_Found);
        m_Pick.step = LockpickJob::Step::Done;
        return;
    }

    m_Hero = s_Hero.hero;
    m_HeroInventory = s_Hero.inventory;

    // 47's lockpicks: the item ledger (packed, the random loadout's, picked up, minus removed).
    std::string s_Own;
    const auto s_AddOwn = [&](const fr::Guid& p_Id, size_t p_Count) {
        const auto s_Name = m_LockpickNames.find(p_Id);
        s_Own += fmt::format("{}{} \"{}\" x{} (item events)", s_Own.empty() ? "" : ", ", fr::FormatGuid(p_Id),
                             s_Name == m_LockpickNames.end() ? NameOf(p_Id) : s_Name->second, p_Count);
    };

    for (const fr::Guid& s_Id : m_LockpickIds) {
        if (const size_t s_Count = m_Ownership.LedgerOwn(s_Id))
            s_AddOwn(s_Id, s_Count);
    }
    for (const std::string_view s_Id : {fr::kLockpickMk3Id, fr::kCollectorsLockpickId}) {
        const fr::Guid s_Guid = *fr::ParseGuid(s_Id);
        if (!m_LockpickIds.contains(s_Guid) && m_Ownership.LedgerOwn(s_Guid))
            s_AddOwn(s_Guid, m_Ownership.LedgerOwn(s_Guid));
    }

    if (!s_Own.empty()) {
        m_Pick.outcome = "47 carries his own lockpick";
        LogTo(fr::LogTopic::Loadout,
              "loadout lockpick grant: 47 carries a lockpick of his own ({}); nothing given, picks are vanilla", s_Own);
        m_Pick.step = LockpickJob::Step::Done;
        return;
    }

    const fr::LockpickGive& s_Give = *m_Give;
    const fr::LoadoutItemTypeChoice s_Type = CreateType();

    // Before the first CreateItem: the game may record the item in "Inventory items" at once.
    // Nails are not guarded: vanilla nails never come back to the safehouse.
    if (s_Give.guardSave) {
        m_GuardedIds.insert(s_Give.id);
        m_GuardOn.store(true, std::memory_order_release);
    }
    std::string s_Results;

    for (int32_t i = 0; i < s_Give.count; ++i) {
        CreateArgs s_Args {m_HeroInventory, s_Give.id, s_Type.type, nullptr};
        m_Ownership.LedgerExpect(s_Give.id, true); // before: its ItemPickedUp may come at once
        const uint32_t s_Code = SafeCreateItem(&s_Args);

        if (!s_Code)
            ++m_Pick.created;
        else
            m_Ownership.LedgerRetract(s_Give.id, true);

        s_Results += fmt::format("{}{}", s_Results.empty() ? "" : ", ",
                                 s_Code          ? FaultText(s_Code)
                                 : s_Args.result ? std::string("an entry")
                                                 : std::string("null"));
    }

    LogTo(fr::LogTopic::Loadout,
          "loadout lockpick grant: 47 carries no lockpick (item events; 47 {}; {} lockpick-like ids known): mode {}: "
          "CreateItem {} x{} (type {}, {}; no gear slot): [{}]; {}",
          fmt::ptr(m_Hero), m_LockpickIds.size(), s_Give.name, fr::FormatGuid(s_Give.id), s_Give.count, s_Type.type,
          fr::CreateItemTypeName(s_Type.type), s_Results,
          s_Give.guardSave
              ? "the mission's \"Inventory items\" now takes no push or remove of it (so the save never holds it)"
              : "not kept out of the save (vanilla nails never persist; the save check logs it)");

    m_Pick.step = LockpickJob::Step::Confirm;
    m_Pick.timer = 0;
    m_Pick.scanTimer = 0;
}

// The given items are confirmed by their ItemPickedUp (the item ledger).
void FreeItems::LockpickConfirm(bool p_Final) {
    const size_t s_Pending = m_Ownership.LedgerGivenPending(m_Give->id);
    const size_t s_Picked = static_cast<size_t>(m_Pick.created) > s_Pending ? m_Pick.created - s_Pending : 0;
    const bool s_All = static_cast<int32_t>(s_Picked) >= m_Pick.created;

    if (!s_All && !p_Final)
        return;

    m_Pick.outcome = fmt::format("{} of {} given items in 47's inventory", s_Picked, m_Pick.created);
    LogTo(fr::LogTopic::Loadout, "loadout lockpick grant: {} after {:.1f} s (by ItemPickedUp){}", m_Pick.outcome,
          m_Pick.timer,
          s_All ? "; the item ledger counts them as given"
                : "; NOT all confirmed: the item ledger still counts them as given (a pick with no lockpick of his "
                  "own is held back)");
    m_Pick.step = LockpickJob::Step::Done;
}

// A mission CpdSet (the end-of-mission save): the given id must not be in InventoryItems.
void FreeItems::LockpickSaveCheck(uint32_t p_EventIndex, const std::string& p_Json) {
    fr::LoadoutState s_Own;
    fr::MergeCpdSet(s_Own, p_Json);
    const auto* s_Inventory = s_Own.List("InventoryItems");

    if (!s_Inventory)
        return;

    const fr::Guid s_Id = m_Give->id;
    const auto s_Name = m_LockpickNames.find(s_Id);
    const size_t s_Saved = static_cast<size_t>(std::count(s_Inventory->begin(), s_Inventory->end(), s_Id));
    LogTo(fr::LogTopic::Loadout,
          "loadout lockpick grant save check (CpdSet #{}): {} \"{}\" in InventoryItems x{}: {} ({} pushes and {} "
          "removes of it blocked on \"Inventory items\", {} pins with an unreadable payload; 47 has {} of his own "
          "with this id by the item events)",
          p_EventIndex, fr::FormatGuid(s_Id), s_Name == m_LockpickNames.end() ? "?" : s_Name->second, s_Saved,
          !m_Give->guardSave ? (s_Saved == 0 ? "not saved (nails are not guarded; the game does not keep them)"
                                             : "SAVED (nails are not guarded, and the game kept them)")
          : s_Saved == 0     ? "OK: the given lockpick is not saved"
                             : "WRONG: SAVED, the player keeps it (or it is his own, picked up in the mission)",
          m_Pick.pushesBlocked, m_Pick.removesBlocked, m_Pick.unread, m_Ownership.LedgerOwn(s_Id));
}

// --- the item grants ---------------------------------------------------------------------------

void FreeItems::ItemTick(double p_Seconds) {
    ItemJobs& s_Jobs = m_Jobs;

    if (s_Jobs.step == ItemJobs::Step::Idle || s_Jobs.step == ItemJobs::Step::Done)
        return;

    s_Jobs.timer += p_Seconds;

    switch (s_Jobs.step) {
        case ItemJobs::Step::Wait:
            // After the packed items and the random loadout's CreateItems (it may bring one of the kinds).
            if (StartReady(s_Jobs.timer, "loadout item grant")) {
                s_Jobs.step = ItemJobs::Step::Give;
                s_Jobs.timer = 0;
            }
            break;

        case ItemJobs::Step::Give:
            ItemGive();

            if (s_Jobs.step == ItemJobs::Step::Give && s_Jobs.timer >= fr::kGrantHeroWaitSeconds) {
                LogTo(fr::LogTopic::Loadout,
                      "loadout item grant: gave up after {:.0f} s of game time: 47 or his inventory was not found; "
                      "nothing given",
                      fr::kGrantHeroWaitSeconds);
                for (ItemJob& s_Job : s_Jobs.items)
                    s_Job.outcome = "47 or his inventory was not found";
                s_Jobs.step = ItemJobs::Step::Done;
            }
            break;

        case ItemJobs::Step::Confirm:
            s_Jobs.scanTimer += p_Seconds;

            if (s_Jobs.scanTimer >= fr::kGrantScanEverySeconds || s_Jobs.timer >= fr::kGrantConfirmSeconds) {
                s_Jobs.scanTimer = 0;
                ItemConfirm(s_Jobs.timer >= fr::kGrantConfirmSeconds);
            }
            break;

        default: break;
    }
}

// Each asked item 47 carries none of (by kind) is created in his inventory. Stays in Give while 47 or his inventory
// are not there.
void FreeItems::ItemGive() {
    std::string s_Found;
    HeroInventoryRef s_Hero;
    const HeroFind s_Find = FindHeroInventory(s_Hero, s_Found);

    if (s_Find == HeroFind::NotYet)
        return;

    if (s_Find == HeroFind::Failed) {
        LogTo(fr::LogTopic::Loadout, "loadout item grant: {}; nothing given", s_Found);
        for (ItemJob& s_Job : m_Jobs.items)
            s_Job.outcome = s_Found;
        m_Jobs.step = ItemJobs::Step::Done;
        return;
    }

    m_Hero = s_Hero.hero;
    m_HeroInventory = s_Hero.inventory;
    const fr::LoadoutItemTypeChoice s_Type = CreateType();

    for (const fr::GrantItem s_Item : fr::kGrantItems) {
        const size_t s_Index = fr::GrantItemIndex(s_Item);
        ItemJob& s_Job = m_Jobs.items[s_Index];

        if (!m_Items[s_Index])
            continue;

        // His own items of the kind: the item ledger (packed, the random loadout's, picked up, minus removed).
        const size_t s_OwnCount = KindCarry(s_Item).own;

        if (fr::DecideGrant(true, s_OwnCount) == fr::GrantVerdict::Carried) {
            std::string s_Own;
            for (const auto& [s_Id, s_Kind] : m_GrantKinds) {
                if (s_Kind == s_Item && m_Ownership.LedgerOwn(s_Id))
                    s_Own += fmt::format("{}{} \"{}\" x{}", s_Own.empty() ? "" : ", ", fr::FormatGuid(s_Id),
                                         m_GrantKindNames[s_Id], m_Ownership.LedgerOwn(s_Id));
            }
            s_Job.outcome = fmt::format("47 carries his own {}", fr::GrantKindName(s_Item));
            LogTo(fr::LogTopic::Loadout,
                  "loadout item grant: 47 carries his own {} ({} by the item events{}); no {} given",
                  fr::GrantKindName(s_Item), s_OwnCount, s_Own.empty() ? std::string() : ": " + s_Own,
                  fr::GrantItemName(s_Item));
            continue;
        }

        // Before the CreateItem: the game may record the item in "Inventory items" at once.
        m_GuardedIds.insert(s_Job.id);
        m_GuardOn.store(true, std::memory_order_release);

        CreateArgs s_Args {m_HeroInventory, s_Job.id, s_Type.type, nullptr};
        m_Ownership.LedgerExpect(s_Job.id, true); // before: its ItemPickedUp may come at once
        const uint32_t s_Code = SafeCreateItem(&s_Args);

        if (!s_Code)
            ++s_Job.created;
        else {
            m_Ownership.LedgerRetract(s_Job.id, true);
            s_Job.outcome = "CreateItem faulted: " + FaultText(s_Code);
        }

        LogTo(
            fr::LogTopic::Loadout,
            "loadout item grant: 47 carries no {} (item events; 47 {}; {} {} ids known): CreateItem {} \"{}\" x1 "
            "(type {}, {}; no gear slot): {}; the mission's \"Inventory items\" now takes no push or remove of it (so "
            "the save never holds it)",
            fr::GrantKindName(s_Item), fmt::ptr(m_Hero),
            std::count_if(m_GrantKinds.begin(), m_GrantKinds.end(),
                          [&](const auto& p_Entry) { return p_Entry.second == s_Item; }),
            fr::GrantKindName(s_Item), fr::FormatGuid(s_Job.id), fr::GrantItemName(s_Item), s_Type.type,
            fr::CreateItemTypeName(s_Type.type),
            s_Code          ? FaultText(s_Code)
            : s_Args.result ? std::string("an entry")
                            : std::string("null"));
    }

    m_Jobs.step = ItemJobs::Step::Confirm;
    m_Jobs.timer = 0;
    m_Jobs.scanTimer = 0;
}

// The given items are confirmed by their ItemPickedUp (the item ledger).
void FreeItems::ItemConfirm(bool p_Final) {
    bool s_All = true;

    for (const fr::GrantItem s_Item : fr::kGrantItems) {
        ItemJob& s_Job = m_Jobs.items[fr::GrantItemIndex(s_Item)];

        if (s_Job.created == 0 || s_Job.confirmDone)
            continue;

        const size_t s_Pending = m_Ownership.LedgerGivenPending(s_Job.id);
        const size_t s_Picked = static_cast<size_t>(s_Job.created) > s_Pending ? s_Job.created - s_Pending : 0;

        if (static_cast<int32_t>(s_Picked) < s_Job.created && !p_Final) {
            s_All = false;
            continue;
        }

        s_Job.confirmDone = true;
        s_Job.outcome = fmt::format("{} of {} given in 47's inventory", s_Picked, s_Job.created);
        LogTo(fr::LogTopic::Loadout, "loadout item grant: {} {} \"{}\": {} after {:.1f} s (by ItemPickedUp){}",
              fr::GrantKindName(s_Item), fr::FormatGuid(s_Job.id), fr::GrantItemName(s_Item), s_Job.outcome,
              m_Jobs.timer,
              static_cast<int32_t>(s_Picked) >= s_Job.created
                  ? "; the item ledger counts it as given"
                  : "; NOT confirmed: the item ledger still counts it as given");
    }

    if (s_All || p_Final)
        m_Jobs.step = ItemJobs::Step::Done;
}

// A mission CpdSet (the end-of-mission save): no given item may be in InventoryItems.
void FreeItems::ItemSaveCheck(uint32_t p_EventIndex, const std::string& p_Json) {
    if (std::none_of(m_Jobs.items.begin(), m_Jobs.items.end(), [](const ItemJob& p_Job) { return p_Job.created > 0; }))
        return;

    fr::LoadoutState s_Own;
    fr::MergeCpdSet(s_Own, p_Json);
    const auto* s_Inventory = s_Own.List("InventoryItems");

    if (!s_Inventory)
        return;

    for (const fr::GrantItem s_Item : fr::kGrantItems) {
        const ItemJob& s_Job = m_Jobs.items[fr::GrantItemIndex(s_Item)];

        if (s_Job.created == 0)
            continue;

        const size_t s_Saved = static_cast<size_t>(std::count(s_Inventory->begin(), s_Inventory->end(), s_Job.id));
        LogTo(
            fr::LogTopic::Loadout,
            "loadout item grant save check (CpdSet #{}): {} \"{}\" in InventoryItems x{}: {} ({} pushes and {} removes "
            "of it blocked on \"Inventory items\"; no exit removal, the game drops it before the safehouse; 47 has "
            "{} of his own with this id by the item events)",
            p_EventIndex, fr::FormatGuid(s_Job.id), fr::GrantItemName(s_Item), s_Saved,
            s_Saved == 0 ? "OK: the given item is not saved"
                         : "SAVED: the game should drop it before the safehouse (or it is his own, picked up in the "
                           "mission)",
            s_Job.pushesBlocked, s_Job.removesBlocked, m_Ownership.LedgerOwn(s_Job.id));
    }
}

// --- events and pins ---------------------------------------------------------------------------

void FreeItems::OnEventSent(uint32_t p_EventIndex, const EventText& p_Event) noexcept {
    // Only in a mission whose grants are armed: no other event is read.
    if (!m_Armed.load(std::memory_order_relaxed))
        return;

    Contained(kTag, "event", [&] { EventSent(p_EventIndex, p_Event); });
}

void FreeItems::EventSent(uint32_t p_EventIndex, const EventText& p_Event) {
    EventNameOut s_Name {};

    if (SafeEventName(&p_Event.Event(), &s_Name) || std::string_view(s_Name.name) != "CpdSet")
        return;

    const std::string s_Json(p_Event.JsonOrEmpty());
    std::lock_guard s_Lock(m_Mutex);

    if (!m_Mission)
        return;

    if (m_Give && m_Pick.created > 0)
        LockpickSaveCheck(p_EventIndex, s_Json);

    ItemSaveCheck(p_EventIndex, s_Json);
}

void FreeItems::OnOutputPin(const ZEntityRef& p_Entity, uint32_t p_PinId) noexcept {
    ZEntityType** const s_List = m_ListWatch.load(std::memory_order_relaxed);

    if (!s_List || p_Entity.m_pObj != s_List || (p_PinId != fr::kPinOnDone && p_PinId != fr::kPinNoValue))
        return;

    Contained(kTag, "list pin", [&] {
        std::lock_guard s_Lock(m_Mutex);

        // A late OnDone from the old scene's list, after a new scene load: not this one's.
        if (m_ListWatch.load(std::memory_order_relaxed) != s_List)
            return;

        m_ListDone = true;
        m_ListWatch.store(nullptr, std::memory_order_release);
    });
}

bool FreeItems::OnInputPin(const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept {
    ZEntityType** const s_List = m_List.load(std::memory_order_relaxed);

    if (!s_List || p_Entity.m_pObj != s_List || OwnListSignal::Active())
        return false;

    if (p_PinId != fr::kPinPushRepositoryId && p_PinId != fr::kPinRemoveRepositoryId)
        return false;

    bool s_Block = false;

    Contained(kTag, "save guard pin", [&] {
        std::lock_guard s_Lock(m_Mutex);
        const bool s_Push = p_PinId == fr::kPinPushRepositoryId;
        std::string s_Why;
        const std::optional<fr::Guid> s_Read =
            RepoIdPayload(p_Data, m_RepoIdType.load(std::memory_order_acquire), &s_Why);

        if (!s_Read) {
            ++m_Pick.unread;
            LogTo(fr::LogTopic::Loadout,
                  "loadout lockpick grant: \"Inventory items\" {}: payload unreadable ({}); let through",
                  s_Push ? "PushRepositoryId" : "RemoveRepositoryId", s_Why);
            return;
        }

        const fr::Guid s_Id = *s_Read;

        // The guarded ids: the guarded lockpick's and the item grants' (from just before their CreateItem).
        if (!fr::GrantListBlocks(m_GuardOn.load(std::memory_order_relaxed), true, m_GuardedIds.contains(s_Id)))
            return;

        s_Block = true;
        const char* s_Who = "lockpick grant";

        if (m_Give && s_Id == m_Give->id)
            ++(s_Push ? m_Pick.pushesBlocked : m_Pick.removesBlocked);
        for (ItemJob& s_Job : m_Jobs.items) {
            if (s_Job.id == s_Id) {
                ++(s_Push ? s_Job.pushesBlocked : s_Job.removesBlocked);
                s_Who = "item grant";
            }
        }
        LogTo(fr::LogTopic::Loadout,
              "loadout {}: \"Inventory items\" {} {} blocked (the given items are not saved; one 47 picks up in the "
              "mission is not either)",
              s_Who, s_Push ? "PushRepositoryId" : "RemoveRepositoryId", fr::FormatGuid(s_Id));
    });

    return s_Block;
}

// --- the item ledger ---------------------------------------------------------------------------

// ItemPickedUp, ItemRemovedFromInventory, ItemDropped, ItemThrown in a mission (ItemOwnership's ledger hook, called
// without its mutex): the item ledger takes the event at p_Apply, between the "before" and "after" carries.
void FreeItems::LedgerEvent(fr::HeroItemEvent p_Event, uint32_t p_EventIndex, const fr::Guid& p_Id, double p_At,
                            std::string_view p_Json, const std::function<void()>& p_Apply) {
    // A fault before p_Apply leaves the event to ItemOwnership, which applies it after the hook returns.
    Contained(kTag, "item ledger", [&] {
        std::lock_guard s_Lock(m_Mutex);
        const bool s_Lockpick = m_Give && IsLockpickLike(p_Id);
        const fr::LockpickCarry s_Before = s_Lockpick ? LedgerCarry() : fr::LockpickCarry {};
        // The item grants: the asked kind of this id, if any.
        std::optional<fr::GrantItem> s_GrantKind;
        for (const fr::GrantItem s_Item : fr::kGrantItems) {
            if (!s_GrantKind && m_Items[fr::GrantItemIndex(s_Item)] && IsGrantKind(s_Item, p_Id))
                s_GrantKind = s_Item;
        }
        const fr::LockpickCarry s_KindBefore = s_GrantKind ? KindCarry(*s_GrantKind) : fr::LockpickCarry {};
        p_Apply();

        if ((!s_Lockpick && !s_GrantKind) || ++m_LedgerLines > fr::kGrantMaxLedgerLines)
            return;

        const auto s_Name = fr::JsonStringField(p_Json, "ItemName");
        const char* s_Kind = p_Event == fr::HeroItemEvent::PickedUp  ? "ItemPickedUp"
                             : p_Event == fr::HeroItemEvent::Removed ? "ItemRemovedFromInventory"
                             : p_Event == fr::HeroItemEvent::Dropped ? "ItemDropped"
                                                                     : "ItemThrown";

        if (s_Lockpick) {
            const fr::LockpickCarry s_After = LedgerCarry();
            LogTo(
                fr::LogTopic::Loadout,
                "loadout lockpick ledger: #{} {} {} \"{}\" at {:.2f} s{}: 47's lockpicks own {} -> {}, given {} -> {}",
                p_EventIndex, s_Kind, fr::FormatGuid(p_Id), s_Name ? *s_Name : "", p_At,
                p_Id == m_Give->id ? " (the given id)" : "", s_Before.own, s_After.own, s_Before.given, s_After.given);
        }

        if (s_GrantKind) {
            const fr::LockpickCarry s_After = KindCarry(*s_GrantKind);
            LogTo(fr::LogTopic::Loadout,
                  "loadout item grant ledger: #{} {} {} \"{}\" at {:.2f} s{}: 47's {} items own {} -> {}, given {} -> "
                  "{}",
                  p_EventIndex, s_Kind, fr::FormatGuid(p_Id), s_Name ? *s_Name : "", p_At,
                  p_Id == fr::GrantItemId(*s_GrantKind) ? " (the given id)" : "", fr::GrantKindName(*s_GrantKind),
                  s_KindBefore.own, s_After.own, s_KindBefore.given, s_After.given);
        }
    });
}

// --- the Randomizer's reads ----------------------------------------------------------------------

std::optional<fr::Guid> FreeItems::GuardedLockpickGiven() const {
    std::lock_guard s_Lock(m_Mutex);

    if (m_Give && m_Give->guardSave && m_Pick.created > 0)
        return m_Give->id;

    return std::nullopt;
}

FreeItems::LockpickView FreeItems::Lockpicks() const {
    std::lock_guard s_Lock(m_Mutex);
    LockpickView s_View;
    s_View.carry = LedgerCarry();
    s_View.ids = m_LockpickIds;
    if (m_Give && m_Pick.created > 0)
        s_View.given = m_Give->id;
    return s_View;
}
