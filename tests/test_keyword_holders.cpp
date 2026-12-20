#include "doctest.h"

#include "KeywordHolders.h"

#include <array>
#include <cstdint>
#include <memory>

using fr::keywords::HolderTally;

namespace {

constexpr int32_t kHat = 7;
constexpr int32_t kTarget = 9;

// Stand-ins for engine entities: only their addresses are compared.
std::array<int, 400> g_Crowd {};

const void* Npc(size_t p_Index) {
    return &g_Crowd[p_Index];
}

// Walks p_Count holders of p_Keyword, crowd members p_First onward, as the read does; false once the tally says stop.
bool WalkHolders(HolderTally& p_Tally, int32_t p_Keyword, size_t p_First, size_t p_Count) {
    const int s_Index = p_Tally.KeywordIndex(p_Keyword);

    for (size_t i = 0; i < p_Count; ++i) {
        if (!p_Tally.Visit(static_cast<size_t>(s_Index), Npc(p_First + i)))
            return false;
    }

    return true;
}

} // namespace

TEST_CASE("a keyword with hundreds of holders still finds the suspects among them") {
    // The showdown seen in game: HAT 121 holders, TARGET 276; four suspects, one of them past the 64th holder.
    auto s_Tally = std::make_unique<HolderTally>();
    s_Tally->AddKeyword(kHat);
    s_Tally->AddKeyword(kTarget);
    s_Tally->AddEntity(Npc(3));   // holds the hat, early in the set
    s_Tally->AddEntity(Npc(100)); // holds the hat, late in the set
    s_Tally->AddEntity(Npc(250)); // holds only the target keyword, near the end
    s_Tally->AddEntity(Npc(399)); // holds neither

    CHECK(WalkHolders(*s_Tally, kHat, 0, 121));
    CHECK(WalkHolders(*s_Tally, kTarget, 0, 276));

    CHECK_FALSE(s_Tally->Capped());
    CHECK(s_Tally->Holders(0) == 121);
    CHECK(s_Tally->Holders(1) == 276);
    CHECK(s_Tally->Holds(0, 0));
    CHECK(s_Tally->Holds(0, 1));
    CHECK_FALSE(s_Tally->Holds(0, 2));
    CHECK(s_Tally->Holds(1, 2));
    CHECK_FALSE(s_Tally->Holds(0, 3));
    CHECK_FALSE(s_Tally->Holds(1, 3));
    CHECK(s_Tally->Matches(0) == 2);
    CHECK(s_Tally->Matches(1) == 3);
}

TEST_CASE("holders of keywords not asked for are not counted or matched") {
    HolderTally s_Tally;
    s_Tally.AddKeyword(kHat);
    s_Tally.AddEntity(Npc(0));

    CHECK(s_Tally.KeywordIndex(kTarget) == -1);
    CHECK(s_Tally.Visit(5, Npc(0))); // an index past the keywords: walked, nothing recorded
    CHECK(s_Tally.Holders(0) == 0);
    CHECK_FALSE(s_Tally.Holds(0, 0));
    CHECK(s_Tally.Matches(0) == 0);
}

TEST_CASE("a keyword asked for twice is looked up once") {
    HolderTally s_Tally;

    CHECK(s_Tally.AddKeyword(kHat));
    CHECK_FALSE(s_Tally.AddKeyword(kHat));
    CHECK(s_Tally.KeywordCount() == 1);
}

TEST_CASE("the read is cut short only past the total node cap, summed over keywords") {
    auto s_Tally = std::make_unique<HolderTally>();
    s_Tally->AddKeyword(kHat);
    s_Tally->AddKeyword(kTarget);
    s_Tally->AddEntity(Npc(1));
    const size_t s_Half = fr::keywords::kMaxHolderNodes / 2;

    // Exactly the cap over two keywords: whole.
    bool s_Went = true;
    for (size_t i = 0; i < s_Half; ++i)
        s_Went = s_Tally->Visit(0, Npc(0)) && s_Went;
    for (size_t i = 0; i < s_Half; ++i)
        s_Went = s_Tally->Visit(1, Npc(0)) && s_Went;
    CHECK(s_Went);
    CHECK_FALSE(s_Tally->Capped());
    CHECK(s_Tally->Walked() == fr::keywords::kMaxHolderNodes);

    // One more node: stop, cut short, the holder not counted.
    CHECK_FALSE(s_Tally->Visit(1, Npc(1)));
    CHECK(s_Tally->Capped());
    CHECK(s_Tally->Holders(1) == s_Half);
    CHECK_FALSE(s_Tally->Holds(1, 0));
}

TEST_CASE("entities past the capacity are refused and never reported as holders") {
    auto s_Tally = std::make_unique<HolderTally>();
    s_Tally->AddKeyword(kHat);

    for (size_t e = 0; e < fr::keywords::kMaxHolderEntities; ++e)
        CHECK(s_Tally->AddEntity(Npc(e)));
    CHECK_FALSE(s_Tally->AddEntity(Npc(fr::keywords::kMaxHolderEntities)));

    CHECK(WalkHolders(*s_Tally, kHat, 0, fr::keywords::kMaxHolderEntities + 1));
    CHECK(s_Tally->Matches(0) == fr::keywords::kMaxHolderEntities);
    CHECK(s_Tally->Holds(0, fr::keywords::kMaxHolderEntities - 1));
    CHECK_FALSE(s_Tally->Holds(0, fr::keywords::kMaxHolderEntities));
}
