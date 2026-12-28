// Putting gear away after missions (see GearReturn.h). Engine reads and pin signals go through guarded steps (Guard.h).

#include "GearReturn.h"

#include "EngineText.h" // FaultText
#include "EntityWalk.h" // FindSetupBrickEntities
#include "EventName.h"  // SafeEventName
#include "EventText.h"
#include "InventoryList.h"
#include "LoadoutState.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "PinIds.h"
#include "Scene.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string_view>
#include <utility>

namespace {

constexpr std::string_view kTag = "gear return";

// The lists' entities, by fr::GearList.
constexpr std::array<uint64_t, 3> kListIds {kPersistentItemsId, kTransientItemsId, kInventoryItemsId};
constexpr std::array<const char*, 3> kListNames {"\"Persistent items\"", "\"Transient items\"", "\"Inventory items\""};

constexpr size_t Index(fr::GearList p_List) {
    return static_cast<size_t>(p_List);
}

constexpr fr::GearList HomeList(fr::GearHome p_Home) {
    return p_Home == fr::GearHome::Case ? fr::GearList::Case : fr::GearList::Wall;
}

const char* HomeName(fr::GearHome p_Home) {
    switch (p_Home) {
        case fr::GearHome::Wall: return "wall";
        case fr::GearHome::Case: return "tool case";
        case fr::GearHome::None: return "none";
    }
    return "?";
}

// Why a case item is unsure, each cause.
std::string UnsureText(const fr::GearItem& p_Item, bool p_CaseStale) {
    const fr::LedgerDoubts& s_Doubts = p_Item.doubts;
    std::string s_Text;
    const auto s_Add = [&](bool p_On, const char* p_Why) {
        if (p_On)
            s_Text += fmt::format("; {}", p_Why);
    };

    s_Add(p_CaseStale,
          "the stored tool case may be out of date (the mod was off or paused, the save changed while it was away, "
          "or this mission's hand-out couldn't be checked)");
    s_Add(p_Item.briefcase, "delivered in a briefcase, where the item events don't see it");
    s_Add(s_Doubts.supplierBriefcase, "the supplier put one in a briefcase");
    s_Add(s_Doubts.bareRemoval, "one left the inventory without a drop or throw (in a briefcase, or used up)");
    s_Add(s_Doubts.extraRemoval, "more left 47 than were seen to reach him");
    s_Add(s_Doubts.pickup, "a pickup may be a second copy, not its delivery's own");
    s_Add(s_Doubts.given, "the mod gave a free one too");
    s_Add(s_Doubts.failedCreate, "a delivery of it failed");
    s_Add(s_Doubts.unread, "an item event or a supplier's placement couldn't be read or watched");
    return s_Text;
}

std::string FactsText(const fr::GearFacts& p_Facts, const fr::GearItem& p_Item, bool p_CaseStale) {
    return fmt::format("home {}; at departure {} packed, {} on the wall, {} in the tool case{}; 47 has {} by the item "
                       "events, which {} it reach him{}{}{}{}",
                       HomeName(p_Facts.home), p_Facts.packed, p_Facts.wall, p_Facts.inCase,
                       p_Item.lentCase ? " besides the lent one" : "", p_Facts.carried,
                       p_Facts.touched ? "saw" : "didn't see", p_Facts.lentWall ? "; lent from the wall" : "",
                       p_Facts.twinOwned ? "; its twin is home" : "", p_Facts.excluded ? "; kept out of the save" : "",
                       p_Facts.unsure || p_Facts.caseUnsure ? UnsureText(p_Item, p_CaseStale) : std::string());
}

std::string PlanText(const fr::GearPlan& p_Plan) {
    if (!p_Plan.act)
        return fmt::format("left alone ({})", p_Plan.why);

    return fmt::format("one {}, {} ({})", p_Plan.list == fr::GearHome::Case ? "in the tool case" : "on the wall",
                       p_Plan.trim ? fmt::format("{} in the loadout", p_Plan.keep)
                                   : std::string("the loadout as the game saves it"),
                       p_Plan.why);
}

} // namespace

// --- configuration ---------------------------------------------------------------------------

void GearReturn::Configure(fr::PutAway p_Mode) {
    std::lock_guard s_Lock(m_Mutex);
    m_Mode = p_Mode;
}

void GearReturn::SetLoadoutFactsSource(LoadoutFactsSource p_Source) {
    std::lock_guard s_Lock(m_Mutex);
    m_Source = std::move(p_Source);
}

bool GearReturn::HasPlan(const fr::Guid& p_Id) const {
    std::lock_guard s_Lock(m_Mutex);
    return std::any_of(m_Items.begin(), m_Items.end(), [&](const Item& p_Item) { return p_Item.id == p_Id; });
}

// --- the scene -------------------------------------------------------------------------------

void GearReturn::OnSceneLoad(const std::string& p_Scene, const std::string& p_Type) noexcept {
    Contained(kTag, "scene load", [&] {
        std::lock_guard s_Lock(m_Mutex);
        Forget("a new scene loads"); // a load may come before the old scene's clear
        m_Mission.store(fr::IsFreelancerMission(p_Type, p_Scene), std::memory_order_relaxed);
    });
}

// A clear may also come after the next scene's load, so the mission flag stays: that load set it.
void GearReturn::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        std::lock_guard s_Lock(m_Mutex);
        Forget("the scene goes");
    });
}

void GearReturn::Forget(const char* p_When) {
    const bool s_Unchecked = m_ExitSeen && !m_SaveSeen && !m_Items.empty();
    const size_t s_Items = m_Items.size();

    m_RoundsOn.store(false, std::memory_order_relaxed);
    ++m_SceneGen;
    m_Lists.fill(nullptr);
    m_ExitSeen = false;
    m_SaveSeen = false;
    m_Items.clear();

    // Last: nothing that throws leaves the old scene's entities behind.
    if (s_Unchecked)
        LogTo(fr::LogTopic::Loadout,
              "{}: {} with no save since the exit; {} planned item(s) not checked, after {} exit and {} frame round(s)",
              kTag, p_When, s_Items, m_ExitRounds, m_FrameRounds);
}

void GearReturn::OnLoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    Contained(kTag, "loading stage", [&] { LoadingStage(p_Context, p_Stage); });
}

void GearReturn::LoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
    if (!p_Context || !m_Mission.load(std::memory_order_relaxed))
        return;

    // At the stages where ItemOwnership and the random loadout look for their entities.
    if (p_Stage != ESceneLoadingStage::eLoading_SceneAllocated &&
        p_Stage != ESceneLoadingStage::eLoading_SceneStarted &&
        p_Stage != ESceneLoadingStage::eLoading_SceneActivated && p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
        return;

    uint64_t s_Gen = 0;
    {
        std::lock_guard s_Lock(m_Mutex);

        if (std::find(m_Lists.begin(), m_Lists.end(), nullptr) == m_Lists.end())
            return;

        s_Gen = m_SceneGen;
    }

    std::vector<ZEntityType**> s_Found;
    std::string s_Missing = FindSetupBrickEntities(p_Context->m_aLoadedBricks, kListIds, s_Found);

    if (s_Missing.empty()) {
        for (size_t i = 0; i < kListIds.size(); ++i) {
            if (!s_Found[i])
                s_Missing += fmt::format("{}{}", s_Missing.empty() ? "no " : ", ", kListNames[i]);
        }

        std::lock_guard s_Lock(m_Mutex);

        if (m_SceneGen != s_Gen)
            return;

        std::copy(s_Found.begin(), s_Found.end(), m_Lists.begin());
    }

    LogTo(fr::LogTopic::Loadout, "{}: loading stage {}: {}", kTag, static_cast<int>(p_Stage),
          s_Missing.empty()
              ? std::string("the wall, tool case and loadout lists are found")
              : fmt::format("the lists are not all found ({}); tried again at the next stage", s_Missing));
}

// --- events ----------------------------------------------------------------------------------

void GearReturn::OnEventSent(uint32_t p_EventIndex, const EventText& p_Event) noexcept {
    Contained(kTag, "event", [&] { EventSent(p_EventIndex, p_Event); });
}

void GearReturn::EventSent(uint32_t p_EventIndex, const EventText& p_Event) {
    if (!m_Mission.load(std::memory_order_relaxed))
        return;

    EventNameOut s_Name {};

    if (SafeEventName(&p_Event.Event(), &s_Name))
        return;

    const std::string_view s_EventName = s_Name.name;

    // Not "...OrWounded": a wounded exit keeps the game's own losses.
    if (s_EventName == "EvergreenExitTriggered") {
        Exit(p_EventIndex);
        return;
    }

    if (s_EventName != "CpdSet")
        return;

    {
        std::lock_guard s_Lock(m_Mutex);

        if (!m_ExitSeen || m_SaveSeen)
            return;
    }

    SaveCheck(p_EventIndex, std::string(p_Event.JsonOrEmpty()));
}

void GearReturn::Exit(uint32_t p_EventIndex) {
    fr::PutAway s_Mode = fr::PutAway::Owned;
    LoadoutFactsSource s_Source;
    uint64_t s_Gen = 0;
    ListEntities s_Lists {};
    {
        std::lock_guard s_Lock(m_Mutex);

        if (m_ExitSeen)
            return;

        m_ExitSeen = true;
        s_Mode = m_Mode;
        s_Source = m_Source;
        s_Gen = m_SceneGen;
        s_Lists = m_Lists;
    }

    // Everything the plans need is asked for without m_Mutex. The loadout's part is complete although the edition
    // hasn't seen this event yet: its requests and pickups all came with earlier frames and events.
    const GearLoadoutFacts s_Loadout = s_Source ? s_Source() : GearLoadoutFacts {};
    std::optional<fr::LoadoutState> s_Departure;
    m_Ownership.ReadState([&](const fr::LoadoutState&, const std::optional<fr::LoadoutState>& p_Departure) {
        s_Departure = p_Departure;
    });

    if (!s_Departure) {
        LogTo(fr::LogTopic::Loadout, "{} (#{} EvergreenExitTriggered): no departure snapshot; nothing is planned", kTag,
              p_EventIndex);
        return;
    }

    // Then neither the stored lists nor what 47 brought are known to be right.
    if (!m_Ownership.HandoutChecked())
        s_Departure->caseStale = true;

    // By id, so twins are planned in the same order every time.
    std::map<fr::Guid, fr::GearItem> s_ById;
    std::map<fr::Guid, ItemOwnership::GearItemFacts> s_RepoFacts;

    // With the setting off only the lent weapons can move, and the departure's wall says where they belong.
    if (s_Mode != fr::PutAway::Off) {
        const std::vector<fr::Guid> s_Touched = m_Ownership.LedgerTouched();

        for (const fr::Guid& s_Id : s_Touched)
            s_ById[s_Id].touched = true;

        std::string s_Why;

        if (!s_Touched.empty() && !m_Ownership.GearFactsOf(s_Touched, s_RepoFacts, s_Why))
            LogTo(fr::LogTopic::Loadout,
                  "{} (#{} EvergreenExitTriggered): {}; only items the wall or the tool case had at departure have a "
                  "home",
                  kTag, p_EventIndex, s_Why);
    }

    for (const GearLoadoutFacts::Lent& s_Lent : s_Loadout.wall) {
        s_ById[s_Lent.id].lentWall = true;
        s_RepoFacts.try_emplace(s_Lent.id, ItemOwnership::GearItemFacts {s_Lent.name});
    }

    if (s_ById.empty()) {
        LogTo(fr::LogTopic::Loadout, "{} (#{} EvergreenExitTriggered): no item to put away", kTag, p_EventIndex);
        return;
    }

    for (const GearLoadoutFacts::Lent& s_Lent : s_Loadout.inCase) {
        if (const auto s_It = s_ById.find(s_Lent.id); s_It != s_ById.end()) {
            s_It->second.lentCase = true;
            s_RepoFacts.try_emplace(s_Lent.id, ItemOwnership::GearItemFacts {s_Lent.name});
        }
    }

    for (const fr::Guid& s_Id : s_Loadout.briefcase) {
        if (const auto s_It = s_ById.find(s_Id); s_It != s_ById.end())
            s_It->second.briefcase = true;
    }

    for (const fr::Guid& s_Id : s_Loadout.excluded) {
        if (const auto s_It = s_ById.find(s_Id); s_It != s_ById.end())
            s_It->second.excluded = true;
    }

    std::vector<fr::GearItem> s_Asked;
    s_Asked.reserve(s_ById.size());

    for (auto& [s_Id, s_Item] : s_ById) {
        s_Item.id = s_Id;
        s_Item.carried = m_Ownership.LedgerOwn(s_Id);
        s_Item.doubts = m_Ownership.LedgerDoubts(s_Id);

        if (const auto s_It = s_RepoFacts.find(s_Id); s_It != s_RepoFacts.end()) {
            s_Item.storable = s_It->second.storable;
            s_Item.tool = s_It->second.tool;
        }

        s_Asked.push_back(s_Item);
    }

    std::optional<std::vector<fr::GearItemPlan>> s_Plans = fr::PlanGearItems(s_Mode, *s_Departure, s_Asked);

    if (!s_Plans) {
        LogTo(
            fr::LogTopic::Loadout,
            "{} (#{} EvergreenExitTriggered): the departure snapshot lacks the wall or the loadout; nothing is planned",
            kTag, p_EventIndex);
        return;
    }

    if (!s_Departure->List("TransientItems"))
        LogTo(fr::LogTopic::Loadout,
              "{} (#{} EvergreenExitTriggered): the departure snapshot lacks the tool case; tools are left alone", kTag,
              p_EventIndex);

    std::vector<Item> s_Items;

    for (size_t i = 0; i < s_Plans->size(); ++i) {
        fr::GearItemPlan& s_Planned = (*s_Plans)[i];

        if (s_Planned.plan.act && (!s_Lists[Index(HomeList(s_Planned.plan.list))] ||
                                   (s_Planned.plan.trim && !s_Lists[Index(fr::GearList::Loadout)]))) {
            s_Planned.plan = {};
            s_Planned.plan.why = "a list it needs was not found in this mission";
        }

        const auto s_Facts = s_RepoFacts.find(s_Planned.id);
        const std::string s_Name = s_Facts == s_RepoFacts.end() ? std::string("?") : s_Facts->second.name;

        LogTo(fr::LogTopic::Loadout, "{} (#{} EvergreenExitTriggered): \"{}\" ({}): {}: {}", kTag, p_EventIndex, s_Name,
              fr::FormatGuid(s_Planned.id), FactsText(s_Planned.facts, s_Asked[i], s_Departure->caseStale),
              PlanText(s_Planned.plan));

        if (s_Planned.plan.act)
            s_Items.push_back({s_Planned.id, s_Name, s_Planned.plan});
    }

    if (s_Items.empty())
        return;

    const bool s_GameThread = m_GameThread.load(std::memory_order_relaxed) == std::this_thread::get_id();
    const size_t s_Count = s_Items.size();
    {
        std::lock_guard s_Lock(m_Mutex);

        // Off the game thread, the scene or the save may have come meanwhile.
        if (m_SceneGen != s_Gen || m_SaveSeen) {
            LogTo(fr::LogTopic::Loadout, "{}: {} before the plans were made; nothing is sent", kTag,
                  m_SceneGen != s_Gen ? "the scene went" : "the save came");
            return;
        }

        m_Items = std::move(s_Items);
        m_Seconds = 0;
        m_SecondsSinceRound = kExitRoundEverySeconds; // the first frame round at the next frame
        m_TicksSinceRound = 0;
        m_ExitRounds = 0;
        m_FrameRounds = 0;
        m_RoundsOn.store(true, std::memory_order_relaxed);
    }

    LogTo(fr::LogTopic::Loadout,
          "{}: {} item(s) to put away: a round of signals {}, then one at the next frame and every {:.1f} s (or {} "
          "frames) until the mission's save, at most {}",
          kTag, s_Count, s_GameThread ? "now" : "is not sent now (the event is not on the game thread)",
          kExitRoundEverySeconds, kExitRoundEveryTicks, kExitRoundMax);

    if (s_GameThread)
        SendRound(true);
}

// The mission's save: the first CpdSet with InventoryItems after the exit.
void GearReturn::SaveCheck(uint32_t p_EventIndex, const std::string& p_Json) {
    fr::LoadoutState s_Saved; // only this CpdSet's lists
    fr::MergeCpdSet(s_Saved, p_Json);
    const std::vector<fr::Guid>* const s_Loadout = s_Saved.List("InventoryItems");

    if (!s_Loadout)
        return;

    std::vector<Item> s_Items;
    double s_Seconds = 0;
    size_t s_ExitRounds = 0;
    size_t s_FrameRounds = 0;
    {
        std::lock_guard s_Lock(m_Mutex);

        if (!m_ExitSeen || m_SaveSeen)
            return;

        m_SaveSeen = true;
        m_RoundsOn.store(false, std::memory_order_relaxed);
        s_Items = m_Items; // m_Items stays for HasPlan: the edition checks this event after this
        s_Seconds = m_Seconds;
        s_ExitRounds = m_ExitRounds;
        s_FrameRounds = m_FrameRounds;
    }

    if (s_Items.empty())
        return;

    // A home list this save leaves out is unchanged, so the live state (this CpdSet already merged) has its count.
    fr::LoadoutState s_Live;
    m_Ownership.ReadState(
        [&](const fr::LoadoutState& p_Live, const std::optional<fr::LoadoutState>&) { s_Live = p_Live; });

    for (const Item& s_Item : s_Items) {
        const char* const s_Key = s_Item.plan.list == fr::GearHome::Case ? "TransientItems" : "PersistentItems";
        const std::vector<fr::Guid>* s_Home = s_Saved.List(s_Key);
        const bool s_InSave = s_Home != nullptr;

        if (!s_Home)
            s_Home = s_Live.List(s_Key);

        const std::optional<size_t> s_HomeCount =
            s_Home ? std::optional<size_t>(fr::CountOf(s_Home, s_Item.id)) : std::nullopt;
        const size_t s_LoadoutCount = fr::CountOf(s_Loadout, s_Item.id);

        LogTo(fr::LogTopic::Loadout,
              "{} check (CpdSet #{}, {:.1f} s after the exit, {} exit and {} frame round(s)): \"{}\" ({}): {} {}{} "
              "(wanted 1), InventoryItems {} (wanted {}): {}",
              kTag, p_EventIndex, s_Seconds, fr::GearRoundSignals(s_Item.plan, true).empty() ? 0 : s_ExitRounds,
              s_FrameRounds, s_Item.name, fr::FormatGuid(s_Item.id), s_Key,
              s_HomeCount ? fmt::format("{}", *s_HomeCount) : std::string("unknown"),
              s_InSave ? "" : " by the live state (not in this CpdSet)", s_LoadoutCount,
              s_Item.plan.trim ? fmt::format("{}", s_Item.plan.keep) : std::string("any"),
              fr::GearVerdictText(fr::JudgeGearSave(s_Item.plan, s_HomeCount, s_LoadoutCount)));
    }
}

// --- the rounds ------------------------------------------------------------------------------

void GearReturn::Tick(double p_GameSeconds) noexcept {
    m_GameThread.store(std::this_thread::get_id(), std::memory_order_relaxed);

    if (!m_RoundsOn.load(std::memory_order_relaxed))
        return;

    Contained(kTag, "frame update", [&] {
        {
            std::lock_guard s_Lock(m_Mutex);
            const double s_Seconds = p_GameSeconds > 0 ? p_GameSeconds : 0;
            m_Seconds += s_Seconds;
            m_SecondsSinceRound += s_Seconds;
            ++m_TicksSinceRound;

            if (m_SecondsSinceRound < kExitRoundEverySeconds && m_TicksSinceRound < kExitRoundEveryTicks)
                return;

            m_SecondsSinceRound = 0;
            m_TicksSinceRound = 0;

            if (m_FrameRounds >= kExitRoundMax) {
                m_RoundsOn.store(false, std::memory_order_relaxed);
                LogTo(fr::LogTopic::Loadout, "{}: stopped after {} frame rounds and {:.1f} s with no save yet", kTag,
                      m_FrameRounds, m_Seconds);
                return;
            }
        }

        SendRound(false);
    });
}

// One round for every planned item, on the game thread.
//
// A signal runs the game's own code at once, and that may raise events and pins that come back into this mod on this
// thread, also from inside the exit event's detour (p_ExitRound). That is safe because:
// - no lock of this mod is taken here but m_Mutex, and it is not held across a signal. The features called before this
//   one for the exit event have returned, so they hold none for it either. Should the event have been raised from
//   inside an engine call that FreeItems or RandomLoadout makes under its lock, this thread owns that lock, and theirs
//   and ItemOwnership's are recursive;
// - the exit, the plans and the counts are stored before the first signal: a nested exit event is ignored, and a nested
//   save is checked against them and ends the round after the item at hand;
// - the round works on copies, and each signal first checks that the scene, which owns the entities, is still there.
void GearReturn::SendRound(bool p_ExitRound) {
    std::vector<Item> s_Items;
    ListEntities s_Lists {};
    uint64_t s_Gen = 0;
    size_t s_Round = 0;
    double s_At = 0;
    {
        std::lock_guard s_Lock(m_Mutex);

        if (!m_RoundsOn.load(std::memory_order_relaxed))
            return;

        s_Items = m_Items;
        s_Lists = m_Lists;
        s_Gen = m_SceneGen;
        s_Round = p_ExitRound ? ++m_ExitRounds : ++m_FrameRounds;
        s_At = m_Seconds;
    }

    for (const Item& s_Item : s_Items) {
        if (!m_RoundsOn.load(std::memory_order_relaxed))
            return;

        fr::SendGearRound(s_Item.plan, p_ExitRound, [&](fr::GearList p_List, bool p_Push) {
            {
                std::lock_guard s_Lock(m_Mutex);

                if (m_SceneGen != s_Gen)
                    return false;
            }

            const RepoIdSignal s_Signal {s_Lists[Index(p_List)],
                                         p_Push ? fr::kPinPushRepositoryId : fr::kPinRemoveRepositoryId, s_Item.id};
            uint32_t s_Code = 0;
            {
                // The free items' save guard watches "Inventory items" alone.
                std::optional<OwnListSignal> s_Own;

                if (p_List == fr::GearList::Loadout)
                    s_Own.emplace();

                s_Code = SafeSignalRepoId(&s_Signal);
            }

            if (s_Round <= 2 || s_Code)
                LogTo(fr::LogTopic::Loadout, "{}: {} round {} at {:.1f} s: \"{}\" ({}): {} {}: {}", kTag,
                      p_ExitRound ? "exit" : "frame", s_Round, s_At, s_Item.name, fr::FormatGuid(s_Item.id),
                      kListNames[Index(p_List)], p_Push ? "PushRepositoryId" : "RemoveRepositoryId",
                      s_Code ? FaultText(s_Code) : "sent");

            return s_Code == 0;
        });
    }
}
