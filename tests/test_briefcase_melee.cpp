#include "doctest.h"

#include "BriefcaseMelee.h"

#include <vector>

namespace {

constexpr int32_t kPaddle = 1101;
constexpr int32_t kSuitcase = 2202;
constexpr int32_t kDetonator = 3303;
constexpr int32_t kKatana = 4404;
constexpr int32_t kLegal = 5505;
constexpr int32_t kGolfClub = 6606;
constexpr int32_t kRadio = 7707;
constexpr int32_t kHeroCamera = 8808;
constexpr int32_t kFire = 9909;

fr::BriefcaseBanIds Ban() {
    return fr::FindBriefcaseBanIds({{kKatana, "ITEM_KATANA"},
                                    {kPaddle, "ITEM_WOODENPADDLE"},
                                    {kGolfClub, "ITEM_GOLFCLUB"},
                                    {kSuitcase, "ITEM_SUITCASE"},
                                    {kDetonator, "ITEM_REMOTE_DETONATOR"},
                                    {kRadio, "ITEM_RADIO"},
                                    {kHeroCamera, "ITEM_HEROCAMERA"},
                                    {kFire, "STATE_FIRE"},
                                    {kLegal, "ITEMRULE_LEGAL"}});
}

// A briefcase's whole ban list as the game builds it (prop_container_suitcase_base's UnconcealableItems), by text.
const std::vector<fr::KeywordName> kBriefcaseList = {
    {1, "ITEM_WOODENPADDLE"},  {2, "ITEM_KATANA"},        {3, "ITEM_BASEBALLBAT"}, {4, "ITEM_BASEBALLBAT_CLOWN"},
    {5, "ITEM_BATTLEAXE"},     {6, "ITEM_MAORI_PADDLE"},  {7, "ITEM_SHOVEL"},      {8, "ITEM_RAKE"},
    {9, "ITEM_GOLFCLUB"},      {10, "ITEM_LONG_SWORD"},   {11, "ITEM_DIDGERIDOO"}, {12, "ITEM_DRIFTWOOD_LOG"},
    {13, "ITEM_BRANDINGIRON"}, {14, "ITEM_VIKING_AXE_A"}, {15, "ITEM_SUITCASE"},   {16, "ITEM_REMOTE_DETONATOR"},
    {17, "ITEM_HEROCAMERA"},   {18, "ITEM_RADIO"},        {19, "STATE_FIRE"}};

std::vector<int32_t> IdsOf(const std::vector<fr::KeywordName>& p_Names) {
    std::vector<int32_t> s_Ids;

    for (const fr::KeywordName& s_Name : p_Names)
        s_Ids.push_back(s_Name.id);

    return s_Ids;
}

} // namespace

TEST_CASE("briefcase melee: the ban keywords are found by text, any case, each id once") {
    const fr::BriefcaseBanIds s_Ban = fr::FindBriefcaseBanIds({{9, "item_woodenpaddle"},
                                                               {kPaddle, "ITEM_WOODENPADDLE"},
                                                               {kPaddle, "ITEM_WOODENPADDLE"},
                                                               {kKatana, "Item_Katana"},
                                                               {kSuitcase, "Item_Suitcase"},
                                                               {kDetonator, "ITEM_REMOTE_DETONATOR"},
                                                               {7, "ITEM_WOODENPADDLE_X"},
                                                               {8, "ITEM_SUITCASES"}});
    CHECK(s_Ban.melee == std::vector<int32_t> {9, kPaddle, kKatana});
    CHECK(s_Ban.suitcase == std::vector<int32_t> {kSuitcase});
    CHECK(s_Ban.detonator == std::vector<int32_t> {kDetonator});
    CHECK(s_Ban.Complete());

    const fr::BriefcaseBanIds s_NoDetonator =
        fr::FindBriefcaseBanIds({{kPaddle, "ITEM_WOODENPADDLE"}, {kSuitcase, "ITEM_SUITCASE"}});
    CHECK_FALSE(s_NoDetonator.Complete());
    const fr::BriefcaseBanIds s_NoMelee =
        fr::FindBriefcaseBanIds({{kSuitcase, "ITEM_SUITCASE"}, {kDetonator, "ITEM_REMOTE_DETONATOR"}});
    CHECK_FALSE(s_NoMelee.Complete());
    CHECK_FALSE(fr::FindBriefcaseBanIds({}).Complete());
}

TEST_CASE("briefcase melee: the game's briefcase list loses its 14 long melee weapons and keeps the other 5") {
    const fr::BriefcaseBanIds s_Ban = fr::FindBriefcaseBanIds(kBriefcaseList);
    const fr::BanListEdit s_Edit = fr::PlanBanListEdit(IdsOf(kBriefcaseList), s_Ban);
    CHECK(s_Edit.nodes == std::vector<size_t> {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13});
    CHECK(s_Edit.replacement == 15);
}

TEST_CASE("briefcase melee: suitcase, detonator, camera, radio and fire stay banned") {
    const fr::BanListEdit s_Edit =
        fr::PlanBanListEdit({kRadio, kKatana, kSuitcase, kHeroCamera, kGolfClub, kFire, kDetonator, kPaddle}, Ban());
    CHECK(s_Edit.nodes == std::vector<size_t> {1, 4, 7});
    CHECK(s_Edit.replacement == kSuitcase);
}

TEST_CASE("briefcase melee: every id of a melee keyword registered twice is replaced") {
    const fr::BriefcaseBanIds s_Ban = fr::FindBriefcaseBanIds({{kPaddle, "ITEM_WOODENPADDLE"},
                                                               {9, "ITEM_WOODENPADDLE"},
                                                               {kSuitcase, "ITEM_SUITCASE"},
                                                               {kDetonator, "ITEM_REMOTE_DETONATOR"}});
    const fr::BanListEdit s_Edit = fr::PlanBanListEdit({9, kDetonator, kSuitcase, kPaddle}, s_Ban);
    CHECK(s_Edit.nodes == std::vector<size_t> {0, 3});
    CHECK(s_Edit.replacement == kSuitcase);
}

TEST_CASE("briefcase melee: other holders of the melee keywords are left alone") {
    // A weapon's item art: no suitcase keyword.
    CHECK(fr::PlanBanListEdit({kLegal, kPaddle}, Ban()).nodes.empty());
    CHECK(fr::PlanBanListEdit({kLegal, kKatana, kDetonator}, Ban()).nodes.empty());
    // A small container's list (flower bouquet, small leather bag): no remote detonator.
    CHECK(fr::PlanBanListEdit({kKatana, kPaddle, kGolfClub, kSuitcase, kRadio, kFire}, Ban()).nodes.empty());
    // A detonator: no melee keyword.
    CHECK(fr::PlanBanListEdit({kDetonator, kLegal}, Ban()).nodes.empty());
    // A list already edited holds no melee id.
    CHECK(fr::PlanBanListEdit({kSuitcase, kSuitcase, kSuitcase, kDetonator, kRadio}, Ban()).nodes.empty());
    // Without every ban keyword registered nothing is a ban list.
    const fr::BriefcaseBanIds s_Partial =
        fr::FindBriefcaseBanIds({{kPaddle, "ITEM_WOODENPADDLE"}, {kSuitcase, "ITEM_SUITCASE"}});
    CHECK(fr::PlanBanListEdit({kPaddle, kSuitcase, kDetonator}, s_Partial).nodes.empty());
    CHECK(fr::PlanBanListEdit({}, Ban()).nodes.empty());
}

TEST_CASE("briefcase melee: a node is put back only where it was and while it holds what was written") {
    const fr::HashSetLayout s_Edited {0x1000, 0x2000, 8};
    CHECK(fr::ShouldRestoreBanNode(s_Edited, s_Edited, kSuitcase, kSuitcase));
    // The game changed the node since.
    CHECK_FALSE(fr::ShouldRestoreBanNode(s_Edited, s_Edited, kKatana, kSuitcase));
    // A rehash moved the nodes, or grew the buckets.
    CHECK_FALSE(fr::ShouldRestoreBanNode({0x1000, 0x3000, 8}, s_Edited, kSuitcase, kSuitcase));
    CHECK_FALSE(fr::ShouldRestoreBanNode({0x1000, 0x2000, 16}, s_Edited, kSuitcase, kSuitcase));
    CHECK_FALSE(fr::ShouldRestoreBanNode({0x4000, 0x2000, 8}, s_Edited, kSuitcase, kSuitcase));
}
