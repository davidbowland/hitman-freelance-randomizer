// Long melee weapons in a briefcase (see BriefcaseMeleeLists.h). Raw-pointer steps follow the guard pattern in
// Guard.h.

#include "BriefcaseMeleeLists.h"

#include "EngineText.h"
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"

#include <Globals.h>

#include <Glacier/ZGameKeywordManager.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <memory>
#include <string>

namespace {

constexpr double kFirstPassSeconds = 1.0;
constexpr double kPassIntervalSeconds = 5.0;

constexpr size_t kMaxKeywordNames = 8'192;
constexpr size_t kMaxMapNodes = 400'000;   // nodes one map walk visits at most
constexpr uint32_t kMaxBuckets = 1u << 22; // a bucket count above this is implausible
constexpr size_t kKeywordChars = 100;
constexpr size_t kMaxFilterIds = 8;  // ids a holder scan looks for
constexpr size_t kMaxHolders = 256;  // holders a scan returns
constexpr size_t kMaxHolderIds = 64; // ids read per holder (a briefcase's ban list holds about 20)

// Every node of a THashMap / THashSet (buckets of node indices, each node chaining to the next), visiting
// p_Visit(node). False when the walk was cut short (implausible bucket count, too many nodes).
template <class TInfo, class TVisit>
bool WalkNodes(const TInfo& p_Info, TVisit&& p_Visit) {
    if (p_Info.m_nBuckets > kMaxBuckets)
        return false;

    size_t s_Steps = 0;

    for (uint32_t b = 0; b < p_Info.m_nBuckets; ++b) {
        uint32_t s_Index = p_Info.m_pBuckets[b];

        while (s_Index != UINT32_MAX) {
            if (++s_Steps > kMaxMapNodes)
                return false;

            const auto& s_Node = p_Info.m_pNodes[s_Index];
            p_Visit(s_Node);
            s_Index = static_cast<uint32_t>(s_Node.m_iNext);
        }
    }

    return true;
}

// --- The keyword manager's names (id -> text) ---

struct KeywordNamesOut {
    bool noManager;
    bool capped;
    uint32_t count;
    struct Entry {
        int32_t id;
        char text[kKeywordChars];
    } entries[kMaxKeywordNames];
};

__declspec(noinline) void KeywordNamesOf(KeywordNamesOut* p_Out) {
    const ZGameKeywordManager* s_Manager = Globals::GameKeywordManager;

    if (!s_Manager) {
        p_Out->noManager = true;
        return;
    }

    p_Out->capped = !WalkNodes(s_Manager->m_KeywordIDtoStringMap.m_info, [p_Out](const auto& p_Node) {
        if (p_Out->count >= kMaxKeywordNames) {
            p_Out->capped = true;
            return;
        }

        KeywordNamesOut::Entry& s_Entry = p_Out->entries[p_Out->count++];
        s_Entry.id = p_Node.m_data.first;
        const ZString& s_Text = p_Node.m_data.second;
        const size_t s_Length = std::min<size_t>(s_Text.size(), sizeof(s_Entry.text) - 1);

        if (s_Length > 0)
            std::memcpy(s_Entry.text, s_Text.c_str(), s_Length);

        s_Entry.text[s_Length] = '\0';
    }) || p_Out->capped;
}

__declspec(noinline) DWORD SafeKeywordNames(KeywordNamesOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        KeywordNamesOf(p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// --- The holders (m_HolderToKeywordMap) holding any of a few ids, with their nodes ---

struct HolderFilter {
    uint32_t count;
    int32_t ids[kMaxFilterIds];
};

struct HolderScanOut {
    bool noManager;
    bool capped;      // more matching holders than kMaxHolders, or a walk cut short
    uint32_t scanned; // holders looked at
    uint32_t count;
    struct Holder {
        uintptr_t holder;
        uintptr_t buckets;
        uintptr_t nodes;
        uint32_t bucketCount;
        uint32_t idCount;
        bool idsCapped;
        int32_t ids[kMaxHolderIds];
        uintptr_t nodeData[kMaxHolderIds]; // where each id is stored
    } entries[kMaxHolders];
};

bool InFilter(const HolderFilter* p_Filter, int32_t p_Id) {
    for (uint32_t i = 0; i < p_Filter->count; ++i)
        if (p_Filter->ids[i] == p_Id)
            return true;

    return false;
}

__declspec(noinline) void HolderScanOf(const HolderFilter* p_Filter, HolderScanOut* p_Out) {
    const ZGameKeywordManager* s_Manager = Globals::GameKeywordManager;

    if (!s_Manager) {
        p_Out->noManager = true;
        return;
    }

    const bool s_Whole = WalkNodes(s_Manager->m_HolderToKeywordMap.m_info, [p_Filter, p_Out](const auto& p_Node) {
        ++p_Out->scanned;
        const auto& s_Set = p_Node.m_data.second.m_info;
        bool s_Match = false;

        if (!WalkNodes(s_Set, [p_Filter, &s_Match](const auto& p_SetNode) {
                s_Match = s_Match || InFilter(p_Filter, p_SetNode.m_data);
            })) {
            p_Out->capped = true;
            return;
        }

        if (!s_Match)
            return;

        if (p_Out->count >= kMaxHolders) {
            p_Out->capped = true;
            return;
        }

        HolderScanOut::Holder& s_Holder = p_Out->entries[p_Out->count++];
        s_Holder.holder = reinterpret_cast<uintptr_t>(p_Node.m_data.first.m_pObj);
        s_Holder.buckets = reinterpret_cast<uintptr_t>(s_Set.m_pBuckets);
        s_Holder.nodes = reinterpret_cast<uintptr_t>(s_Set.m_pNodes);
        s_Holder.bucketCount = s_Set.m_nBuckets;
        WalkNodes(s_Set, [&s_Holder](const auto& p_SetNode) {
            if (s_Holder.idCount >= kMaxHolderIds) {
                s_Holder.idsCapped = true;
                return;
            }

            s_Holder.ids[s_Holder.idCount] = p_SetNode.m_data;
            s_Holder.nodeData[s_Holder.idCount] = reinterpret_cast<uintptr_t>(&p_SetNode.m_data);
            ++s_Holder.idCount;
        });
    });

    p_Out->capped = p_Out->capped || !s_Whole;
}

__declspec(noinline) DWORD SafeHolderScan(const HolderFilter* p_Filter, HolderScanOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        HolderScanOf(p_Filter, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

HolderFilter FilterOf(const std::vector<int32_t>& p_Ids) {
    HolderFilter s_Filter {};

    for (const int32_t s_Id : p_Ids)
        if (s_Filter.count < kMaxFilterIds)
            s_Filter.ids[s_Filter.count++] = s_Id;

    return s_Filter;
}

std::string IdList(const std::vector<int32_t>& p_Ids) {
    std::string s_Out;

    for (const int32_t s_Id : p_Ids)
        s_Out += (s_Out.empty() ? "" : ", ") + std::to_string(s_Id);

    return "[" + s_Out + "]";
}

fr::HashSetLayout LayoutOf(const HolderScanOut::Holder& p_Holder) {
    return {p_Holder.buckets, p_Holder.nodes, p_Holder.bucketCount};
}

} // namespace

void BriefcaseMeleeLists::OnLoadingStage(ESceneLoadingStage p_Stage, bool p_Freelancer) noexcept {
    if (p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
        return;

    m_Armed = m_On && p_Freelancer;
    m_Clock = 0.0;
    m_NextPass = kFirstPassSeconds;
    m_Passes = 0;
    m_IdsRead = false;
    m_LoggedNoIds = false;

    // Edits the last scene's clear did not put back (Restore forgets them either way, so only a scene that ended
    // without a clear leaves any). They are dropped, not restored: by eLoading_ScenePlaying the old scene's ban lists
    // are destroyed, and a holder and node re-found at a recorded address now belong to this scene's sets, where
    // writing an old melee id back would corrupt a list this never edited.
    if (!m_Edits.empty()) {
        LogTo(fr::LogTopic::Weapons,
              "long melee briefcase: scene start: {} edit(s) from the last scene dropped, not put back",
              m_Edits.size());
        m_Edits.clear();
    }

    if (!m_On && p_Freelancer)
        LogTo(fr::LogTopic::Weapons, "long melee briefcase: off; briefcases left vanilla");
}

void BriefcaseMeleeLists::Tick(double p_Seconds) noexcept {
    if (!m_Armed)
        return;

    m_Clock += std::max(0.0, p_Seconds);

    if (m_Clock < m_NextPass)
        return;

    m_NextPass = m_Clock + kPassIntervalSeconds;

    try {
        Pass(m_Passes == 0 ? "scene start" : "new briefcases");
    }
    catch (const std::exception& e) {
        Log("long melee briefcase: pass failed: {}", e.what());
    }
    catch (...) {
        Log("long melee briefcase: pass failed: unknown exception");
    }

    ++m_Passes;
}

// The ban keywords' ids, read once per scene (the keyword manager registers them as the scene's templates load).
bool BriefcaseMeleeLists::EnsureIds() {
    if (m_IdsRead)
        return true;

    auto s_Out = std::make_unique<KeywordNamesOut>();
    std::memset(s_Out.get(), 0, sizeof(KeywordNamesOut));
    std::string s_Why;

    if (const DWORD s_Code = SafeKeywordNames(s_Out.get()))
        s_Why = fmt::format("reading the keyword manager {}", FaultText(s_Code));
    else if (s_Out->noManager)
        s_Why = "no keyword manager";

    if (s_Why.empty()) {
        std::vector<fr::KeywordName> s_Names;
        s_Names.reserve(s_Out->count);

        for (uint32_t i = 0; i < s_Out->count; ++i)
            s_Names.push_back({s_Out->entries[i].id, s_Out->entries[i].text});

        m_Ban = fr::FindBriefcaseBanIds(s_Names);

        if (m_Ban.Complete()) {
            m_IdsRead = true;
            LogTo(fr::LogTopic::Weapons,
                  "long melee briefcase: keyword manager: {} keyword(s){}; long melee keyword ids {}, {} {}, {} {}",
                  s_Out->count, s_Out->capped ? " (capped)" : "", IdList(m_Ban.melee), fr::kSuitcaseKeyword,
                  IdList(m_Ban.suitcase), fr::kRemoteDetonatorKeyword, IdList(m_Ban.detonator));
            return true;
        }

        s_Why = fmt::format("{} of {} keyword(s) (long melee {}, suitcase {}, remote detonator {})",
                            "the ban keywords are not all registered", s_Out->count, IdList(m_Ban.melee),
                            IdList(m_Ban.suitcase), IdList(m_Ban.detonator));
    }

    if (!m_LoggedNoIds) {
        m_LoggedNoIds = true;
        LogTo(fr::LogTopic::Weapons, "long melee briefcase: {}; nothing changed yet", s_Why);
    }

    return false;
}

void BriefcaseMeleeLists::Pass(const char* p_When) {
    if (!EnsureIds())
        return;

    // The holders of ITEM_REMOTE_DETONATOR: every briefcase's ban list and the few detonators, where the holders of
    // the melee keywords include every bat, shovel, rake and golf club prop in the level.
    const HolderFilter s_Filter = FilterOf(m_Ban.detonator);
    auto s_Out = std::make_unique<HolderScanOut>();
    std::memset(s_Out.get(), 0, sizeof(HolderScanOut));

    if (const DWORD s_Code = SafeHolderScan(&s_Filter, s_Out.get())) {
        LogTo(fr::LogTopic::Weapons, "long melee briefcase: {}: walking the keyword holders {}; nothing changed",
              p_When, FaultText(s_Code));
        return;
    }

    if (s_Out->noManager)
        return;

    size_t s_Lists = 0;
    size_t s_Others = 0;
    size_t s_Failed = 0;
    std::string s_Detail;

    for (uint32_t i = 0; i < s_Out->count; ++i) {
        const HolderScanOut::Holder& s_Holder = s_Out->entries[i];
        const std::vector<int32_t> s_Ids(s_Holder.ids, s_Holder.ids + s_Holder.idCount);
        const fr::BanListEdit s_Plan = fr::PlanBanListEdit(s_Ids, m_Ban);

        if (s_Plan.nodes.empty()) {
            ++s_Others;
            continue;
        }

        size_t s_Written = 0;

        for (const size_t s_Node : s_Plan.nodes) {
            if (WriteEngineBytes(s_Holder.nodeData[s_Node], &s_Plan.replacement, sizeof(s_Plan.replacement))) {
                ++s_Failed;
                continue;
            }

            // A list the game reallocated where an edited one was can put a new melee node at an address already
            // recorded: the latest write's record replaces the earlier one, so each node is put back once, as it
            // was before this wrote it.
            const Edit s_Edit {s_Holder.holder, LayoutOf(s_Holder), s_Holder.nodeData[s_Node], s_Ids[s_Node],
                               s_Plan.replacement};
            const auto s_Known = std::find_if(m_Edits.begin(), m_Edits.end(),
                                              [&s_Edit](const Edit& p_Edit) { return p_Edit.node == s_Edit.node; });

            if (s_Known == m_Edits.end())
                m_Edits.push_back(s_Edit);
            else
                *s_Known = s_Edit;

            ++s_Written;
        }

        if (s_Written == 0)
            continue;

        ++s_Lists;

        if (s_Detail.size() < 600)
            s_Detail += fmt::format("{}0x{:X} ({} keyword(s){})", s_Detail.empty() ? "" : "; ", s_Holder.holder,
                                    s_Holder.idCount, s_Holder.idsCapped ? ", capped" : "");
    }

    // The line to look for in game: once it names a briefcase, 47 should be able to put a long melee weapon (the
    // croquet mallet, a katana, a baseball bat, ...) in it.
    if (s_Lists > 0 || s_Failed > 0 || m_Passes == 0)
        LogTo(fr::LogTopic::Weapons,
              "long melee briefcase: {}: {} briefcase ban list(s) no longer hold the long melee keywords ({} node(s) "
              "edited this mission){}; {} other holder(s) of {} left alone (detonators, lists edited before); {} "
              "holder(s) scanned{}{}",
              p_When, s_Lists, m_Edits.size(), s_Detail.empty() ? std::string() : fmt::format(": {}", s_Detail),
              s_Others, fr::kRemoteDetonatorKeyword, s_Out->scanned, s_Out->capped ? " (scan capped)" : "",
              s_Failed ? fmt::format(", {} write(s) FAULTED", s_Failed) : std::string());
}

void BriefcaseMeleeLists::Restore(const char* p_When) noexcept {
    m_Armed = false;

    if (m_Edits.empty())
        return;

    try {
        // The edited lists are found the way Pass found them, among the holders of ITEM_REMOTE_DETONATOR (the
        // holders of ITEM_SUITCASE include every suitcase prop in the level, enough to pass the scan's cap).
        const HolderFilter s_Filter = FilterOf(m_Ban.detonator);
        auto s_Out = std::make_unique<HolderScanOut>();
        std::memset(s_Out.get(), 0, sizeof(HolderScanOut));
        size_t s_Restored = 0;
        size_t s_Failed = 0;
        const DWORD s_Code = SafeHolderScan(&s_Filter, s_Out.get());

        if (s_Code)
            Log("long melee briefcase: {}: walking the keyword holders {}; nothing put back", p_When,
                FaultText(s_Code));
        else
            for (const Edit& s_Edit : m_Edits)
                for (uint32_t i = 0; i < s_Out->count; ++i) {
                    const HolderScanOut::Holder& s_Holder = s_Out->entries[i];

                    if (s_Holder.holder != s_Edit.holder)
                        continue;

                    for (uint32_t n = 0; n < s_Holder.idCount; ++n) {
                        if (s_Holder.nodeData[n] != s_Edit.node ||
                            !fr::ShouldRestoreBanNode(LayoutOf(s_Holder), s_Edit.layout, s_Holder.ids[n],
                                                      s_Edit.written))
                            continue;

                        if (WriteEngineBytes(s_Edit.node, &s_Edit.vanilla, sizeof(s_Edit.vanilla)))
                            ++s_Failed;
                        else
                            ++s_Restored;
                    }
                }

        const size_t s_Done = s_Restored + s_Failed;
        const size_t s_Left = m_Edits.size() > s_Done ? m_Edits.size() - s_Done : 0;
        LogTo(fr::LogTopic::Weapons, "long melee briefcase: {}: {} of {} edited node(s) put back{}{}", p_When,
              s_Restored, m_Edits.size(),
              s_Left ? fmt::format(", {} gone or changed since (left alone)", s_Left) : std::string(),
              s_Failed ? fmt::format(", {} write(s) faulted", s_Failed) : std::string());

        // Diagnostics for whether the game drops a keyword holder only when its set empties (an edited list's
        // copies of the suitcase id may outlive its unregistering): every holder entry in the map, counted by the
        // scan above (before the writes) and by one that matches nothing (after them). One line per restore.
        const HolderFilter s_None {};
        auto s_After = std::make_unique<HolderScanOut>();
        std::memset(s_After.get(), 0, sizeof(HolderScanOut));
        const DWORD s_AfterCode = SafeHolderScan(&s_None, s_After.get());
        LogTo(fr::LogTopic::Weapons,
              "long melee briefcase: {}: holder check: {} edit(s) restored, {} not found; {} holder(s) in the "
              "keyword manager before the restore{}, {} after{}",
              p_When, s_Restored, s_Left, s_Code ? std::string("?") : std::to_string(s_Out->scanned),
              !s_Code && s_Out->capped ? " (capped)" : "",
              s_AfterCode ? std::string("?") : std::to_string(s_After->scanned),
              !s_AfterCode && s_After->capped ? " (capped)" : "");
    }
    catch (const std::exception& e) {
        Log("long melee briefcase: {}: restore failed: {}", p_When, e.what());
    }
    catch (...) {
        Log("long melee briefcase: {}: restore failed: unknown exception", p_When);
    }

    m_Edits.clear();
}
