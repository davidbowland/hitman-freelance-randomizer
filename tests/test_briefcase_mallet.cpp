#include "doctest.h"

#include "BriefcaseMallet.h"

#include <vector>

namespace {

constexpr int32_t kPaddle = 1101;
constexpr int32_t kSuitcase = 2202;
constexpr int32_t kDetonator = 3303;
constexpr int32_t kKatana = 4404;
constexpr int32_t kLegal = 5505;

fr::BriefcaseBanIds Ban() {
    return fr::FindBriefcaseBanIds({{kKatana, "ITEM_KATANA"},
                                    {kPaddle, "ITEM_WOODENPADDLE"},
                                    {kSuitcase, "ITEM_SUITCASE"},
                                    {kDetonator, "ITEM_REMOTE_DETONATOR"},
                                    {kLegal, "ITEMRULE_LEGAL"}});
}

} // namespace

TEST_CASE("briefcase mallet: the ban keywords are found by text, any case, each id once") {
    const fr::BriefcaseBanIds s_Ban = fr::FindBriefcaseBanIds({{9, "item_woodenpaddle"},
                                                               {kPaddle, "ITEM_WOODENPADDLE"},
                                                               {kPaddle, "ITEM_WOODENPADDLE"},
                                                               {kSuitcase, "Item_Suitcase"},
                                                               {kDetonator, "ITEM_REMOTE_DETONATOR"},
                                                               {7, "ITEM_WOODENPADDLE_X"},
                                                               {8, "ITEM_SUITCASES"}});
    CHECK(s_Ban.paddle == std::vector<int32_t> {9, kPaddle});
    CHECK(s_Ban.suitcase == std::vector<int32_t> {kSuitcase});
    CHECK(s_Ban.detonator == std::vector<int32_t> {kDetonator});
    CHECK(s_Ban.Complete());

    const fr::BriefcaseBanIds s_NoDetonator =
        fr::FindBriefcaseBanIds({{kPaddle, "ITEM_WOODENPADDLE"}, {kSuitcase, "ITEM_SUITCASE"}});
    CHECK_FALSE(s_NoDetonator.Complete());
    CHECK_FALSE(fr::FindBriefcaseBanIds({}).Complete());
}

TEST_CASE("briefcase mallet: a briefcase's ban list loses the paddle id to its suitcase id") {
    const fr::BanListEdit s_Edit = fr::PlanBanListEdit({kKatana, kPaddle, kSuitcase, kDetonator}, Ban());
    CHECK(s_Edit.nodes == std::vector<size_t> {1});
    CHECK(s_Edit.replacement == kSuitcase);
}

TEST_CASE("briefcase mallet: every paddle id of the list is replaced") {
    const fr::BriefcaseBanIds s_Ban = fr::FindBriefcaseBanIds({{kPaddle, "ITEM_WOODENPADDLE"},
                                                               {9, "ITEM_WOODENPADDLE"},
                                                               {kSuitcase, "ITEM_SUITCASE"},
                                                               {kDetonator, "ITEM_REMOTE_DETONATOR"}});
    const fr::BanListEdit s_Edit = fr::PlanBanListEdit({9, kDetonator, kSuitcase, kPaddle}, s_Ban);
    CHECK(s_Edit.nodes == std::vector<size_t> {0, 3});
    CHECK(s_Edit.replacement == kSuitcase);
}

TEST_CASE("briefcase mallet: other holders of the paddle keyword are left alone") {
    // The mallet's (or the paddle's) item art: no suitcase keyword.
    CHECK(fr::PlanBanListEdit({kLegal, kPaddle}, Ban()).nodes.empty());
    // A small container's list (flower bouquet, small leather bag): no remote detonator.
    CHECK(fr::PlanBanListEdit({kKatana, kPaddle, kSuitcase}, Ban()).nodes.empty());
    // A list already edited holds no paddle id.
    CHECK(fr::PlanBanListEdit({kKatana, kSuitcase, kSuitcase, kDetonator}, Ban()).nodes.empty());
    // Without every ban keyword registered nothing is a ban list.
    const fr::BriefcaseBanIds s_Partial =
        fr::FindBriefcaseBanIds({{kPaddle, "ITEM_WOODENPADDLE"}, {kSuitcase, "ITEM_SUITCASE"}});
    CHECK(fr::PlanBanListEdit({kPaddle, kSuitcase, kDetonator}, s_Partial).nodes.empty());
    CHECK(fr::PlanBanListEdit({}, Ban()).nodes.empty());
}

TEST_CASE("briefcase mallet: a node is put back only where it was and while it holds what was written") {
    const fr::HashSetLayout s_Edited {0x1000, 0x2000, 8};
    CHECK(fr::ShouldRestoreBanNode(s_Edited, s_Edited, kSuitcase, kSuitcase));
    // The game changed the node since.
    CHECK_FALSE(fr::ShouldRestoreBanNode(s_Edited, s_Edited, kKatana, kSuitcase));
    // A rehash moved the nodes, or grew the buckets.
    CHECK_FALSE(fr::ShouldRestoreBanNode({0x1000, 0x3000, 8}, s_Edited, kSuitcase, kSuitcase));
    CHECK_FALSE(fr::ShouldRestoreBanNode({0x1000, 0x2000, 16}, s_Edited, kSuitcase, kSuitcase));
    CHECK_FALSE(fr::ShouldRestoreBanNode({0x4000, 0x2000, 8}, s_Edited, kSuitcase, kSuitcase));
}
