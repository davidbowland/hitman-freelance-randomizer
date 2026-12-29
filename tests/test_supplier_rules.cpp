#include "doctest.h"

#include "QolGameIds.h" // IsSupplierVisitEvent
#include "SupplierRules.h"

#include <string>
#include <vector>

TEST_CASE("stock class filters") {
    CHECK(fr::IsStockFlagClass("ZEvergreenGearUnlockMasteryInfo"));
    CHECK(fr::IsStockFlagClass("ZValueBool_Repository"));
    CHECK(fr::IsStockFlagClass("ZValueInt_Comparator_Poll"));
    CHECK(fr::IsStockFlagClass("ZRandomSelectorChoice"));
    CHECK(fr::IsStockFlagClass("ZMathMultiplyDivide"));
    CHECK(fr::IsStockFlagClass("ZItemRepositoryKeyEntity"));
    CHECK(fr::IsStockFlagClass("ZValueInt_Basic"));
    CHECK_FALSE(fr::IsStockFlagClass("ZSpatialEntity"));
    CHECK_FALSE(fr::IsStockFlagClass("ZItemSpawner"));

    CHECK(fr::IsStockSelectorClass("ZRandomSelector"));
    CHECK(fr::IsStockSelectorClass("ZSignalSelector"));
    CHECK_FALSE(fr::IsStockSelectorClass("ZRandomSelectorChoice"));
    CHECK_FALSE(fr::IsStockSelectorClass("ZActor"));
}

TEST_CASE("ClassifyStockItem") {
    CHECK(fr::ClassifyStockItem("Mercer_Evergreen_Small_RewardCrate", "", "") == fr::StockItemKind::Merces);
    CHECK(fr::ClassifyStockItem("", "Merces", "questitem") == fr::StockItemKind::Merces);
    CHECK(fr::ClassifyStockItem("Sieger 300", "", "sniperrifle") == fr::StockItemKind::Weapon);
    CHECK(fr::ClassifyStockItem("", "HWK21", "Pistol") == fr::StockItemKind::Weapon);
    CHECK(fr::ClassifyStockItem("Iron", "Iron", "melee") == fr::StockItemKind::Other);
}

TEST_CASE("IsSupplierVisitEvent") {
    CHECK(fr::IsSupplierVisitEvent("SupplierVisited"));
    CHECK_FALSE(fr::IsSupplierVisitEvent("SupplierVisited2"));
    CHECK_FALSE(fr::IsSupplierVisitEvent("ItemPickedUp"));
}

TEST_CASE("LooseBlockOf: the 287 options since the 2026-11-26 game update") {
    // The loose gun option, then Consumables 2 (65), Tools 2 and Tools (12
    // each), Melee 2 (60), Tools 3 (12), Melee (60), Consumables (65).
    CHECK(fr::LooseBlockOf(0, 287) == 'A');
    CHECK(fr::LooseBlockOf(65, 287) == 'A');
    CHECK(fr::LooseBlockOf(66, 287) == 'B');
    CHECK(fr::LooseBlockOf(89, 287) == 'B');
    CHECK(fr::LooseBlockOf(90, 287) == 'C');
    CHECK(fr::LooseBlockOf(149, 287) == 'C');
    CHECK(fr::LooseBlockOf(150, 287) == 'D');
    CHECK(fr::LooseBlockOf(161, 287) == 'D');
    CHECK(fr::LooseBlockOf(162, 287) == 'E');
    CHECK(fr::LooseBlockOf(221, 287) == 'E');
    CHECK(fr::LooseBlockOf(222, 287) == 'F');
    CHECK(fr::LooseBlockOf(286, 287) == 'F');
    CHECK(fr::LooseBlockOf(287, 287) == '?');
}

TEST_CASE("LooseBlockOf: the 279 options before the 2026-11-26 game update") {
    CHECK(fr::LooseBlockOf(0, 279) == 'A');
    CHECK(fr::LooseBlockOf(63, 279) == 'A');
    CHECK(fr::LooseBlockOf(64, 279) == 'B');
    CHECK(fr::LooseBlockOf(87, 279) == 'B');
    CHECK(fr::LooseBlockOf(88, 279) == 'C');
    CHECK(fr::LooseBlockOf(145, 279) == 'C');
    CHECK(fr::LooseBlockOf(146, 279) == 'D');
    CHECK(fr::LooseBlockOf(157, 279) == 'D');
    CHECK(fr::LooseBlockOf(158, 279) == 'E');
    CHECK(fr::LooseBlockOf(215, 279) == 'E');
    CHECK(fr::LooseBlockOf(216, 279) == 'F');
    CHECK(fr::LooseBlockOf(278, 279) == 'F');
    CHECK(fr::LooseBlockOf(279, 279) == '?');

    // Positions the supplier probe logged (2026-11-08 to 2026-11-12): the
    // Remote Emetic Gas, the consumables' first, opens F (the old table put
    // it in E); the same consumable sits 215 positions apart in A and F.
    CHECK(fr::LooseBlockOf(216, 279) == 'F');
    CHECK(fr::LooseBlockOf(5, 279) == 'A');   // Remote Concussion RubberDuck Collectors
    CHECK(fr::LooseBlockOf(220, 279) == 'F'); // the same
    CHECK(fr::LooseBlockOf(66, 279) == 'B');  // handyman Wrench
    CHECK(fr::LooseBlockOf(145, 279) == 'C'); // (COMIC) Sword
    CHECK(fr::LooseBlockOf(155, 279) == 'D'); // Kalmer 2
    CHECK(fr::LooseBlockOf(160, 279) == 'E'); // (COMIC) Knife
}

TEST_CASE("LooseBlockOf: an unknown count is '?' everywhere") {
    CHECK(fr::LooseBlockOf(10, 280) == '?');
    CHECK(fr::LooseBlockOf(0, 0) == '?');
    CHECK(fr::LooseLayoutOf(280) == nullptr);
}

TEST_CASE("each known loose layout is found by its count and has rising starts inside it") {
    for (const size_t s_Count : {size_t {279}, size_t {287}}) {
        CAPTURE(s_Count);
        const fr::LooseLayout* s_Layout = fr::LooseLayoutOf(s_Count);
        REQUIRE(s_Layout != nullptr);
        CHECK(s_Layout->count == s_Count);
        size_t s_Last = 0;

        for (const size_t s_Start : s_Layout->starts) {
            CHECK(s_Start > s_Last);
            s_Last = s_Start;
        }

        CHECK(s_Last < s_Count);
    }
}

TEST_CASE("LooseLayoutText") {
    CHECK(fr::LooseLayoutText(287) ==
          "287 options in no selector: the layout since the 2026-11-26 game update: A 0-65, B 66-89, C 90-149, "
          "D 150-161, E 162-221, F 222-286");
    CHECK(fr::LooseLayoutText(279) ==
          "279 options in no selector: the layout before the 2026-11-26 game update: A 0-63, B 64-87, C 88-145, "
          "D 146-157, E 158-215, F 216-278");

    const std::string s_Unknown = fr::LooseLayoutText(300);
    CHECK(s_Unknown.starts_with("300 options in no selector: no known layout (known: 279 before the 2026-11-26 "
                                "game update, 287 since the 2026-11-26 game update)"));
    CHECK(s_Unknown.find("block '?'") != std::string::npos);
}

TEST_CASE("TallyText counts keys, most first") {
    CHECK(fr::TallyText({}) == "none");

    const std::vector<std::string> s_Keys {"melee", "tool", "melee", "", "melee", "tool", "distraction"};
    CHECK(fr::TallyText(s_Keys) == "melee 3, tool 2, ? 1, distraction 1");
}
