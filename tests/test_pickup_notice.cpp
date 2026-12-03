#include "doctest.h"

#include "PickupNotice.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <string>
#include <utility>
#include <vector>

namespace {

fr::Guid G(uint64_t n) {
    return fr::Guid::FromHalves(0x2000 + n, n);
}

fr::Guid Id(const char* text) {
    return *fr::ParseGuid(text);
}

fr::PickupItemFacts Facts(std::string name, int32_t rarity, bool merces = false) {
    fr::PickupItemFacts s_Facts;
    s_Facts.name = std::move(name);
    s_Facts.rarity = rarity;
    s_Facts.merces = merces;
    return s_Facts;
}

fr::PickupItemFacts Weapon(fr::PickupItemFacts facts) {
    facts.weapon = true;
    return facts;
}

// A judge over a small repository: a gun with a rarity, a tool with one, a level item without, merces with one.
fr::PickupNoticeJudge MakeJudge(const std::vector<fr::Guid>& owned) {
    std::vector<std::pair<fr::Guid, fr::PickupItemFacts>> s_Items = {
        {G(1), Weapon(Facts("Sieger 300 Viper", 2))},    {G(2), Facts("(Tool) Screwdriver Professional", 1)},
        {G(3), Facts("Fire Extinguisher", 0)},           {G(4), Facts("Mercer_Pickup_Large", 3, true)},
        {G(5), Facts("(Tool) Crowbar Professional", 1)}, {G(6), Facts("(Tool) Crowbar Professional", 3)},
    };
    fr::PickupNoticeJudge s_Judge;
    s_Judge.Reset(std::move(s_Items), owned);
    return s_Judge;
}

} // namespace

TEST_CASE("pickup notice: the lines: a heading by weapon or tool, then the name trimmed") {
    const fr::PickupNoticeLines s_Gun = fr::MakePickupNoticeLines("Sieger 300 Viper", true);
    CHECK(s_Gun.heading == "UNOWNED WEAPON");
    CHECK(s_Gun.name == "Sieger 300 Viper");
    CHECK_FALSE(s_Gun.Empty());

    const fr::PickupNoticeLines s_Tool = fr::MakePickupNoticeLines("  Kalmer 2 - Tranquilizer ", false);
    CHECK(s_Tool.heading == "UNOWNED TOOL");
    CHECK(s_Tool.name == "Kalmer 2 - Tranquilizer");

    CHECK(fr::MakePickupNoticeLines("   ", false).Empty());
    CHECK(fr::PickupNoticeLines {}.Empty());
    CHECK(fr::PickupNoticeLogText(s_Gun) == "UNOWNED WEAPON: Sieger 300 Viper");
}

TEST_CASE("pickup notice: a weapon is a firearm or a melee weapon by its icon; anything else is a tool") {
    for (const char* s_Icon : {"pistol", "smg", "assaultrifle", "shotgun", "sniperrifle", "sniper", "melee", "Melee",
                               "MELEE", "Pistol", "SniperRifle"}) {
        CAPTURE(s_Icon);
        CHECK(fr::PickupItemIsWeapon(s_Icon));
    }

    for (const char* s_Icon : {"", "poison", "explosives", "tool", "distraction", "key", "questitem", "container",
                               "melees", "mele", "remote"}) {
        CAPTURE(s_Icon);
        CHECK_FALSE(fr::PickupItemIsWeapon(s_Icon));
    }
}

TEST_CASE("pickup notice: only an item with a rarity that is not merces has a place on the wall or in the tools") {
    CHECK(fr::PickupItemKeepable(Facts("Sieger 300 Viper", 2)));
    CHECK(fr::PickupItemKeepable(Facts("(Tool) Screwdriver Professional", 1)));
    CHECK_FALSE(fr::PickupItemKeepable(Facts("Fire Extinguisher", 0)));
    CHECK_FALSE(fr::PickupItemKeepable(Facts("Fire Extinguisher", -1)));
    CHECK_FALSE(fr::PickupItemKeepable(Facts("Mercer_Pickup_Large", 3, true)));
}

TEST_CASE("pickup notice: an unowned keepable item gets the notice, under the event's name") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({G(2)});
    const fr::PickupJudgment s_Out = s_Judge.Judge(G(1), "Sieger 300 Viper Event Name");
    CHECK(s_Out.verdict == fr::PickupVerdict::Notice);
    CHECK(s_Out.notice.heading == "UNOWNED WEAPON");
    CHECK(s_Out.notice.name == "Sieger 300 Viper Event Name");
}

TEST_CASE("pickup notice: without an event name, pro.repo's name") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({});
    const fr::PickupJudgment s_Out = s_Judge.Judge(G(1), "  ");
    CHECK(s_Out.verdict == fr::PickupVerdict::Notice);
    CHECK(s_Out.notice.heading == "UNOWNED WEAPON");
    CHECK(s_Out.notice.name == "Sieger 300 Viper");
}

TEST_CASE("pickup notice: no place on the wall or in the tools, nothing") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({});
    CHECK(s_Judge.Judge(G(3), "Fire Extinguisher").verdict == fr::PickupVerdict::NoPlace);
    CHECK(s_Judge.Judge(G(4), "Merces").verdict == fr::PickupVerdict::NoPlace);
    CHECK(s_Judge.Judge(G(3), "Fire Extinguisher").notice.Empty());
}

TEST_CASE("pickup notice: an item pro.repo does not know, nothing") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({});
    CHECK(s_Judge.Judge(G(99), "Something").verdict == fr::PickupVerdict::Unknown);
}

TEST_CASE("pickup notice: an owned item, by id or by name, nothing") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({G(1), G(6)});
    CHECK(s_Judge.Judge(G(1), "Sieger 300 Viper").verdict == fr::PickupVerdict::OwnedId);
    // The Freelancer tool crowbar when the wall's crowbar (same pro.repo name) is owned.
    CHECK(s_Judge.Judge(G(5), "ICA Titanium Crowbar").verdict == fr::PickupVerdict::OwnedName);
    CHECK(s_Judge.Judge(G(2), "Screwdriver").verdict == fr::PickupVerdict::Notice);
}

TEST_CASE("pickup notice: a tool's notice says tool") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({});
    const fr::PickupJudgment s_Out = s_Judge.Judge(G(2), "Screwdriver");
    CHECK(s_Out.verdict == fr::PickupVerdict::Notice);
    CHECK(s_Out.notice.heading == "UNOWNED TOOL");
    CHECK(s_Out.notice.name == "Screwdriver");
}

TEST_CASE("pickup notice: a level item owned as its persistent twin (or the other way round), nothing") {
    const fr::Guid s_LevelKalmer = Id("808ebdcb-aafe-496a-9541-5903bf03c12e");
    const fr::Guid s_WallKalmer = Id("948811dd-5cf7-4f4b-9491-f1f94a000529");
    CHECK(fr::PickupTwinOf(s_LevelKalmer) == s_WallKalmer);
    CHECK(fr::PickupTwinOf(s_WallKalmer) == s_LevelKalmer);
    CHECK(fr::PickupTwinOf(Id("d3387f28-866d-4262-88cb-6e5b1076bac0")) ==
          Id("3c52b8c3-f4a5-4fcd-ae16-ff45b56d4351")); // lockpicks3
    CHECK_FALSE(fr::PickupTwinOf(G(1)).has_value());

    // Different pro.repo names, so only the pairing tells.
    std::vector<std::pair<fr::Guid, fr::PickupItemFacts>> s_Items = {
        {s_LevelKalmer, Facts("Kalmer level", 3)},
        {s_WallKalmer, Facts("Kalmer wall", 2)},
    };
    fr::PickupNoticeJudge s_Judge;
    s_Judge.Reset(s_Items, {s_WallKalmer});
    CHECK(s_Judge.Judge(s_LevelKalmer, "Kalmer 2 - Tranquilizer").verdict == fr::PickupVerdict::OwnedTwin);

    s_Judge.Reset(s_Items, {s_LevelKalmer});
    CHECK(s_Judge.Judge(s_WallKalmer, "Kalmer 2 - Tranquilizer").verdict == fr::PickupVerdict::OwnedTwin);

    s_Judge.Reset(s_Items, {});
    CHECK(s_Judge.Judge(s_LevelKalmer, "Kalmer 2 - Tranquilizer").verdict == fr::PickupVerdict::Notice);
}

TEST_CASE("pickup notice: the twins are every <item> / <item>_persistent pair of the option templates") {
    std::ifstream s_In(std::filesystem::path(FR_REPO_ROOT) / "src" / "core" / "CrateItemBoxes.inc");
    REQUIRE(s_In.good());
    const std::regex s_Row(R"re(\{"([0-9a-f-]{36})".*// (\S+)\s*$)re");
    std::map<std::string, std::string> s_ByName;
    std::string s_Line;

    while (std::getline(s_In, s_Line)) {
        std::smatch s_Match;
        if (std::regex_search(s_Line, s_Match, s_Row))
            s_ByName[s_Match[2]] = s_Match[1];
    }

    REQUIRE(s_ByName.size() > 200);
    size_t s_Pairs = 0;

    for (const auto& [s_Name, s_Id] : s_ByName) {
        const auto s_Wall = s_ByName.find(s_Name + "_persistent");

        if (s_Wall == s_ByName.end())
            continue;

        ++s_Pairs;
        CAPTURE(s_Name);
        CHECK(fr::PickupTwinOf(Id(s_Id.c_str())) == Id(s_Wall->second.c_str()));
    }

    CHECK(s_Pairs == 4);
}

TEST_CASE("pickup notice: the mod's own items (loadout, grants, loans) are excluded") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({});
    s_Judge.Exclude(G(1));
    CHECK(s_Judge.Judge(G(1), "Sieger 300 Viper").verdict == fr::PickupVerdict::Excluded);
    CHECK(s_Judge.Judge(G(2), "Screwdriver").verdict == fr::PickupVerdict::Notice);
}

TEST_CASE("pickup notice: the judge says every qualifying pickup qualifies; the gate decides what shows") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({});
    CHECK(s_Judge.Judge(G(1), "Sieger 300 Viper").verdict == fr::PickupVerdict::Notice);
    CHECK(s_Judge.Judge(G(1), "Sieger 300 Viper").verdict == fr::PickupVerdict::Notice);
}

TEST_CASE("pickup notice gate: the first pickup shows and starts that item's cooldown") {
    fr::PickupNoticeGate s_Gate;
    CHECK(s_Gate.CooldownLeft(G(1)) == doctest::Approx(0.0));
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Show);
    CHECK(s_Gate.CooldownLeft(G(1)) == doctest::Approx(fr::kPickupNoticeCooldownSeconds));
    // Only that item's.
    CHECK(s_Gate.CooldownLeft(G(2)) == doctest::Approx(0.0));
}

TEST_CASE("pickup notice gate: the same item again within 5 minutes does not show, and after 5 minutes it does") {
    fr::PickupNoticeGate s_Gate;
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Show);
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Cooldown);

    s_Gate.Advance(fr::kPickupNoticeCooldownSeconds - 1.0);
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Cooldown);
    // The refused pickup does not restart its cooldown.
    CHECK(s_Gate.CooldownLeft(G(1)) == doctest::Approx(1.0));

    s_Gate.Advance(1.0);
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Show);
    // And its cooldown starts again.
    CHECK(s_Gate.CooldownLeft(G(1)) == doctest::Approx(fr::kPickupNoticeCooldownSeconds));
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Cooldown);
}

TEST_CASE("pickup notice gate: a level/wall twin counts as the same item") {
    const fr::Guid s_LevelKalmer = Id("808ebdcb-aafe-496a-9541-5903bf03c12e");
    const fr::Guid s_WallKalmer = Id("948811dd-5cf7-4f4b-9491-f1f94a000529");
    fr::PickupNoticeGate s_Gate;
    CHECK(s_Gate.Offer(s_LevelKalmer) == fr::PickupGateVerdict::Show);
    s_Gate.Advance(60.0);
    CHECK(s_Gate.Offer(s_WallKalmer) == fr::PickupGateVerdict::Cooldown);
    CHECK(s_Gate.CooldownLeft(s_WallKalmer) == doctest::Approx(fr::kPickupNoticeCooldownSeconds - 60.0));

    s_Gate.Advance(fr::kPickupNoticeCooldownSeconds);
    CHECK(s_Gate.Offer(s_WallKalmer) == fr::PickupGateVerdict::Show);
    CHECK(s_Gate.Offer(s_LevelKalmer) == fr::PickupGateVerdict::Cooldown);
}

TEST_CASE("pickup notice gate: a different item shows at once, whatever showed before") {
    fr::PickupNoticeGate s_Gate;
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Show);
    CHECK(s_Gate.Offer(G(2)) == fr::PickupGateVerdict::Show);
    s_Gate.Advance(1.0);
    CHECK(s_Gate.Offer(G(3)) == fr::PickupGateVerdict::Show);
    // Each has its own cooldown.
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Cooldown);
    CHECK(s_Gate.Offer(G(2)) == fr::PickupGateVerdict::Cooldown);
    CHECK(s_Gate.Offer(G(3)) == fr::PickupGateVerdict::Cooldown);
    CHECK(s_Gate.CooldownLeft(G(1)) == doctest::Approx(fr::kPickupNoticeCooldownSeconds - 1.0));
    CHECK(s_Gate.CooldownLeft(G(3)) == doctest::Approx(fr::kPickupNoticeCooldownSeconds));
}

TEST_CASE("pickup notice gate: frame by frame, the same item shows again after 5 minutes") {
    fr::PickupNoticeGate s_Gate;
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Show);

    // 60 frames a second.
    for (int i = 0; i < 300 * 60; ++i)
        s_Gate.Advance(1.0 / 60.0);

    CHECK(s_Gate.CooldownLeft(G(1)) < 1e-6);
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Show);
    CHECK(s_Gate.CooldownLeft(G(1)) == doctest::Approx(fr::kPickupNoticeCooldownSeconds));
}

TEST_CASE("pickup notice gate: a negative or zero step leaves the cooldown") {
    fr::PickupNoticeGate s_Gate;
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Show);
    s_Gate.Advance(-10.0);
    s_Gate.Advance(0.0);
    CHECK(s_Gate.CooldownLeft(G(1)) == doctest::Approx(fr::kPickupNoticeCooldownSeconds));
}

TEST_CASE("pickup notice gate: a new mission (or a restart) shows every item again on its first pickup") {
    fr::PickupNoticeGate s_Gate;
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Show);
    s_Gate.Advance(60.0);
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Cooldown);

    s_Gate.NewMission();
    CHECK(s_Gate.CooldownLeft(G(1)) == doctest::Approx(0.0));
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Show);
    CHECK(s_Gate.Offer(G(1)) == fr::PickupGateVerdict::Cooldown);
}

TEST_CASE("pickup notice gate: verdict names for the log") {
    CHECK(std::string(fr::PickupGateVerdictName(fr::PickupGateVerdict::Show)) == "shown");
    CHECK(std::string(fr::PickupGateVerdictName(fr::PickupGateVerdict::Cooldown)) ==
          "same item shown less than 5 minutes ago");
}

TEST_CASE(
    "pickup notice: shown for 3 seconds, an item at most once in 5 minutes, at the left edge, vertically centered") {
    CHECK(fr::kPickupNoticeSeconds == doctest::Approx(3.0));
    CHECK(fr::kPickupNoticeCooldownSeconds == doctest::Approx(300.0));
    // 24 px in at the Deck's scale; the middle of the screen's height (clear of the minimap at the bottom left and of
    // the notice cards on the right edge).
    CHECK(fr::kPickupNoticeLeftPixels == doctest::Approx(24.0));
    CHECK(fr::kPickupNoticeMiddleFraction == doctest::Approx(0.5));
    // A snug box: less padding than a line of text (ImGui's 13 px font).
    CHECK(fr::kPickupNoticePadY < 13.0f);
    CHECK(fr::kPickupNoticePadX > fr::kPickupNoticeBarPixels);
    CHECK(fr::kPickupNoticeBgAlpha == doctest::Approx(0.90));
    CHECK(fr::kPickupNoticeNameScale > 1.0f);
}

TEST_CASE("pickup notice: nothing known before Reset, nothing shown") {
    fr::PickupNoticeJudge s_Judge;
    CHECK(s_Judge.Judge(G(1), "Sieger 300 Viper").verdict == fr::PickupVerdict::Unknown);
}

TEST_CASE("pickup notice: verdict names for the log") {
    CHECK(std::string(fr::PickupVerdictName(fr::PickupVerdict::Notice)) == "not yet owned");
    CHECK(std::string(fr::PickupVerdictName(fr::PickupVerdict::OwnedTwin)) == "owned (its level/wall twin)");
}

TEST_CASE("pickup notice: the font scales with the game's 1080p UI, never below ImGui's normal size") {
    CHECK(fr::PickupNoticeFontScale(1920.0f, 1080.0f) == doctest::Approx(1.0));
    // The Deck (1280 x 800): smaller than 1080p, so the normal size.
    CHECK(fr::PickupNoticeFontScale(1280.0f, 800.0f) == doctest::Approx(1.0));
    // 4K: twice.
    CHECK(fr::PickupNoticeFontScale(3840.0f, 2160.0f) == doctest::Approx(2.0));
    // A wide screen: its height sets the scale.
    CHECK(fr::PickupNoticeFontScale(3440.0f, 1440.0f) == doctest::Approx(1440.0 / 1080.0));
    // A tall screen: its width.
    CHECK(fr::PickupNoticeFontScale(2560.0f, 2048.0f) == doctest::Approx(2560.0 / 1920.0));
    // No viewport yet.
    CHECK(fr::PickupNoticeFontScale(0.0f, 0.0f) == doctest::Approx(1.0));
}

TEST_CASE("pickup notice: a key or keycard by icon and item type, never merces") {
    CHECK(fr::PickupItemIsKey("key", "", false));
    CHECK(fr::PickupItemIsKey("Key", "", false));
    CHECK(fr::PickupItemIsKey("keycard", "", false));
    CHECK(fr::PickupItemIsKey("QuestItem", "eOther_Keycard_A", false));
    CHECK_FALSE(fr::PickupItemIsKey("melee", "", false));
    CHECK_FALSE(fr::PickupItemIsKey("QuestItem", "eOther_Generic", false));
    CHECK_FALSE(fr::PickupItemIsKey("key", "", true));
    CHECK_FALSE(fr::PickupItemIsKey("Key", "", true));
    CHECK_FALSE(fr::PickupItemIsKey("keycard", "", true));
    CHECK_FALSE(fr::PickupItemIsKey("QuestItem", "eOther_Keycard_A", true));
}

TEST_CASE("pickup notice: an item 47 carries now, by id, by name or as its twin, after the owned checks") {
    fr::PickupNoticeJudge s_Judge = MakeJudge({G(1)});
    const std::vector<fr::Guid> s_Carried = {G(2), G(6)};
    CHECK(s_Judge.Judge(G(2), "", s_Carried).verdict == fr::PickupVerdict::Carried);
    // The same pro.repo name as a carried item.
    CHECK(s_Judge.Judge(G(5), "", s_Carried).verdict == fr::PickupVerdict::Carried);
    // The owned lists come first.
    CHECK(s_Judge.Judge(G(1), "", s_Carried).verdict == fr::PickupVerdict::OwnedId);
    CHECK(s_Judge.Judge(G(2), "").verdict == fr::PickupVerdict::Notice);
    CHECK(fr::PickupVerdictName(fr::PickupVerdict::Carried) == std::string("on 47 now"));

    const fr::Guid s_LevelKalmer = Id("808ebdcb-aafe-496a-9541-5903bf03c12e");
    const fr::Guid s_WallKalmer = Id("948811dd-5cf7-4f4b-9491-f1f94a000529");
    fr::PickupNoticeJudge s_Twins;
    s_Twins.Reset({{s_LevelKalmer, Facts("Kalmer level", 3)}, {s_WallKalmer, Facts("Kalmer wall", 2)}}, {});
    const std::vector<fr::Guid> s_Wall = {s_WallKalmer};
    CHECK(s_Twins.Judge(s_LevelKalmer, "", s_Wall).verdict == fr::PickupVerdict::Carried);
    CHECK(s_Twins.Facts(s_LevelKalmer) != nullptr);
    CHECK(s_Twins.Facts(G(99)) == nullptr);
}

TEST_CASE("pickup notice: a judge that cannot be built names what is lost, by the features on") {
    CHECK(fr::PickupJudgeLostText(true, false) == "no pickup notices this mission");
    CHECK(fr::PickupJudgeLostText(false, true) == "no NPC labels this mission");
    CHECK(fr::PickupJudgeLostText(true, true) == "no pickup notices or NPC labels this mission");
}

TEST_CASE("pickup briefcase: a delivery is new once per mission, whatever the game signals again") {
    fr::PickupBriefcaseMarks s_Marks;
    CHECK(s_Marks.NewDelivery(0x1000));
    CHECK_FALSE(s_Marks.NewDelivery(0x1000));
    CHECK(s_Marks.NewDelivery(0x2000));

    s_Marks.NewMission();
    CHECK(s_Marks.NewDelivery(0x1000));
}

TEST_CASE("pickup briefcase: a noticed item's take-out shows no second notice; its later pickups are ordinary") {
    fr::PickupBriefcaseMarks s_Marks;
    CHECK_FALSE(s_Marks.TakeOut(G(1))); // never delivered: an ordinary pickup

    s_Marks.Mark(G(1));
    CHECK(s_Marks.Marked() == 1);
    CHECK_FALSE(s_Marks.TakeOut(G(2))); // another item
    CHECK(s_Marks.TakeOut(G(1)));       // 47 takes it out of the briefcase
    CHECK(s_Marks.Marked() == 0);
    CHECK_FALSE(s_Marks.TakeOut(G(1))); // dropped and picked up again: the gate's cooldown decides
}

TEST_CASE("pickup briefcase: two deliveries of one item are two take-outs") {
    fr::PickupBriefcaseMarks s_Marks;
    s_Marks.Mark(G(1));
    s_Marks.Mark(G(1));
    CHECK(s_Marks.TakeOut(G(1)));
    CHECK(s_Marks.TakeOut(G(1)));
    CHECK_FALSE(s_Marks.TakeOut(G(1)));
}

TEST_CASE("pickup briefcase: a level/wall twin is the same item") {
    const fr::Guid s_LevelKalmer = Id("808ebdcb-aafe-496a-9541-5903bf03c12e");
    const fr::Guid s_WallKalmer = Id("948811dd-5cf7-4f4b-9491-f1f94a000529");
    fr::PickupBriefcaseMarks s_Marks;
    s_Marks.Mark(s_WallKalmer);
    CHECK(s_Marks.TakeOut(s_LevelKalmer));
    CHECK(s_Marks.Marked() == 0);
}

TEST_CASE("pickup briefcase: a new mission forgets the marks") {
    fr::PickupBriefcaseMarks s_Marks;
    s_Marks.Mark(G(1));
    s_Marks.NewMission();
    CHECK(s_Marks.Marked() == 0);
    CHECK_FALSE(s_Marks.TakeOut(G(1)));
}
