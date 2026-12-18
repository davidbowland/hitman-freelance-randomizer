#pragma once

// Pure logic of the croquet mallet in a briefcase (croquet_mallet_briefcase; glue in
// mod/BriefcaseMalletLists.cpp).
//
// Why 47 can take the mallet out of a briefcase but never put it back: Freelancer packs it in one because it is a
// large item 47 cannot holster (pro.repo: ItemSize ITEMSIZE_LARGE, HolsterAbility eCanNotBeHolstered), and taking an
// item out (the briefcase's Interaction_Retrieve) has no item check. Putting one in (Interaction_Conceal, with the
// HandHasItem condition) refuses any item that holds a keyword of the briefcase's UnconcealableItems entity, a
// plain ZEntity that every ZKeywordEntity under it registers its keyword on (the game files:
// prop_container_suitcase_base.entitytemplate, which every suitcase and briefcase runtime template is built from).
// That list bans ITEM_WOODENPADDLE among others (ITEM_KATANA, ITEM_BASEBALLBAT, ITEM_GOLFCLUB, ITEM_SHOVEL,
// ITEM_SUITCASE, ITEM_REMOTE_DETONATOR, ...), and the mallet's runtime template
// (prop_melee_croquet_mallet_a_runtime) gives its item art the ITEM_WOODENPADDLE keyword. Only the Wooden Paddle
// carries that keyword too. pro.repo cannot take a template keyword away, so this is not a repository edit like the
// holsterable mace's.
//
// With the setting on, each briefcase's ban list stops holding ITEM_WOODENPADDLE: in the game's keyword manager
// (ZGameKeywordManager::m_HolderToKeywordMap, holder -> THashSet<int32_t> of keyword ids) the list's node holding
// the paddle's id is overwritten in place with the id of ITEM_SUITCASE, which the list already holds (no allocation,
// and the list's meaning is otherwise unchanged). A lookup for the paddle's id walks its bucket and no longer finds
// it. A briefcase's list is told from the other holders of ITEM_WOODENPADDLE by also holding ITEM_SUITCASE and
// ITEM_REMOTE_DETONATOR: the mallet and the paddle hold no ITEM_SUITCASE, and the small containers' lists (flower
// bouquet, small leather bag; prop_container_small_base) ban no remote detonator, so they keep the mallet out.
// The Wooden Paddle fits in a briefcase too: the game bans both with the one keyword.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

inline constexpr std::string_view kWoodenPaddleKeyword = "ITEM_WOODENPADDLE";
inline constexpr std::string_view kSuitcaseKeyword = "ITEM_SUITCASE";
inline constexpr std::string_view kRemoteDetonatorKeyword = "ITEM_REMOTE_DETONATOR";

// One registered keyword: its id and text, as the keyword manager holds them.
struct KeywordName {
    int32_t id = 0;
    std::string text;
};

// The ids of the three keywords that mark a briefcase's ban list. A text may be registered under more than one id.
struct BriefcaseBanIds {
    std::vector<int32_t> paddle;
    std::vector<int32_t> suitcase;
    std::vector<int32_t> detonator;

    // Every one of the three has an id.
    bool Complete() const;
};

// The ids of ITEM_WOODENPADDLE, ITEM_SUITCASE and ITEM_REMOTE_DETONATOR (texts compared in any case), each list in
// ascending order without repeats.
BriefcaseBanIds FindBriefcaseBanIds(const std::vector<KeywordName>& names);

// The edit for one keyword holder, from its ids in node order: the index of each node holding a paddle id, and the
// id to write into them (the first suitcase id the holder holds). No nodes when the holder is not a briefcase's ban
// list: it must hold a paddle id, a suitcase id and a remote detonator id.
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

// One edited node, at a later walk: put the paddle id back only while the set still keeps its nodes where they were
// (a rehash moves them, and the edited node then sits in another bucket) and the node still holds what this wrote.
bool ShouldRestoreBanNode(const HashSetLayout& now, const HashSetLayout& edited, int32_t current, int32_t written);

} // namespace fr
