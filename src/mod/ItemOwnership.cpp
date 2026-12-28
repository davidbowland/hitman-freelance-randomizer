// Item ownership (see ItemOwnership.h). Engine reads go through guarded steps (Guard.h).

#include "ItemOwnership.h"
#include "EventText.h"

#include "Edition.h"     // fr::EditionOf, fr::BuiltEdition
#include "EngineText.h"  // FaultText
#include "EntityReads.h" // ItemOut, SafeItem, SafeEntityPayload
#include "EntityWalk.h"  // FindSetupBrickEntities
#include "EventName.h"   // SafeEventName
#include "GameIds.h"     // fr::kPurchasedActionsId
#include "Guard.h"
#include "InventoryList.h" // kInventoryItemsId, RepoIdPayload
#include "ItemKinds.h"     // fr::IsMercesItem, fr::IsFreelancerTool
#include "JsonScan.h"      // fr::JsonStringField, fr::JsonNumberField
#include "LogTopics.h"
#include "ModLog.h"
#include "PinIds.h"
#include "Scene.h"
#include "UiText.h"
#include "UnreadFile.h" // fr::MoveUnreadAside

#include <Globals.h>

#include <Glacier/ZObject.h>
#include <Glacier/ZPrimitives.h>
#include <Glacier/ZString.h>
#include <Glacier/ZTypeRegistry.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>

namespace {

constexpr std::string_view kTag = "item ownership";

// "<modName lowercased>-loadout.txt": each edition that runs this keeps its own
// (freelancerrandomizer-loadout.txt in the Randomizer).
const std::string& StateFileName() {
    static const std::string s_Name = fr::ToLower(fr::EditionOf(fr::BuiltEdition()).modName) + "-loadout.txt";
    return s_Name;
}

fr::PickupItemFacts PickupFactsOf(const RepoLoadoutEntry& p_Entry) {
    fr::PickupItemFacts s_Facts;
    s_Facts.name = p_Entry.title;
    s_Facts.nameLoc = p_Entry.nameLoc;
    s_Facts.rarity = p_Entry.hasRarity && p_Entry.rarity > 0.0 ? static_cast<int32_t>(p_Entry.rarity) : 0;
    s_Facts.merces = fr::IsMercesItem(p_Entry.title, p_Entry.icon) || fr::IsMercesItem(p_Entry.commonName, {});
    s_Facts.key = fr::PickupItemIsKey(p_Entry.icon, p_Entry.itemType, s_Facts.merces);
    s_Facts.weapon = fr::PickupItemIsWeapon(p_Entry.icon);
    return s_Facts;
}

int64_t UnixNow() {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
}

} // namespace

// --- the state -------------------------------------------------------------------------

void ItemOwnership::ReadState(const std::function<void(const fr::LoadoutState& p_Live,
                                                       const std::optional<fr::LoadoutState>& p_Departure)>& f) const {
    std::lock_guard s_Lock(m_Mutex);
    f(m_State.live, m_State.departure);
}

std::optional<int32_t> ItemOwnership::LiveInt(std::string_view p_Key) const {
    std::lock_guard s_Lock(m_Mutex);
    return m_State.live.Int(p_Key);
}

std::optional<int32_t> ItemOwnership::LiveOptinObjective() const {
    return LiveInt("OptinPayoutObjective");
}

std::optional<std::vector<fr::Guid>> ItemOwnership::OwnedItemIds() const {
    std::lock_guard s_Lock(m_Mutex);
    std::optional<std::vector<fr::Guid>> s_Out;

    // The gear wall, the Freelancer tools you keep (one of each; a packed tool moves to InventoryItems), the packed
    // items and the awarded items (collection and reward items, usually also on the wall: read anyway so an awarded
    // item is never offered by a crate).
    for (const char* s_Key : {"PersistentItems", "TransientItems", "InventoryItems", "AwardedItems"}) {
        if (const std::vector<fr::Guid>* s_List = m_State.live.List(s_Key)) {
            if (!s_Out)
                s_Out.emplace();

            s_Out->insert(s_Out->end(), s_List->begin(), s_List->end());
        }
    }

    return s_Out;
}

bool ItemOwnership::DepartureFrozenThisLoad() const {
    std::lock_guard s_Lock(m_Mutex);
    return m_FrozenThisLoad;
}

std::filesystem::path ItemOwnership::StatePath() const {
    const std::filesystem::path s_Directory = ModDirectory();
    return s_Directory.empty() ? s_Directory : s_Directory / StateFileName();
}

void ItemOwnership::SetStateSections(std::function<std::string()> p_Save,
                                     std::function<void(std::string_view)> p_Load) {
    std::lock_guard s_Lock(m_Mutex);
    m_SaveSection = std::move(p_Save);
    m_LoadSection = std::move(p_Load);
}

std::optional<std::string> ItemOwnership::ReadStateFile(const std::filesystem::path& p_Path) {
    std::ifstream s_In(p_Path, std::ios::binary);
    std::stringstream s_Buffer;
    s_Buffer << s_In.rdbuf();
    std::string s_Text = s_Buffer.str();
    std::error_code s_Error;

    // Read in part: a save made from it would lose the rest.
    if (const auto s_Size = std::filesystem::file_size(p_Path, s_Error); s_Error || s_Size != s_Text.size()) {
        Log("loadout: {} couldn't be read whole; not used", p_Path.string());
        return std::nullopt;
    }

    return s_Text;
}

void ItemOwnership::LoadState() noexcept {
    Contained(kTag, "reading the state file", [&] {
        const std::filesystem::path s_Path = StatePath();
        std::error_code s_Error;

        // An error here is a file that may be there: read below, and kept when that fails.
        if (s_Path.empty() || (!std::filesystem::exists(s_Path, s_Error) && !s_Error)) {
            LogTo(fr::LogTopic::Loadout,
                  "loadout: no state file {} yet (written at the first CpdSet of a Freelancer scene)",
                  s_Path.empty() ? StateFileName() : s_Path.string());
            return;
        }

        // Until every part of the file is loaded, the next save must not replace it.
        {
            std::lock_guard s_FileLock(m_FileMutex);
            m_FileUnread = true;
        }

        const std::optional<std::string> s_Read = ReadStateFile(s_Path);

        if (!s_Read)
            return;

        const std::string& s_Text = *s_Read;
        std::function<void(std::string_view)> s_LoadSection;

        {
            std::lock_guard s_Lock(m_Mutex);

            m_State.LoadFileText(s_Text);
            s_LoadSection = m_LoadSection;
        }

        // The other sections' lines (the random loadout's wall loans), without m_Mutex.
        if (s_LoadSection)
            s_LoadSection(s_Text);

        {
            std::lock_guard s_FileLock(m_FileMutex);
            m_FileUnread = false;
        }

        std::lock_guard s_Lock(m_Mutex);
        const fr::LoadoutState& s_Live = m_State.live;
        const auto s_Count = [](const fr::LoadoutState& p_State, std::string_view p_Key) {
            const auto* s_List = p_State.List(p_Key);
            return s_List ? fmt::format("{}", s_List->size()) : std::string("-");
        };

        LogTo(fr::LogTopic::Loadout,
              "loadout: state file {}: live (updated {}): InventoryItems {}, PersistentItems {}, TransientItems {}, "
              "GearSlotsTotal {}; departure snapshot {}; safehouse CpdSet since the last freeze: {}; "
              "tool case out of date: live {}, departure {}",
              s_Path.string(), s_Live.updatedUnix, s_Count(s_Live, "InventoryItems"),
              s_Count(s_Live, "PersistentItems"), s_Count(s_Live, "TransientItems"),
              s_Live.slotsTotal ? fmt::format("{}", *s_Live.slotsTotal) : "-",
              m_State.departure ? fmt::format("(updated {})", m_State.departure->updatedUnix) : std::string("none"),
              m_State.safehouseCpdSinceFreeze, s_Live.caseStale, m_State.departure && m_State.departure->caseStale);
    });
}

void ItemOwnership::SaveState(const char* p_Why) {
    const std::filesystem::path s_Path = StatePath();

    if (s_Path.empty()) {
        Log("loadout: state not saved ({}): the mods folder is unknown", p_Why);
        return;
    }

    std::string s_Text;
    uint64_t s_Seq = 0;
    std::function<std::string()> s_SaveSection;

    {
        std::lock_guard s_Lock(m_Mutex);
        s_Text = m_State.FileText();
        s_Seq = ++m_SaveSeq;
        s_SaveSection = m_SaveSection;
    }

    // The other sections' lines (the random loadout's wall loans), without m_Mutex.
    if (s_SaveSection)
        s_Text += s_SaveSection();

    std::lock_guard s_FileLock(m_FileMutex);

    if (s_Seq < m_WrittenSeq)
        return; // a later save was written already

    if (!KeepUnreadFile(s_Path, p_Why))
        return;

    m_WrittenSeq = s_Seq;
    WriteStateFile(s_Path, s_Text, p_Why);
}

bool ItemOwnership::KeepUnreadFile(const std::filesystem::path& p_Path, const char* p_Why) {
    if (!m_FileUnread)
        return true;

    std::error_code s_Error;

    switch (fr::MoveUnreadAside(p_Path, s_Error)) {
        case fr::UnreadMove::Moved:
            Log("loadout: {} couldn't be loaded at the start, so it is kept as {} and a new one is written",
                p_Path.string(), fr::UnreadPath(p_Path).string());
            break;
        case fr::UnreadMove::Missing: break;
        case fr::UnreadMove::Failed:
            Log("loadout: state not saved ({}): {} couldn't be loaded at the start and couldn't be moved aside ({}), "
                "so it is left as it is; tried again at the next save",
                p_Why, p_Path.string(), s_Error.message());
            return false;
    }

    m_FileUnread = false;
    return true;
}

void ItemOwnership::WriteStateFile(const std::filesystem::path& p_Path, const std::string& p_Text, const char* p_Why) {
    std::filesystem::path s_Temp = p_Path;
    s_Temp += ".tmp";
    bool s_Written = false;
    {
        std::ofstream s_Out(s_Temp, std::ios::binary | std::ios::trunc);

        if (s_Out) {
            s_Out.write(p_Text.data(), static_cast<std::streamsize>(p_Text.size()));
            s_Out.close();
            s_Written = static_cast<bool>(s_Out);
        }
    }

    std::error_code s_Error;

    if (s_Written)
        std::filesystem::rename(s_Temp, p_Path, s_Error);

    if (!s_Written || s_Error) {
        std::filesystem::remove(s_Temp, s_Error);
        Log("loadout: could not write {} ({})", p_Path.string(), p_Why);
    }
}

void ItemOwnership::MarkCaseStale(const char* p_Why) noexcept {
    Contained(kTag, "marking the stored tool case", [&] {
        {
            std::lock_guard s_Lock(m_Mutex);

            if (!m_State.MarkCaseStale())
                return;
        }

        Log("loadout: {}: the stored tool case may go out of date; its tools are left alone at the exit until a CpdSet "
            "carries it again",
            p_Why);
        SaveState(p_Why);
    });
}

void ItemOwnership::MarkFileCaseStale() noexcept {
    Contained(kTag, "marking the state file's tool case", [&] {
        const std::filesystem::path s_Path = StatePath();
        std::error_code s_Error;

        if (s_Path.empty() || !std::filesystem::exists(s_Path, s_Error))
            return;

        std::lock_guard s_FileLock(m_FileMutex);
        const std::optional<std::string> s_Text = ReadStateFile(s_Path);

        if (!s_Text)
            return;

        const std::optional<std::string> s_Marked = fr::MarkFileCaseStale(*s_Text);

        if (!s_Marked)
            return;

        Log("loadout: the mod is off: the stored tool case may go out of date; its tools are left alone at the exit "
            "until a CpdSet carries it again");
        WriteStateFile(s_Path, *s_Marked, "the mod is off");
    });
}

// --- the item ledger -------------------------------------------------------------------

size_t ItemOwnership::LedgerOwn(const fr::Guid& p_Id) const {
    std::lock_guard s_Lock(m_Mutex);
    return m_Ledger.Own(p_Id);
}

size_t ItemOwnership::LedgerGiven(const fr::Guid& p_Id) const {
    std::lock_guard s_Lock(m_Mutex);
    return m_Ledger.Given(p_Id);
}

size_t ItemOwnership::LedgerGivenPending(const fr::Guid& p_Id) const {
    std::lock_guard s_Lock(m_Mutex);
    return m_Ledger.GivenPending(p_Id);
}

fr::LedgerDoubts ItemOwnership::LedgerDoubts(const fr::Guid& p_Id) const {
    std::lock_guard s_Lock(m_Mutex);
    return m_Ledger.Doubts(p_Id);
}

fr::OwnSources ItemOwnership::LedgerSources(const fr::Guid& p_Id) const {
    std::lock_guard s_Lock(m_Mutex);
    return m_Ledger.Sources(p_Id);
}

std::vector<fr::Guid> ItemOwnership::LedgerCarried() const {
    std::lock_guard s_Lock(m_Mutex);
    return m_Ledger.Carried();
}

std::vector<fr::Guid> ItemOwnership::LedgerTouched() const {
    std::lock_guard s_Lock(m_Mutex);
    return m_Ledger.Touched();
}

fr::LockpickCarry ItemOwnership::LedgerCarry(const std::function<bool(const fr::Guid&)>& p_IsKind) const {
    std::lock_guard s_Lock(m_Mutex);
    return m_Ledger.Carry(p_IsKind);
}

void ItemOwnership::LedgerExpect(const fr::Guid& p_Id, bool p_Given, fr::ListPush p_Push) {
    std::lock_guard s_Lock(m_Mutex);
    m_Ledger.Expect(p_Id, p_Given);
    // Should the game push it onto "Inventory items" while that still hands out, that copy is the mod's.
    m_Handout.ModCreate(p_Id, p_Push);
}

void ItemOwnership::LedgerRetract(const fr::Guid& p_Id, bool p_Given, fr::ListPush p_Push) {
    std::lock_guard s_Lock(m_Mutex);
    m_Ledger.Retract(p_Id, p_Given);
    m_Handout.ModRetract(p_Id, p_Push);
}

void ItemOwnership::SetLedgerHook(LedgerHook p_Hook) {
    std::lock_guard s_Lock(m_Mutex);
    m_LedgerHook = std::move(p_Hook);
}

// ItemPickedUp, ItemRemovedFromInventory, ItemDropped, ItemThrown in a mission (m_Mutex not held): the item ledger.
void ItemOwnership::LedgerEvent(fr::HeroItemEvent p_Event, uint32_t p_EventIndex, const std::string& p_Json,
                                uint64_t p_SceneGen) {
    const auto s_IdText = fr::JsonStringField(p_Json, "RepositoryId");
    const auto s_Id = s_IdText ? fr::ParseGuid(*s_IdText) : std::nullopt;

    if (!s_Id) {
        std::lock_guard s_Lock(m_Mutex);

        // One picked up, or one leaving that would have shown it was there: any id's count may be short.
        if (m_SceneGen == p_SceneGen)
            m_Ledger.Unread();

        return;
    }

    const double s_At = fr::JsonNumberField(p_Json, "Timestamp").value_or(0.0);
    // m_Mutex held. A scene load or clear since the caller's mission check: the event is the old scene's.
    const auto s_SameScene = [&] {
        if (m_SceneGen == p_SceneGen)
            return true;

        LogTo(fr::LogTopic::Loadout, "{}: ledger: event #{}: the scene changed before it was applied; dropped", kTag,
              p_EventIndex);
        return false;
    };
    LedgerHook s_Hook;
    {
        std::lock_guard s_Lock(m_Mutex);

        if (!s_SameScene())
            return;

        if (!m_LedgerHook) {
            m_Ledger.Event(p_Event, *s_Id, s_At);
            return;
        }

        s_Hook = m_LedgerHook;
    }

    // The hook (the free items' log lines) reads the carries before and after the event around the apply. Should
    // it fail before applying it, or skip it, the ledger still takes the event (once).
    fr::ApplyOnceAround(
        [&](const std::function<void()>& p_ApplyOnce) {
            s_Hook(p_Event, p_EventIndex, *s_Id, s_At, p_Json, p_ApplyOnce);
        },
        [&] {
            std::lock_guard s_Lock(m_Mutex);

            if (s_SameScene())
                m_Ledger.Event(p_Event, *s_Id, s_At);
        });
}

// --- the scene -------------------------------------------------------------------------

void ItemOwnership::OnSceneLoad(const std::string& p_Scene, const std::string& p_Type, const char* p_When) noexcept {
    Contained(kTag, "scene load", [&] {
        bool s_Save = false;
        {
            std::lock_guard s_Lock(m_Mutex);
            ++m_SceneGen;
            HandoutUnfinished(); // a load may come before the old scene's clear
            m_Freelancer.store(fr::IsFreelancerScene(p_Type), std::memory_order_relaxed);
            m_Mission = fr::IsFreelancerMission(p_Type, p_Scene);
            m_Safehouse = m_Freelancer.load(std::memory_order_relaxed) && !m_Mission;
            m_FrozenThisLoad = false;
            m_EmptyPlacementLogged = false;
            m_PurchasedSearched = false;
            m_Purchased.store(nullptr, std::memory_order_release);
            m_Ledger.Clear();
            m_PickupReady = false;
            m_PickupLate = false;
            m_PickupBriefcase.NewMission();
            m_PickupBriefcasePending.clear();
            m_ExcludedIds.clear();
            m_HandoutWatch.store(nullptr, std::memory_order_release);
            m_HandoutEntity = nullptr;
            m_Handout.Reset();
            m_HandoutModRemoved.clear();
            m_HandoutChecked = false;
            m_HandoutFoundLate = false;
            m_InventoryCpdThisScene = false;

            if (!m_RepoIdType.load(std::memory_order_relaxed) && Globals::TypeRegistry && *Globals::TypeRegistry)
                m_RepoIdType.store((*Globals::TypeRegistry)->GetTypeID(ZString("ZRepositoryID")),
                                   std::memory_order_release);

            if (!m_Mission)
                return;

            // The departure snapshot: frozen from the live state when the safehouse
            // sent a CpdSet since the last freeze (or there is none yet); a restart
            // keeps it, so it plans the same loadout.
            m_FrozenThisLoad = m_State.FreezeForMission();
            s_Save = m_FrozenThisLoad;

            if (m_FrozenThisLoad)
                LogTo(fr::LogTopic::Loadout,
                      "loadout: {}: departure snapshot frozen from the merged CPD (updated {} s ago)", p_When,
                      m_State.live.updatedUnix ? UnixNow() - m_State.live.updatedUnix : -1);
            else
                LogTo(fr::LogTopic::Loadout,
                      "loadout: {}: no safehouse CpdSet since the last freeze; the departure snapshot is kept (a "
                      "restart plans the same loadout)",
                      p_When);

            // (The item ledger counts 47's saved items as "Inventory items" hands them out: OnHandoutPin. The stored
            // InventoryItems is not counted: it may be stale.)
        }

        // Without m_Mutex (the save section is the random loadout's).
        if (s_Save)
            SaveState("departure frozen");
    });
}

void ItemOwnership::BuildPickupJudge(const char* p_When) noexcept {
    Contained(kTag, "pickup judge", [&] {
        uint64_t s_SceneGen = 0;
        {
            std::lock_guard s_Lock(m_Mutex);

            if (!m_Mission)
                return;

            if (!m_PickupOn.load(std::memory_order_relaxed) && !m_LabelsOn) {
                m_PickupLate = true; // built if either is switched on mid-mission
                return;
            }

            s_SceneGen = m_SceneGen;
        }

        BuildJudge(p_When, s_SceneGen);
    });
}

void ItemOwnership::OnLoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    Contained(kTag, "loading stage", [&] {
        if (!p_Context)
            return;

        // At the stages where the random loadout walks for its own entities.
        if (p_Stage != ESceneLoadingStage::eLoading_SceneAllocated &&
            p_Stage != ESceneLoadingStage::eLoading_SceneStarted &&
            p_Stage != ESceneLoadingStage::eLoading_SceneActivated &&
            p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
            return;

        HandoutFindList(p_Context, p_Stage);

        {
            std::lock_guard s_Lock(m_Mutex);

            if (!m_Mission || m_PurchasedSearched)
                return;
        }

        const uint64_t s_Ids[] = {fr::kPurchasedActionsId};
        std::vector<ZEntityType**> s_Found;

        if (!FindSetupBrickEntities(p_Context->m_aLoadedBricks, s_Ids, s_Found).empty())
            return; // tried again at the next stage

        std::lock_guard s_Lock(m_Mutex);

        if (!m_Mission || m_PurchasedSearched)
            return;

        m_PurchasedSearched = true;
        // One slot per id, null when the brick has no such entity.
        m_Purchased.store(s_Found[0], std::memory_order_release);

        // Once per scene (the walk succeeds once).
        if (!s_Found[0]) {
            m_Ledger.Unread(); // its sales go unseen
            LogTo(fr::LogTopic::Loadout,
                  "{}: \"Purchased item actions\" NOT FOUND (loading stage {}); the supplier's briefcase sales get no "
                  "notice this mission, and tools' copies can't be counted for certain",
                  kTag, static_cast<int>(p_Stage));
        }
        else {
            LogTo(fr::LogTopic::Loadout,
                  "{}: \"Purchased item actions\" found (loading stage {}); the supplier's briefcase sales are "
                  "watched as they are placed",
                  kTag, static_cast<int>(p_Stage));
        }
    });
}

void ItemOwnership::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        std::lock_guard s_Lock(m_Mutex);
        ++m_SceneGen;
        HandoutUnfinished();
        // The judge is the last mission's until the next load resets it: no labels from it in between.
        m_PickupReady = false;
        m_PickupLate = false;
        m_PickupBriefcase.NewMission();
        m_PickupBriefcasePending.clear();
        m_PurchasedSearched = false;
        m_Purchased.store(nullptr, std::memory_order_release);
        m_HandoutWatch.store(nullptr, std::memory_order_release);
        m_HandoutEntity = nullptr;
    });
}

void ItemOwnership::Tick(double p_GameSeconds) noexcept {
    Contained(kTag, "frame update", [&] {
        const char* s_SaveWhy = nullptr;
        bool s_Mission = false;
        {
            std::lock_guard s_Lock(m_Mutex);
            s_Mission = m_Mission;
            m_Ledger.Tick(p_GameSeconds);
            std::swap(s_SaveWhy, m_SavePending);
        }

        // The hand-out's heal, saved here (the pin hook may run inside another feature's CreateItem).
        if (s_SaveWhy)
            SaveState(s_SaveWhy);

        if (s_Mission)
            PickupBriefcaseTick();
    });
}

// --- the hand-out ----------------------------------------------------------------------------

ItemOwnership::HandoutProgress ItemOwnership::Handout() const {
    std::lock_guard s_Lock(m_Mutex);
    return {m_HandoutEntity != nullptr, m_Handout.done(), m_Handout.handedOut(), m_Handout.saved().size()};
}

bool ItemOwnership::HandoutChecked() const {
    std::lock_guard s_Lock(m_Mutex);
    return m_HandoutChecked;
}

void ItemOwnership::HandoutModRemoved(const fr::Guid& p_Id) {
    std::lock_guard s_Lock(m_Mutex);
    m_HandoutModRemoved.push_back(p_Id);
}

ZEntityType** ItemOwnership::HandoutListEntity() const {
    std::lock_guard s_Lock(m_Mutex);
    return m_HandoutEntity;
}

// Any Freelancer scene, at the stages the random loadout walks: evergreen_setup's "Inventory items", watched until its
// hand-out ends.
void ItemOwnership::HandoutFindList(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
    {
        std::lock_guard s_Lock(m_Mutex);

        if (!m_Freelancer.load(std::memory_order_relaxed) || m_HandoutEntity)
            return;
    }

    const uint64_t s_Ids[] = {kInventoryItemsId};
    std::vector<ZEntityType**> s_Found;
    const std::string s_Why = FindSetupBrickEntities(p_Context->m_aLoadedBricks, s_Ids, s_Found);

    if (!s_Why.empty() || s_Found.empty() || !s_Found[0]) {
        LogTo(fr::LogTopic::Loadout,
              "{}: hand-out: \"Inventory items\" not found at loading stage {} ({}); tried again", kTag,
              static_cast<int>(p_Stage), s_Why.empty() ? std::string("not in the loaded bricks") : s_Why);
        return;
    }

    std::lock_guard s_Lock(m_Mutex);

    if (m_HandoutEntity)
        return;

    m_HandoutEntity = s_Found[0];
    // The hand-out begins in eLoading_SceneActivated: a list found then or later may have handed out ids unseen.
    m_HandoutFoundLate =
        p_Stage != ESceneLoadingStage::eLoading_SceneAllocated && p_Stage != ESceneLoadingStage::eLoading_SceneStarted;

    if (!m_Handout.ended())
        m_HandoutWatch.store(s_Found[0], std::memory_order_release);

    LogTo(fr::LogTopic::Loadout, "{}: hand-out: \"Inventory items\" found at loading stage {}{}", kTag,
          static_cast<int>(p_Stage),
          m_HandoutFoundLate ? " (late: it may have handed out ids already; the stored InventoryItems is not healed)"
                             : "");
}

void ItemOwnership::OnHandoutPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept {
    ZEntityType** const s_List = m_HandoutWatch.load(std::memory_order_relaxed);

    if (!s_List || p_Entity.m_pObj != s_List ||
        (p_PinId != fr::kPinOnRepositoryId && p_PinId != fr::kPinOnDone && p_PinId != fr::kPinNoValue))
        return;

    Contained(kTag, "hand-out pin", [&] {
        std::optional<fr::Guid> s_Id;
        std::string s_Why;

        if (p_PinId == fr::kPinOnRepositoryId)
            s_Id = RepoIdPayload(p_Data, m_RepoIdType.load(std::memory_order_acquire), &s_Why);

        std::lock_guard s_Lock(m_Mutex);

        // A late pin of the old scene's list, after a new scene load: not this one's.
        if (m_HandoutWatch.load(std::memory_order_relaxed) != s_List)
            return;

        if (p_PinId != fr::kPinOnRepositoryId) {
            if (m_Handout.End(p_PinId == fr::kPinOnDone))
                HandoutEnded();
            return;
        }

        if (!s_Id) {
            m_Handout.Unreadable();
            LogTo(fr::LogTopic::Loadout, "{}: hand-out: OnRepositoryId payload unreadable ({}); not counted", kTag,
                  s_Why);
            return;
        }

        // A saved item: 47's own, whether or not its ItemPickedUp ever comes (it often does not).
        if (m_Handout.HandedOut(*s_Id) == fr::HandoutCopy::Saved && m_Mission)
            m_Ledger.HandedOut(*s_Id);
    });
}

// m_Mutex held: the list sent OnDone. The stored InventoryItems is made to match what it handed out (saved at the next
// Tick), unless HandoutHealBlock says not to.
void ItemOwnership::HandoutEnded() {
    m_HandoutWatch.store(nullptr, std::memory_order_release);
    const std::vector<fr::Guid>& s_Saved = m_Handout.saved();
    const size_t s_ModOwn = m_Handout.handedOut() - m_Handout.unreadable() - s_Saved.size();
    const std::string s_Given =
        fmt::format("OnDone: {} handed out: [{}]{}", s_Saved.size(), fr::CompactIds(s_Saved),
                    s_ModOwn ? fmt::format(" and {} of the mod's own creations (not saved items)", s_ModOwn) : "");
    const std::string s_Block = fr::HandoutHealBlock(m_Handout, m_HandoutFoundLate, m_InventoryCpdThisScene);

    if (!s_Block.empty()) {
        LogTo(fr::LogTopic::Loadout, "{}: hand-out: {}; the stored InventoryItems is not healed: {}", kTag, s_Given,
              s_Block);
        return;
    }

    m_HandoutChecked = true;
    const fr::InventoryHeal s_Heal = m_State.HealInventoryItems(s_Saved, m_HandoutModRemoved, m_Mission, UnixNow());
    const std::string s_Kept =
        s_Heal.kept.empty() ? std::string()
                            : fmt::format(", kept [{}] (the mod took it off the list; the save may still hold it)",
                                          fr::CompactIds(s_Heal.kept));

    if (!s_Heal.Changed()) {
        LogTo(fr::LogTopic::Loadout, "{}: hand-out: {}; the stored InventoryItems matches{}", kTag, s_Given, s_Kept);
        return;
    }

    LogTo(fr::LogTopic::Loadout,
          "{}: hand-out: {}; the stored InventoryItems is HEALED to match ({}): dropped [{}] (not handed out), added "
          "[{}]{}; the stored tool case may be out of date too, so its tools are left alone at the exit until a CpdSet "
          "carries it",
          kTag, s_Given,
          s_Heal.departure ? (s_Heal.live ? "the departure snapshot and the live list" : "the departure snapshot")
                           : "the live list",
          fr::CompactIds(s_Heal.dropped), fr::CompactIds(s_Heal.added), s_Kept);
    m_SavePending = "hand-out healed InventoryItems";
}

void ItemOwnership::HandoutUnfinished() {
    if (!m_HandoutEntity || m_Handout.ended())
        return;

    LogTo(fr::LogTopic::Loadout,
          "{}: hand-out: the scene ends with {} handed out: [{}]{}; the stored InventoryItems is not healed: {}", kTag,
          m_Handout.saved().size(), fr::CompactIds(m_Handout.saved()),
          m_Handout.unreadable() ? fmt::format(" and {} unreadable", m_Handout.unreadable()) : std::string(),
          fr::HandoutHealBlock(m_Handout, m_HandoutFoundLate, m_InventoryCpdThisScene));
    m_HandoutEntity = nullptr; // once
}

// --- events --------------------------------------------------------------------------------

void ItemOwnership::OnEventSent(uint32_t p_EventIndex, const EventText& p_Event) noexcept {
    Contained(kTag, "event", [&] { EventSent(p_EventIndex, p_Event); });
}

void ItemOwnership::EventSent(uint32_t p_EventIndex, const EventText& p_Event) {
    if (!m_Freelancer.load(std::memory_order_relaxed))
        return;

    EventNameOut s_Name {};

    if (SafeEventName(&p_Event.Event(), &s_Name))
        return;

    const std::string_view s_EventName = s_Name.name;
    const bool s_Cpd = s_EventName == "CpdSet";
    const bool s_Total = s_EventName == "GearSlotsTotal";
    const bool s_Used = s_EventName == "GearSlotsUsed";
    const bool s_Picked = s_EventName == "ItemPickedUp";
    const std::optional<fr::HeroItemEvent> s_ItemEvent = fr::ParseHeroItemEvent(s_EventName);

    if (!s_Cpd && !s_Total && !s_Used && !s_ItemEvent)
        return;

    const std::string s_Json(p_Event.JsonOrEmpty());

    if (s_ItemEvent) {
        bool s_Mission = false;
        uint64_t s_SceneGen = 0;
        {
            std::lock_guard s_Lock(m_Mutex);
            s_Mission = m_Mission;
            s_SceneGen = m_SceneGen;
        }

        if (!s_Mission)
            return;

        LedgerEvent(*s_ItemEvent, p_EventIndex, s_Json, s_SceneGen);

        if (!s_Picked)
            return;

        bool s_PickupOn = false;
        bool s_LabelsOn = false;
        {
            std::lock_guard s_Lock(m_Mutex);
            s_PickupOn = m_PickupOn.load(std::memory_order_relaxed);
            s_LabelsOn = m_LabelsOn;
        }

        if (s_PickupOn || s_LabelsOn)
            PickupLateBuild();

        JudgePickup(p_EventIndex, s_Json);
        NpcLabelKeyPickup(p_EventIndex, s_Json);
        return;
    }

    bool s_Save = false;
    const char* s_Why = "CpdSet";
    {
        std::lock_guard s_Lock(m_Mutex);

        if (s_Total || s_Used) {
            if (!m_Safehouse)
                return;

            const fr::OwnershipApply s_Apply = m_State.ApplyGearSlots(s_Total, s_Json, m_Safehouse, UnixNow());

            if (s_Apply.dirty) {
                const std::optional<int32_t>& s_Slot = s_Total ? m_State.live.slotsTotal : m_State.live.slotsUsed;
                LogTo(fr::LogTopic::Loadout, "loadout: {} {} (was {})", s_EventName, *s_Slot,
                      s_Apply.slotsWas ? fmt::format("{}", *s_Apply.slotsWas) : "not seen");
                s_Save = true;
                s_Why = s_Total ? "GearSlotsTotal" : "GearSlotsUsed";
            }
        }
        else {
            // CpdSet.
            const fr::OwnershipApply s_Apply = m_State.ApplyCpdSet(s_Json, m_Safehouse, UnixNow());

            if (!s_Apply.dirty)
                return;

            const fr::CpdMerge& s_Merge = s_Apply.merge;

            // The game's own InventoryItems this scene: the hand-out's heal leaves it be.
            if (std::any_of(s_Merge.lists.begin(), s_Merge.lists.end(),
                            [](const std::string& p_Entry) { return p_Entry.starts_with("InventoryItems "); }))
                m_InventoryCpdThisScene = true;

            std::string s_Lists;
            for (const std::string& s_List : s_Merge.lists)
                s_Lists += (s_Lists.empty() ? "" : ", ") + s_List;
            std::string s_Ints;
            for (const std::string& s_Int : s_Merge.ints)
                s_Ints += (s_Ints.empty() ? "" : ", ") + s_Int;

            LogTo(fr::LogTopic::Loadout, "loadout cpd #{} ({}): merged lists [{}], values [{}]{}", p_EventIndex,
                  m_Safehouse ? "safehouse" : "mission", s_Lists, s_Ints,
                  s_Merge.badIds ? fmt::format(", {} list entries not GUIDs", s_Merge.badIds) : std::string());

            // The departure's lists in full (ids; names are logged at the mission load).
            if (m_Safehouse) {
                for (const char* s_Key : {"InventoryItems", "TransientItems"}) {
                    const auto* s_Ids = m_State.live.List(s_Key);
                    if (!s_Ids ||
                        std::none_of(s_Merge.lists.begin(), s_Merge.lists.end(), [&](const std::string& p_Entry) {
                            return p_Entry.starts_with(std::string(s_Key) + " ");
                        }))
                        continue;

                    std::string s_Text;
                    for (const fr::Guid& s_Id : *s_Ids)
                        s_Text += (s_Text.empty() ? "" : ",") + fr::FormatGuid(s_Id);
                    LogTo(fr::LogTopic::Loadout, "loadout cpd #{}: {} = [{}]", p_EventIndex, s_Key, s_Text);
                }
            }

            s_Save = true;
        }
    }

    if (s_Save)
        SaveState(s_Why);
}

// --- pickup_notice -----------------------------------------------------------------------

// Switching a feature off keeps the mission's judge (the other feature, or this one switched back on, uses it; the
// random loadout's picks keep being excluded from it either way). Switched on in a mission whose load built none (both
// were off then), the judge is built at the first need on the game thread (PickupLateBuild).
void ItemOwnership::ConfigurePickupNotice(bool p_On) {
    std::lock_guard s_Lock(m_Mutex);
    m_PickupOn.store(p_On, std::memory_order_relaxed);
}

void ItemOwnership::ConfigureNpcLabels(bool p_On) {
    std::lock_guard s_Lock(m_Mutex);
    m_LabelsOn = p_On;
}

void ItemOwnership::SetPickupSink(PickupSink p_Sink) {
    std::lock_guard s_Lock(m_Mutex);
    m_PickupSink = std::move(p_Sink);
}

void ItemOwnership::SetNpcKeySightings(KeySightings p_Sightings) {
    std::lock_guard s_Lock(m_Mutex);
    m_KeySightings = std::move(p_Sightings);
}

void ItemOwnership::SetExcluded(Excluded p_Excluded) {
    std::lock_guard s_Lock(m_Mutex);
    m_Excluded = std::move(p_Excluded);
}

void ItemOwnership::Exclude(const fr::Guid& p_Id) {
    std::lock_guard s_Lock(m_Mutex);
    m_ExcludedIds.insert(p_Id);
    m_Pickup.Exclude(p_Id);
}

void ItemOwnership::SetOwnEntity(OwnEntity p_Own) {
    std::lock_guard s_Lock(m_Mutex);
    m_OwnEntity = std::move(p_Own);
}

void ItemOwnership::PickupLateBuild() {
    uint64_t s_SceneGen = 0;
    {
        std::lock_guard s_Lock(m_Mutex);

        if (!m_PickupLate || !m_Mission || m_PickupReady || !(m_PickupOn.load(std::memory_order_relaxed) || m_LabelsOn))
            return;

        m_PickupLate = false; // once: a failed build is logged and not retried this mission
        s_SceneGen = m_SceneGen;
    }

    BuildJudge("switched on mid-mission", s_SceneGen);
}

// The pro.repo items for the judge and for putting gear away; false, with p_Why, when pro.repo isn't ready or the scan
// faults.
bool ItemOwnership::RepoScan(std::vector<RepoLoadoutEntry>& p_Entries, std::string& p_Why) {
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

bool ItemOwnership::GearFactsOf(std::span<const fr::Guid> p_Ids, std::map<fr::Guid, GearItemFacts>& p_Out,
                                std::string& p_Why) {
    std::vector<RepoLoadoutEntry> s_Entries;

    if (!RepoScan(s_Entries, p_Why))
        return false;

    const std::set<fr::Guid> s_Asked(p_Ids.begin(), p_Ids.end());

    for (const RepoLoadoutEntry& s_Entry : s_Entries) {
        if (!s_Asked.contains(s_Entry.guid))
            continue;

        GearItemFacts s_Facts;
        s_Facts.name = s_Entry.title;
        s_Facts.storable = fr::PickupItemKeepable(PickupFactsOf(s_Entry));
        s_Facts.tool = fr::IsFreelancerTool(s_Entry.loseOnWounded == 1, s_Entry.icon, s_Entry.title);
        p_Out.insert_or_assign(s_Entry.guid, std::move(s_Facts));
    }

    return true;
}

// A mission's scene load, after the random loadout's: pro.repo's items and the CPD's owned lists (the departure's and
// the live state's, so an item used up or lent since still counts), and the mod's own items so far (SetExcluded: the
// packed items, the wall loans; Exclude: the free items' and the lockpick grant's given ids; the random loadout's
// picks are added as they are made).
void ItemOwnership::BuildJudge(const char* p_When, uint64_t p_SceneGen) {
    std::vector<RepoLoadoutEntry> s_Entries;
    std::string s_Why;
    const bool s_Scanned = RepoScan(s_Entries, s_Why);
    Excluded s_ExcludedSource;
    {
        std::lock_guard s_Lock(m_Mutex);
        s_ExcludedSource = m_Excluded;
    }

    // The mod's own items (the random loadout's), without m_Mutex.
    std::set<fr::Guid> s_Excluded;
    if (s_Scanned && s_ExcludedSource)
        s_ExcludedSource(s_Excluded);

    std::lock_guard s_Lock(m_Mutex);

    // A scene load or clear while pro.repo was scanned with m_Mutex released: this judge is the old scene's.
    if (m_SceneGen != p_SceneGen) {
        LogTo(fr::LogTopic::Loadout, "{}: pickup notice: {}: the scene changed while the judge was built; dropped",
              kTag, p_When);
        return;
    }

    m_LabelCarried.reset();
    m_GameNameTried.clear(); // the game names not found or faulted: one more try in this mission

    if (!s_Scanned) {
        LogTo(fr::LogTopic::Loadout, "pickup notice: {}: {}; {}", p_When, s_Why,
              fr::PickupJudgeLostText(m_PickupOn.load(std::memory_order_relaxed), m_LabelsOn));
        return;
    }

    std::vector<std::pair<fr::Guid, fr::PickupItemFacts>> s_Items;
    s_Items.reserve(s_Entries.size());
    size_t s_Keepable = 0;

    for (const RepoLoadoutEntry& s_Entry : s_Entries) {
        fr::PickupItemFacts s_Facts = PickupFactsOf(s_Entry);
        s_Keepable += fr::PickupItemKeepable(s_Facts) ? 1 : 0;
        s_Items.emplace_back(s_Entry.guid, std::move(s_Facts));
    }

    std::vector<fr::Guid> s_Owned;

    const fr::LoadoutState* s_Departure = m_State.departure ? &*m_State.departure : nullptr;

    for (const fr::LoadoutState* s_State : {static_cast<const fr::LoadoutState*>(&m_State.live), s_Departure}) {
        if (!s_State)
            continue;

        for (const char* s_Key : {"PersistentItems", "TransientItems", "InventoryItems", "AwardedItems"}) {
            if (const std::vector<fr::Guid>* s_List = s_State->List(s_Key))
                s_Owned.insert(s_Owned.end(), s_List->begin(), s_List->end());
        }
    }

    m_Pickup.Reset(std::move(s_Items), s_Owned);
    // Ids pushed by Exclude while the excluded source was read are kept too.
    s_Excluded.insert(m_ExcludedIds.begin(), m_ExcludedIds.end());
    size_t s_ExcludedCount = 0;

    for (const fr::Guid& s_Id : s_Excluded) {
        if (!s_Id.IsEmpty()) {
            m_Pickup.Exclude(s_Id);
            ++s_ExcludedCount;
        }
    }

    m_PickupReady = true;
    LogTo(fr::LogTopic::Loadout,
          "pickup notice: {}: {} pro.repo items ({} could be kept), {} owned ids listed, {} of the mod's own items "
          "excluded so far",
          p_When, s_Entries.size(), s_Keepable, s_Owned.size(), s_ExcludedCount);
}

// One ItemPickedUp in a mission (m_Mutex not held): a notice for an item the player could keep but does not own.
void ItemOwnership::JudgePickup(uint32_t p_EventIndex, const std::string& p_Json) {
    const auto s_IdText = fr::JsonStringField(p_Json, "RepositoryId");
    const auto s_Id = s_IdText ? fr::ParseGuid(*s_IdText) : std::nullopt;

    if (!s_Id)
        return;

    PickupSink s_Sink;
    fr::PickupJudgment s_Out;
    std::string s_What;
    {
        std::lock_guard s_Lock(m_Mutex);

        if (!m_Mission || !m_PickupOn.load(std::memory_order_relaxed) || !m_PickupReady)
            return;

        const auto s_NameField = fr::JsonStringField(p_Json, "ItemName");
        const std::string s_Name = s_NameField ? std::string(*s_NameField) : std::string();
        s_Out = m_Pickup.Judge(*s_Id, s_Name);
        s_What = fmt::format("ItemPickedUp #{} {} \"{}\"", p_EventIndex, *s_IdText, s_Name);

        // A purchased item placed this frame that reached 47 itself: this pickup is its notice, not the placing's.
        const auto s_Queued = std::find(m_PickupBriefcasePending.begin(), m_PickupBriefcasePending.end(), *s_Id);
        if (s_Queued != m_PickupBriefcasePending.end())
            m_PickupBriefcasePending.erase(s_Queued);

        if (s_Out.verdict != fr::PickupVerdict::Notice) {
            LogTo(fr::LogTopic::Loadout, "pickup notice: {}: {}; no notice", s_What,
                  fr::PickupVerdictName(s_Out.verdict));
            return;
        }

        if (m_PickupBriefcase.TakeOut(*s_Id)) {
            LogTo(fr::LogTopic::Loadout,
                  "pickup notice: {}: not yet owned, but noticed when the supplier put it into the briefcase; 47 took "
                  "it out: no second notice",
                  s_What);
            return;
        }

        s_Sink = m_PickupSink;
    }

    if (s_Sink)
        s_Sink(*s_Id, std::move(s_Out.notice), std::move(s_What));
}

// The supplier briefcase pin (m_Mutex held): each item entity once (and one item id once per Tick: the pin's entity ref
// may differ from the item's own pointer).
void ItemOwnership::PickupBriefcasePin(const fr::Guid& p_Id, ZEntityType** p_Entity) {
    if (!m_PickupBriefcase.NewDelivery(reinterpret_cast<uintptr_t>(p_Entity)))
        return;

    if (std::find(m_PickupBriefcasePending.begin(), m_PickupBriefcasePending.end(), p_Id) !=
        m_PickupBriefcasePending.end())
        return;

    m_PickupBriefcasePending.push_back(p_Id);
}

// Game thread, each Tick (m_Mutex not held): the purchased items placed since the last, judged as pickups under the
// game's names.
void ItemOwnership::PickupBriefcaseTick() {
    std::vector<fr::Guid> s_Pending;
    {
        std::lock_guard s_Lock(m_Mutex);

        if (m_PickupBriefcasePending.empty())
            return;

        s_Pending.swap(m_PickupBriefcasePending);

        if (!m_PickupOn.load(std::memory_order_relaxed))
            return; // switched off since
    }

    PickupLateBuild();

    for (const fr::Guid& s_Id : s_Pending) {
        PickupSink s_Sink;
        fr::PickupJudgment s_Out;
        std::string s_What;
        {
            std::lock_guard s_Lock(m_Mutex);

            if (!m_PickupReady) {
                LogTo(fr::LogTopic::Loadout,
                      "pickup notice: supplier briefcase {}: placed into the briefcase, but this mission has no judge; "
                      "no notice",
                      fr::FormatGuid(s_Id));
                continue;
            }

            ResolveGameNames(std::span<const fr::Guid>(&s_Id, 1));
            std::string s_Name; // the game's name when known, else pro.repo's
            if (const fr::PickupItemFacts* s_Facts = m_Pickup.Facts(s_Id))
                s_Name = s_Facts->display.empty() ? s_Facts->name : s_Facts->display;

            s_Out = m_Pickup.Judge(s_Id, s_Name);
            s_What = fmt::format("supplier briefcase {} \"{}\" (\"Purchased item actions\".Item)", fr::FormatGuid(s_Id),
                                 s_Name);

            if (s_Out.verdict != fr::PickupVerdict::Notice) {
                LogTo(fr::LogTopic::Loadout, "pickup notice: {}: {}; no notice", s_What,
                      fr::PickupVerdictName(s_Out.verdict));
                continue;
            }

            m_PickupBriefcase.Mark(s_Id);
            LogTo(fr::LogTopic::Loadout,
                  "pickup notice: {}: not yet owned; posted now ({} briefcase item(s) noticed and not yet taken out; "
                  "the take-out shows no second notice)",
                  s_What, m_PickupBriefcase.Marked());
            s_Sink = m_PickupSink;
        }

        if (s_Sink)
            s_Sink(s_Id, std::move(s_Out.notice), std::move(s_What));
    }
}

void ItemOwnership::OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept {
    if (p_PinId != fr::kPinItem || !p_Entity.m_pObj || p_Entity.m_pObj != m_Purchased.load(std::memory_order_relaxed))
        return;

    Contained(kTag, "supplier briefcase pin", [&] {
        EntityPayloadOut s_Payload {};

        const DWORD s_Fault = SafeEntityPayload(&p_Data, &s_Payload);
        OwnEntity s_Own;
        {
            std::lock_guard s_Lock(m_Mutex);

            if (!m_Mission)
                return;

            if (s_Fault) {
                m_Ledger.Unread();
                return;
            }

            // Not a failed read: nothing was placed, as far as it says.
            if (!s_Payload.entity) {
                if (!std::exchange(m_EmptyPlacementLogged, true))
                    LogTo(fr::LogTopic::Loadout,
                          "{}: \"Purchased item actions\".Item came without an item (logged once per mission)", kTag);
                return;
            }

            s_Own = m_OwnEntity;
        }

        // The mod's own briefcase or pocket item (the random loadout's job), without m_Mutex.
        if (s_Own && s_Own(s_Payload.entity))
            return;

        ItemOut s_Info {};

        const bool s_Read = !SafeItem(s_Payload.entity, &s_Info) && s_Info.hasId;
        std::lock_guard s_Lock(m_Mutex);

        if (!m_Mission)
            return;

        if (!s_Read) {
            m_Ledger.Unread();
            return;
        }

        fr::Guid s_Id;
        std::memcpy(&s_Id, s_Info.id, sizeof(s_Id));
        m_Ledger.SupplierBriefcase(s_Id);

        if (m_PickupOn.load(std::memory_order_relaxed))
            PickupBriefcasePin(s_Id, s_Payload.entity);
    });
}

// --- npc_item_labels ---------------------------------------------------------------------------

std::optional<fr::NpcLabelReply> ItemOwnership::NpcLabelLines(std::span<const fr::Guid> p_Items, bool p_Keys,
                                                              bool p_All, bool p_NewWalk) {
    PickupLateBuild();
    std::lock_guard s_Lock(m_Mutex);

    if (!m_Mission || !m_PickupReady)
        return std::nullopt;

    // Once per walk: the ledger's ids, folded by name, for all of the walk's actors.
    if (p_NewWalk || !m_LabelCarried)
        m_LabelCarried = m_Pickup.CarriedSet(m_Ledger.Carried());

    ResolveGameNames(p_Items);

    fr::NpcLabelReply s_Reply;
    s_Reply.label = fr::JudgeNpcItemsCarrying(m_Pickup, p_Items, *m_LabelCarried, p_Keys, p_All);
    s_Reply.repoItems = m_Pickup.ItemCount();
    s_Reply.ownedIds = m_Pickup.OwnedIdCount();
    s_Reply.carried = m_LabelCarried->ids.size();
    return s_Reply;
}

// The game's name of each item (m_Mutex held, game thread): its Name_LOC looked up through the game's text lookup,
// given to the judge for the labels. A found name, or no Name_LOC, is kept for the session; a lookup that found
// nothing or faulted is tried again once in the next mission (m_GameNameTried, cleared by BuildJudge). Each attempt is
// logged.
void ItemOwnership::ResolveGameNames(std::span<const fr::Guid> p_Items) {
    for (const fr::Guid& s_Id : p_Items) {
        const fr::PickupItemFacts* s_Facts = m_Pickup.Facts(s_Id);

        if (!s_Facts || !s_Facts->display.empty())
            continue;

        auto s_It = m_GameNames.find(s_Id);

        if (s_It == m_GameNames.end()) {
            if (m_GameNameTried.contains(s_Id))
                continue; // not found or faulted this mission: pro.repo's name until the next

            if (s_Facts->nameLoc.empty()) {
                s_It = m_GameNames.emplace(s_Id, std::string()).first;
                LogTo(fr::LogTopic::Loadout,
                      "npc labels: game name of {} \"{}\": pro.repo has no Name_LOC; the label uses pro.repo's name",
                      fr::FormatGuid(s_Id), s_Facts->name);
            }
            else {
                const UiTextResult s_Text = LookUpUiText(s_Facts->nameLoc);

                if (s_Text.outcome == UiTextOutcome::NoInstance) {
                    if (!m_GameNameWaitLogged) {
                        m_GameNameWaitLogged = true;
                        LogTo(fr::LogTopic::Loadout,
                              "npc labels: game names: no Globals::UIText yet; pro.repo's names until there is one");
                    }

                    continue; // again at the next walk
                }

                if (s_Text.outcome == UiTextOutcome::Unavailable) {
                    m_GameNameTried.insert(s_Id);

                    if (!m_GameNameUnavailableLogged) {
                        m_GameNameUnavailableLogged = true;
                        LogTo(fr::LogTopic::Loadout,
                              "npc labels: game names: the UI text lookup is unavailable (its hook's original "
                              "function is null, or an earlier lookup faulted); the labels use pro.repo's names");
                    }

                    continue; // tried again next mission
                }

                if (s_Text.outcome != UiTextOutcome::Found) {
                    m_GameNameTried.insert(s_Id);
                    LogTo(fr::LogTopic::Loadout,
                          "npc labels: game name of {} \"{}\": Name_LOC \"{}\" (hash {:08X} upper-case, then "
                          "as-is) {}; the label uses pro.repo's name (tried again next mission)",
                          fr::FormatGuid(s_Id), s_Facts->name, s_Facts->nameLoc, s_Text.hash,
                          UiTextOutcomeText(s_Text));
                    continue;
                }

                s_It = m_GameNames.emplace(s_Id, s_Text.text).first;
                LogTo(fr::LogTopic::Loadout,
                      "npc labels: game name of {} \"{}\": Name_LOC \"{}\" (hash {:08X}, {} key) -> \"{}\"",
                      fr::FormatGuid(s_Id), s_Facts->name, s_Facts->nameLoc, s_Text.hash,
                      s_Text.upper ? "upper-case" : "as-is", s_Text.text);
            }
        }

        if (!s_It->second.empty())
            m_Pickup.SetDisplay(s_Id, s_It->second);
    }
}

std::string ItemOwnership::NpcItemName(const fr::Guid& p_Id) {
    std::lock_guard s_Lock(m_Mutex);
    const fr::PickupItemFacts* s_Facts = m_PickupReady ? m_Pickup.Facts(p_Id) : nullptr;
    return s_Facts ? s_Facts->name : std::string();
}

// ItemPickedUp of a key while the labels are on (m_Mutex not held): which NPCs the labels saw carrying it (for keys
// the level holds outside the NPCs' inventories).
void ItemOwnership::NpcLabelKeyPickup(uint32_t p_EventIndex, const std::string& p_Json) {
    const auto s_IdText = fr::JsonStringField(p_Json, "RepositoryId");
    const auto s_Id = s_IdText ? fr::ParseGuid(*s_IdText) : std::nullopt;

    if (!s_Id)
        return;

    KeySightings s_Sightings;
    std::string s_RepoName;
    std::string s_LabelName;
    {
        std::lock_guard s_Lock(m_Mutex);

        if (!m_Mission || !m_LabelsOn || !m_PickupReady)
            return;

        const fr::PickupItemFacts* s_Facts = m_Pickup.Facts(*s_Id);

        if (!s_Facts || !s_Facts->key)
            return;

        s_RepoName = s_Facts->name;
        s_LabelName = s_Facts->display.empty() ? s_Facts->name : s_Facts->display;
        s_Sightings = m_KeySightings;
    }

    const auto s_Name = fr::JsonStringField(p_Json, "ItemName");
    // The labels' sightings, without m_Mutex.
    const std::string s_Seen = s_Sightings ? s_Sightings(*s_Id) : std::string();
    LogTo(fr::LogTopic::Loadout,
          "npc labels: 47 picked up key {} \"{}\" (ItemPickedUp #{}, pro.repo \"{}\", label name \"{}\"); NPCs seen "
          "carrying it this mission: {}",
          fr::FormatGuid(*s_Id), s_Name ? *s_Name : "", p_EventIndex, s_RepoName, s_LabelName,
          s_Seen.empty() ? "none" : s_Seen);
}
