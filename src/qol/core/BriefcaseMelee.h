#pragma once

// Pure logic of long melee weapons in a briefcase (long_melee_briefcase; glue in qol/mod/BriefcaseMeleeLists.cpp).
//
// Why 47 can take the croquet mallet out of a briefcase but never put it back: Freelancer packs it in one because it
// is a large item that fits no pocket (pro.repo: ItemSize ITEMSIZE_LARGE, HolsterAbility eCanNotBeHolstered;
// with holster_long_melee on, eHolsterTemporarilyOnly, and a packed mallet starts on his back instead), and taking an
// item out (the briefcase's Interaction_Retrieve) has no item check. Putting one in (Interaction_Conceal, with the
// HandHasItem condition) refuses any item that holds a keyword of the briefcase's UnconcealableItems entity,
// a plain ZEntity that every ZKeywordEntity under it registers its keyword on (the game files:
// prop_container_suitcase_base.entitytemplate, which every suitcase and briefcase runtime template is built from).
// That list holds 19 keywords: the 14 long melee weapons in kLongMeleeKeywords (the mallet's runtime template,
// prop_melee_croquet_mallet_a_runtime, gives its item art ITEM_WOODENPADDLE), plus ITEM_SUITCASE,
// ITEM_REMOTE_DETONATOR, ITEM_HEROCAMERA, ITEM_RADIO and STATE_FIRE, which stay banned (a case inside a case among
// them). pro.repo cannot take a template keyword away, so this is not a repository edit like the holsterable mace's.
//
// With the setting on, each briefcase's ban list stops holding the 14: in the game's keyword manager
// (ZGameKeywordManager::m_HolderToKeywordMap, holder -> THashSet<int32_t> of keyword ids) each node holding one of
// their ids is overwritten in place with the id of ITEM_SUITCASE, which the list already holds. No allocation, and
// no node moves: an edited node stays chained in the bucket of the id it held. Why the suitcase id, though up to 14
// nodes then hold it (the THashSet semantics in the SDK's Glacier/THashSet.h and THashMap.h, which the game shares):
//  - Lookups hash the key and walk that one bucket comparing values. A melee id is no longer found; the suitcase id
//    is found at its own node, as before; an edited node in another bucket is skipped by every other key.
//  - Insert looks the key up first, so the game never adds a second copy of anything itself; a melee keyword
//    registered again gets a new node, which the next pass edits.
//  - Erase walks the key's bucket and unlinks the first match. Erasing a melee id finds nothing (a no-op);
//    erasing the suitcase id unlinks its real node, and edited copies may keep ITEM_SUITCASE banned, which it is
//    meant to be.
//  - A rehash re-buckets nodes by their current value, so copies share the suitcase bucket: lookups stay right,
//    and the nodes moved, so the restore leaves them alone (below).
//  - Clear and teardown walk every chain and free the arrays whatever the values (int32_t has no destructor).
//  - Code that maps a holder's ids to other tables (m_KeywordToHolderMap, m_KeywordDelegateMap) meets an id this
//    holder is already registered under. An id no keyword has would be safe in the set too, but those tables
//    would then be asked about a key they never held.
// A briefcase's list is told from the other holders of these keywords by also holding ITEM_SUITCASE and
// ITEM_REMOTE_DETONATOR: the weapons' item art holds no ITEM_SUITCASE, and the small containers' lists (flower
// bouquet, small leather bag; prop_container_small_base: the same list less ITEM_REMOTE_DETONATOR and
// ITEM_HEROCAMERA) hold no remote detonator, so they keep these weapons out. Detonators and the ICA modular
// remote's lists hold no melee keyword.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// The long melee weapons the briefcase's UnconcealableItems list bans (keyword texts as the keyword templates
// register them; ITEM_WOODENPADDLE is the croquet mallet's and the wooden paddle's).
inline constexpr std::array<std::string_view, 14> kLongMeleeKeywords = {
    "ITEM_WOODENPADDLE", "ITEM_KATANA",        "ITEM_BASEBALLBAT",  "ITEM_BASEBALLBAT_CLOWN", "ITEM_BATTLEAXE",
    "ITEM_MAORI_PADDLE", "ITEM_SHOVEL",        "ITEM_RAKE",         "ITEM_GOLFCLUB",          "ITEM_LONG_SWORD",
    "ITEM_DIDGERIDOO",   "ITEM_DRIFTWOOD_LOG", "ITEM_BRANDINGIRON", "ITEM_VIKING_AXE_A"};
inline constexpr std::string_view kSuitcaseKeyword = "ITEM_SUITCASE";
inline constexpr std::string_view kRemoteDetonatorKeyword = "ITEM_REMOTE_DETONATOR";

// One registered keyword: its id and text, as the keyword manager holds them.
struct KeywordName {
    int32_t id = 0;
    std::string text;
};

// The ids of the keywords that matter to a briefcase's ban list. A text may be registered under more than one id.
struct BriefcaseBanIds {
    std::vector<int32_t> melee; // any of kLongMeleeKeywords
    std::vector<int32_t> suitcase;
    std::vector<int32_t> detonator;

    // At least one melee keyword, the suitcase and the remote detonator have an id.
    bool Complete() const;
};

// The ids of the long melee keywords, ITEM_SUITCASE and ITEM_REMOTE_DETONATOR (texts compared in any case), each
// list in ascending order without repeats.
BriefcaseBanIds FindBriefcaseBanIds(const std::vector<KeywordName>& names);

// The edit for one keyword holder, from its ids in node order: the index of each node holding a melee id, and the
// id to write into them (the first suitcase id the holder holds). No nodes when the holder is not a briefcase's ban
// list: it must hold a melee id, a suitcase id and a remote detonator id.
struct BanListEdit {
    std::vector<size_t> nodes;
    int32_t replacement = 0;
};

BanListEdit PlanBanListEdit(const std::vector<int32_t>& holderIds, const BriefcaseBanIds& ban);

// Where a THashSet keeps its nodes: its buckets array, its nodes array and the bucket count.
struct HashSetLayout {
    uintptr_t buckets = 0;
    uintptr_t nodes = 0;
    uint32_t bucketCount = 0;

    bool operator==(const HashSetLayout&) const = default;
};

// One edited node, at a later walk: put the melee id back only while the set still keeps its nodes where they were
// (a rehash moves them, and the edited node then sits in another bucket) and the node still holds what this wrote.
bool ShouldRestoreBanNode(const HashSetLayout& now, const HashSetLayout& edited, int32_t current, int32_t written);

} // namespace fr
