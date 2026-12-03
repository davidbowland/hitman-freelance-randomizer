#include "doctest.h"

#include "NpcItemLabels.h"

#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

fr::Guid G(uint64_t n) {
    return fr::Guid::FromHalves(0x3000 + n, n);
}

fr::Guid Id(const char* text) {
    return *fr::ParseGuid(text);
}

fr::PickupItemFacts Facts(std::string name, int32_t rarity, bool merces = false, bool key = false) {
    fr::PickupItemFacts s_Facts;
    s_Facts.name = std::move(name);
    s_Facts.rarity = rarity;
    s_Facts.merces = merces;
    s_Facts.key = key;
    return s_Facts;
}

const fr::Guid kLevelKalmer = Id("808ebdcb-aafe-496a-9541-5903bf03c12e");
const fr::Guid kWallKalmer = Id("948811dd-5cf7-4f4b-9491-f1f94a000529");

// A small repository: guns and tools with a rarity, a level item without, merces, keys, two items of one name and a
// level/wall twin pair.
fr::PickupNoticeJudge MakeJudge(const std::vector<fr::Guid>& owned) {
    std::vector<std::pair<fr::Guid, fr::PickupItemFacts>> s_Items = {
        {G(1), Facts("  DAK X2 ", 2)},
        {G(2), Facts("Sieger 300 Viper", 3)},
        {G(3), Facts("Fire Extinguisher", 0)},
        {G(4), Facts("Mercer_Pickup_Large", 3, true)},
        {G(5), Facts("(Tool) Crowbar Professional", 1)},
        {G(6), Facts("(Tool) Crowbar Professional", 3)},
        {G(7), Facts("Key (Oldtown House)", 0, false, fr::PickupItemIsKey("key", "", false))},
        {G(8), Facts("Keycard (Lab)", 0, false, fr::PickupItemIsKey("QuestItem", "eOther_Keycard_A", false))},
        {G(9), Facts("Merces Key", 0, true, fr::PickupItemIsKey("key", "", true))},
        {G(10), Facts("Bartoli 75R", 1)},
        {G(11), Facts("Jaeger 7", 2)},
        {G(12), Facts("ICA19", 1)},
        {kLevelKalmer, Facts("Kalmer level", 3)},
        {kWallKalmer, Facts("Kalmer wall", 2)},
    };
    fr::PickupNoticeJudge s_Judge;
    s_Judge.Reset(std::move(s_Items), owned);
    return s_Judge;
}

using Lines = std::vector<std::string>;

Lines LinesOf(const fr::PickupNoticeJudge& p_Judge, const std::vector<fr::Guid>& p_Items,
              const std::vector<fr::Guid>& p_Carried = {}, bool p_Keys = false) {
    return fr::NpcLabelLines(p_Judge, p_Items, p_Carried, p_Keys);
}

} // namespace

TEST_CASE("npc labels: an unowned keepable item gives one line, its trimmed pro.repo name") {
    const fr::PickupNoticeJudge s_Judge = MakeJudge({});
    CHECK(LinesOf(s_Judge, {G(1)}) == Lines {"DAK X2"});

    const fr::NpcItemJudgment s_Item = fr::JudgeNpcItem(s_Judge, G(1), {}, false);
    CHECK(s_Item.verdict == fr::NpcItemVerdict::Unowned);
    CHECK(s_Item.why == fr::PickupVerdict::Notice);
    CHECK(s_Item.name == "DAK X2");
    CHECK(fr::NpcItemVerdictName(s_Item) == "not yet owned");
}

TEST_CASE("npc labels: no line without a rarity, for merces, for an unknown id, owned or excluded") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({G(2), G(6), kWallKalmer});
    CHECK(LinesOf(s_Judge, {G(3)}).empty());         // no rarity
    CHECK(LinesOf(s_Judge, {G(4)}).empty());         // merces
    CHECK(LinesOf(s_Judge, {G(99)}).empty());        // not in pro.repo
    CHECK(LinesOf(s_Judge, {G(2)}).empty());         // owned by id
    CHECK(LinesOf(s_Judge, {G(5)}).empty());         // owned by name
    CHECK(LinesOf(s_Judge, {kLevelKalmer}).empty()); // owned as its twin
    s_Judge.Exclude(G(1));
    CHECK(LinesOf(s_Judge, {G(1)}).empty()); // the mod's own item

    CHECK(fr::NpcItemVerdictName(fr::JudgeNpcItem(s_Judge, G(99), {}, false)) == "not a pro.repo item");
    CHECK(fr::NpcItemVerdictName(fr::JudgeNpcItem(s_Judge, G(3), {}, false)) == "no place on the wall or in the tools");
    CHECK(fr::NpcItemVerdictName(fr::JudgeNpcItem(s_Judge, G(5), {}, false)) == "owned (an item of the same name)");
    CHECK(fr::NpcItemVerdictName(fr::JudgeNpcItem(s_Judge, kLevelKalmer, {}, false)) == "owned (its level/wall twin)");
    CHECK(fr::NpcItemVerdictName(fr::JudgeNpcItem(s_Judge, G(1), {}, false)) == "the mod's own item");
    CHECK(fr::JudgeNpcItem(s_Judge, G(99), {}, false).name.empty());
}

TEST_CASE("npc labels: an item 47 carries, by id, by name or as its twin, gives no line") {
    const fr::PickupNoticeJudge s_Judge = MakeJudge({});
    CHECK(LinesOf(s_Judge, {G(1)}, {G(1)}).empty());
    CHECK(LinesOf(s_Judge, {G(5)}, {G(6)}).empty());
    CHECK(LinesOf(s_Judge, {kLevelKalmer}, {kWallKalmer}).empty());
    CHECK(fr::NpcItemVerdictName(fr::JudgeNpcItem(s_Judge, G(1), std::vector<fr::Guid> {G(1)}, false)) == "on 47 now");
    // Another carried item hides nothing else.
    CHECK(LinesOf(s_Judge, {G(1)}, {G(2)}) == Lines {"DAK X2"});
}

TEST_CASE("npc labels: a key gives a line only with keys on, whatever the lists say; merces never") {
    const fr::PickupNoticeJudge s_Judge = MakeJudge({G(7)});
    CHECK(LinesOf(s_Judge, {G(7), G(8)}).empty());
    CHECK(LinesOf(s_Judge, {G(7), G(8)}, {}, true) == Lines {"Key (Oldtown House)", "Keycard (Lab)"});
    CHECK(LinesOf(s_Judge, {G(9)}, {}, true).empty());

    CHECK(fr::NpcItemVerdictName(fr::JudgeNpcItem(s_Judge, G(7), {}, true)) == "key");
    CHECK(fr::NpcItemVerdictName(fr::JudgeNpcItem(s_Judge, G(7), {}, false)) == "key (keys off)");
    CHECK(fr::JudgeNpcItem(s_Judge, G(9), {}, true).verdict == fr::NpcItemVerdict::Skip);
}

TEST_CASE("npc labels: a key 47 carries now gives no line by id; another key of the same name still does") {
    std::vector<std::pair<fr::Guid, fr::PickupItemFacts>> s_Items = {
        {G(7), Facts("Key (Oldtown House)", 0, false, true)},
        {G(13), Facts("Key (Oldtown House)", 0, false, true)},
        {G(8), Facts("Keycard (Lab)", 0, false, true)},
    };
    fr::PickupNoticeJudge s_Judge;
    s_Judge.Reset(std::move(s_Items), {});

    CHECK(LinesOf(s_Judge, {G(7)}, {G(7)}, true).empty()); // by id
    // Not by name: 47's "Key (Oldtown House)" is another key than the NPC's.
    CHECK(LinesOf(s_Judge, {G(7)}, {G(13)}, true) == Lines {"Key (Oldtown House)"});
    CHECK_FALSE(s_Judge.Carrying(G(7), s_Judge.CarriedSet(std::vector<fr::Guid> {G(13)})));
    CHECK(s_Judge.Carrying(G(7), s_Judge.CarriedSet(std::vector<fr::Guid> {G(7)})));
    // The NPC carries both; 47 carries one: the other still gets its line.
    CHECK(LinesOf(s_Judge, {G(7), G(13)}, {G(7)}, true) == Lines {"Key (Oldtown House)"});
    CHECK_FALSE(fr::JudgeNpcItem(s_Judge, G(13), std::vector<fr::Guid> {G(7)}, true).carried);
    CHECK(LinesOf(s_Judge, {G(7), G(8)}, {G(7)}, true) == Lines {"Keycard (Lab)"});

    const fr::NpcItemJudgment s_Carried = fr::JudgeNpcItem(s_Judge, G(7), std::vector<fr::Guid> {G(7)}, true);
    CHECK(s_Carried.verdict == fr::NpcItemVerdict::Skip);
    CHECK(s_Carried.carried);
    CHECK(fr::NpcItemVerdictName(s_Carried) == "key (on 47 now)");
    CHECK_FALSE(fr::JudgeNpcItem(s_Judge, G(7), std::vector<fr::Guid> {G(8)}, true).carried);
}

TEST_CASE("npc labels: a key 47 carries as its level/wall twin gives no line") {
    // A twin pair from PickupTwinOf, as keys here (the rule is the same for any pair).
    std::vector<std::pair<fr::Guid, fr::PickupItemFacts>> s_Items = {
        {kLevelKalmer, Facts("Kalmer level", 0, false, true)},
        {kWallKalmer, Facts("Kalmer wall", 0, false, true)},
    };
    fr::PickupNoticeJudge s_Judge;
    s_Judge.Reset(std::move(s_Items), {});
    CHECK(LinesOf(s_Judge, {kLevelKalmer}, {}, true) == Lines {"Kalmer level"});
    CHECK(LinesOf(s_Judge, {kLevelKalmer}, {kWallKalmer}, true).empty());
}

TEST_CASE("npc labels: the carried fold once gives what the per-call fold gives") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({G(2)});
    s_Judge.Exclude(G(11));
    const std::vector<fr::Guid> s_Carried = {G(6), kWallKalmer, G(7), G(99)};
    const fr::PickupCarried s_Folded = s_Judge.CarriedSet(s_Carried);
    const std::vector<fr::Guid> s_Items = {G(1), G(2), G(3), G(4), G(5), G(7), G(8), G(9), G(11), G(99), kLevelKalmer};

    for (const bool s_Keys : {false, true}) {
        const fr::NpcItemLabel s_Once = fr::JudgeNpcItemsCarrying(s_Judge, s_Items, s_Folded, s_Keys);
        const fr::NpcItemLabel s_Each = fr::JudgeNpcItems(s_Judge, s_Items, s_Carried, s_Keys);
        CHECK(s_Once.lines == s_Each.lines);
        REQUIRE(s_Once.items.size() == s_Each.items.size());

        for (size_t i = 0; i < s_Once.items.size(); ++i) {
            CHECK(s_Once.items[i].first == s_Each.items[i].first);
            CHECK(s_Once.items[i].second.verdict == s_Each.items[i].second.verdict);
            CHECK(s_Once.items[i].second.why == s_Each.items[i].second.why);
            CHECK(s_Once.items[i].second.carried == s_Each.items[i].second.carried);
        }
    }

    for (const fr::Guid& s_Id : s_Items)
        CHECK(s_Judge.JudgeCarrying(s_Id, {}, s_Folded).verdict == s_Judge.Judge(s_Id, {}, s_Carried).verdict);

    CHECK(s_Judge.Judge(G(5), {}, s_Carried).verdict == fr::PickupVerdict::Carried); // G(6)'s name
    CHECK(s_Judge.Carrying(G(5), s_Folded));
    CHECK_FALSE(s_Judge.Carrying(G(1), s_Folded));
    CHECK_FALSE(s_Judge.Carrying(G(99), s_Folded)); // not a pro.repo item
    CHECK_FALSE(s_Judge.Carrying(G(5), fr::PickupCarried {}));
}

TEST_CASE("npc labels: notable for the log's caps: a not-yet-owned item or a key, keys on or off") {
    const fr::PickupNoticeJudge s_Judge = MakeJudge({G(2)});
    CHECK(fr::NpcLabelNotable(fr::JudgeNpcItems(s_Judge, std::vector<fr::Guid> {G(1)}, {}, false)));
    CHECK(fr::NpcLabelNotable(fr::JudgeNpcItems(s_Judge, std::vector<fr::Guid> {G(7)}, {}, false)));
    CHECK(fr::NpcLabelNotable(fr::JudgeNpcItems(s_Judge, std::vector<fr::Guid> {G(8)}, {}, true)));
    CHECK_FALSE(
        fr::NpcLabelNotable(fr::JudgeNpcItems(s_Judge, std::vector<fr::Guid> {G(2), G(3), G(4), G(99)}, {}, true)));
    CHECK_FALSE(fr::NpcLabelNotable(fr::JudgeNpcItems(s_Judge, std::vector<fr::Guid> {}, {}, true)));
    CHECK_FALSE(fr::NpcLabelNotable(fr::JudgeNpcItems(s_Judge, std::vector<fr::Guid> {G(9)}, {}, true))); // merces
}

TEST_CASE("npc labels: repeats count once; unowned lines first, then keys, each sorted") {
    const fr::PickupNoticeJudge s_Judge = MakeJudge({});
    // The main weapon also listed in the inventory, and two items of one name.
    CHECK(LinesOf(s_Judge, {G(1), G(1)}) == Lines {"DAK X2"});
    CHECK(LinesOf(s_Judge, {G(5), G(6)}) == Lines {"(Tool) Crowbar Professional"});
    CHECK(LinesOf(s_Judge, {G(7), G(2), G(1)}, {}, true) ==
          Lines {"DAK X2", "Sieger 300 Viper", "Key (Oldtown House)"});

    const fr::NpcItemLabel s_Label = fr::JudgeNpcItems(s_Judge, std::vector<fr::Guid> {G(1), G(3), G(1)}, {}, false);
    REQUIRE(s_Label.items.size() == 2);
    CHECK(s_Label.items[0].first == G(1));
    CHECK(s_Label.items[1].first == G(3));
    CHECK(s_Label.items[1].second.verdict == fr::NpcItemVerdict::Skip);
}

TEST_CASE("npc labels: label every item (testing tool): owned, carried and excluded items and every key shown") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({G(2), G(6), kWallKalmer});
    s_Judge.Exclude(G(1));
    const auto s_All = [&](const std::vector<fr::Guid>& p_Items, const std::vector<fr::Guid>& p_Carried = {}) {
        return fr::NpcLabelLines(s_Judge, p_Items, p_Carried, false, true);
    };

    CHECK(LinesOf(s_Judge, {G(2)}).empty()); // owned by id: hidden normally
    CHECK(s_All({G(2)}) == Lines {"Sieger 300 Viper"});
    CHECK(s_All({G(5)}) == Lines {"(Tool) Crowbar Professional"}); // owned by name
    CHECK(s_All({kLevelKalmer}) == Lines {"Kalmer level"});        // owned as its twin
    CHECK(s_All({G(1)}) == Lines {"DAK X2"});                      // the mod's own item
    CHECK(s_All({G(10)}, {G(10)}) == Lines {"Bartoli 75R"});       // carried by 47
    CHECK(s_All({G(10)}) == Lines {"Bartoli 75R"});                // not yet owned: as always
    // Keys whatever the keys switch says, carried by 47 or not; guns and tools before keys.
    CHECK(s_All({G(7), G(2)}, {G(7)}) == Lines {"Sieger 300 Viper", "Key (Oldtown House)"});

    // Never: no place on the wall and not a key, merces (a merces key too), not a pro.repo item.
    CHECK(s_All({G(3), G(4), G(9), G(99)}).empty());

    const fr::NpcItemJudgment s_Owned = fr::JudgeNpcItem(s_Judge, G(2), {}, false, true);
    CHECK(s_Owned.verdict == fr::NpcItemVerdict::Owned);
    CHECK(fr::NpcItemVerdictName(s_Owned) == "owned (labeled: every item)");
    const fr::NpcItemJudgment s_Key = fr::JudgeNpcItem(s_Judge, G(7), std::vector<fr::Guid> {G(7)}, false, true);
    CHECK(s_Key.verdict == fr::NpcItemVerdict::Key);
    CHECK(fr::NpcItemVerdictName(s_Key) == "key (on 47 now)");
}

TEST_CASE("npc labels: whether an item is labeled, with and without label every item") {
    using V = fr::PickupVerdict;
    using N = fr::NpcItemVerdict;

    for (const bool s_All : {false, true}) {
        CHECK(fr::NpcItemVerdictOf(V::Notice, false, false, false, s_All) == N::Unowned);
        CHECK(fr::NpcItemVerdictOf(V::Unknown, false, false, true, s_All) == N::Skip);
        CHECK(fr::NpcItemVerdictOf(V::NoPlace, false, false, true, s_All) == N::Skip);
        CHECK(fr::NpcItemVerdictOf(V::NoPlace, true, false, true, s_All) == N::Key);
    }

    for (const V s_Owned : {V::OwnedId, V::OwnedName, V::OwnedTwin, V::Excluded, V::Carried}) {
        CHECK(fr::NpcItemVerdictOf(s_Owned, false, false, true, false) == N::Skip);
        CHECK(fr::NpcItemVerdictOf(s_Owned, false, false, false, true) == N::Owned);
    }

    // Keys: normally only with keys on and not on 47; with all, always.
    CHECK(fr::NpcItemVerdictOf(V::NoPlace, true, false, false, false) == N::Skip);
    CHECK(fr::NpcItemVerdictOf(V::NoPlace, true, true, true, false) == N::Skip);
    CHECK(fr::NpcItemVerdictOf(V::NoPlace, true, false, false, true) == N::Key);
    CHECK(fr::NpcItemVerdictOf(V::NoPlace, true, true, false, true) == N::Key);
}

TEST_CASE("npc labels: five lines give two names and \"+3 more\"") {
    const fr::PickupNoticeJudge s_Judge = MakeJudge({});
    CHECK(LinesOf(s_Judge, {G(1), G(2), G(10), G(11), G(12)}) == Lines {"Bartoli 75R", "DAK X2", "+3 more"});
    CHECK(LinesOf(s_Judge, {G(1), G(2), G(10)}) == Lines {"Bartoli 75R", "DAK X2", "Sieger 300 Viper"});
}

TEST_CASE("npc labels: no items, or only skips, give no label") {
    const fr::PickupNoticeJudge s_Judge = MakeJudge({G(2)});
    CHECK(LinesOf(s_Judge, {}).empty());
    CHECK(LinesOf(s_Judge, {G(2), G(3), G(4), G(99)}, {}, true).empty());
}

TEST_CASE("npc labels: the game's name, where known, replaces pro.repo's on the label") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({});
    CHECK(s_Judge.SetDisplay(G(7), "  Haven Villa Key "));
    CHECK(s_Judge.SetDisplay(G(2), "Sieger 300 Ghost"));
    CHECK_FALSE(s_Judge.SetDisplay(G(99), "Unknown"));

    // Trimmed; the keys and the unowned items alike; an item with no display keeps pro.repo's name.
    CHECK(LinesOf(s_Judge, {G(7), G(2), G(1)}, {}, true) == Lines {"DAK X2", "Sieger 300 Ghost", "Haven Villa Key"});
    CHECK(fr::JudgeNpcItem(s_Judge, G(7), {}, true).name == "Haven Villa Key");

    // The owned and carried matches still go by pro.repo's name.
    CHECK(LinesOf(s_Judge, {G(7)}, {G(7)}, true).empty());
    CHECK(s_Judge.Judge(G(2), {}).verdict == fr::PickupVerdict::Notice);

    // Two items the game names alike give one line.
    CHECK(s_Judge.SetDisplay(G(10), "Pistol"));
    CHECK(s_Judge.SetDisplay(G(12), "Pistol"));
    CHECK(LinesOf(s_Judge, {G(10), G(12)}) == Lines {"Pistol"});

    // An empty display: pro.repo's name again.
    CHECK(s_Judge.SetDisplay(G(2), ""));
    CHECK(LinesOf(s_Judge, {G(2)}) == Lines {"Sieger 300 Viper"});
}

TEST_CASE("npc labels: the text joins the lines") {
    CHECK(fr::NpcLabelText(Lines {}).empty());
    CHECK(fr::NpcLabelText(Lines {"DAK X2"}) == "DAK X2");
    CHECK(fr::NpcLabelText(Lines {"DAK X2", "+3 more"}) == "DAK X2\n+3 more");
}

TEST_CASE("npc labels: the range") {
    CHECK(fr::ClampNpcLabelRange(20.0) == 20.0);
    CHECK(fr::ClampNpcLabelRange(5.0) == 5.0);
    CHECK(fr::ClampNpcLabelRange(50.0) == 50.0);
    // Off the 5 m step: the nearest step.
    CHECK(fr::ClampNpcLabelRange(12.0) == 10.0);
    CHECK(fr::ClampNpcLabelRange(12.5) == 15.0);
    CHECK(fr::ClampNpcLabelRange(23.0) == 25.0);
    CHECK(fr::ClampNpcLabelRange(5.4) == 5.0);
    CHECK(fr::ClampNpcLabelRange(49.0) == 50.0);
    // Out of range: the nearest end, as the menu's slider writes it.
    CHECK(fr::ClampNpcLabelRange(4.9) == 5.0);
    CHECK(fr::ClampNpcLabelRange(51.0) == 50.0);
    CHECK(fr::ClampNpcLabelRange(-10.0) == 5.0);
    CHECK(fr::ClampNpcLabelRange(1000.0) == 50.0);
    // Not a number, or infinite: the default.
    CHECK(fr::ClampNpcLabelRange(std::numeric_limits<double>::quiet_NaN()) == fr::kNpcLabelRangeDefault);
    CHECK(fr::ClampNpcLabelRange(std::numeric_limits<double>::infinity()) == fr::kNpcLabelRangeDefault);
    CHECK(fr::kNpcLabelRangeDefault == 20.0);
}
