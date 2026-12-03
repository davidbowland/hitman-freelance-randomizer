#include "doctest.h"

#include "CrateItems.h"
#include "Entitlements.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {

fr::Guid G(const char* text) {
    return *fr::ParseGuid(text);
}

// The lost-items case (docs/research/lost-items/NOTES.md): the saved InventoryItems in order.
const fr::Guid kEmetic = G("bbfeb648-7a9b-4fba-a5d4-7fdf84ad0017");
const fr::Guid kRope = G("33372b70-89ab-4e1c-8b07-bbb7aa2625d2");
const fr::Guid kPyro = G("7638f4e3-5e49-457f-a554-b117106ee60c"); // (Gadget) Rockstar_Pyro, H3_VANITY_EG06
const fr::Guid kSieker = G("351c144c-8687-426a-a6f0-c4abd7021062");
const fr::Guid kComic = G("2c2a654e-9faa-42ee-a1aa-2d84b1df06de"); // a stand-in id of an owned pack's item

} // namespace

TEST_CASE("entitlements: the book learns per pack, a true reading wins") {
    fr::EntitlementBook s_Book;
    CHECK(s_Book.Of("") == fr::Entitled::Yes); // the base game needs none
    CHECK(s_Book.Of("H3_VANITY_EG06") == fr::Entitled::Unknown);

    CHECK(s_Book.Learn("", false) == fr::EntitlementBook::Learned::Ignored);
    CHECK(s_Book.Learn("H3_VANITY_EG06", false) == fr::EntitlementBook::Learned::New);
    CHECK(s_Book.Of("H3_VANITY_EG06") == fr::Entitled::No);
    CHECK(s_Book.Learn("H3_VANITY_EG06", false) == fr::EntitlementBook::Learned::Same);

    CHECK(s_Book.Learn("H3_VANITY_EG05", true) == fr::EntitlementBook::Learned::New);
    // A false reading after a true one (a flag read before the game set it) never sticks.
    CHECK(s_Book.Learn("H3_VANITY_EG05", false) == fr::EntitlementBook::Learned::Same);
    CHECK(s_Book.Of("H3_VANITY_EG05") == fr::Entitled::Yes);

    // A true reading after a false one: owned after all.
    CHECK(s_Book.Learn("H3_VANITY_EG06", true) == fr::EntitlementBook::Learned::Changed);
    CHECK(s_Book.Of("H3_VANITY_EG06") == fr::Entitled::Yes);
}

TEST_CASE("entitlements: the book round-trips through its file text") {
    fr::EntitlementBook s_Book;
    s_Book.Learn("H3_VANITY_EG06", false);
    s_Book.Learn("H3_VANITY_EG05", true);
    s_Book.Learn("LOCATION_GOLDEN", true);
    CHECK(s_Book.Serialize() == "H3_VANITY_EG05=1,H3_VANITY_EG06=0,LOCATION_GOLDEN=1");

    const fr::EntitlementBook s_Back = fr::EntitlementBook::Parse(s_Book.Serialize());
    CHECK(s_Back.Serialize() == s_Book.Serialize());

    // Malformed entries are skipped; spaces and a CR are trimmed.
    const fr::EntitlementBook s_Messy = fr::EntitlementBook::Parse(" A=1, B=2,=0,C,D=0\r");
    CHECK(s_Messy.Serialize() == "A=1,D=0");
    CHECK(fr::EntitlementBook::Parse("").empty());

    CHECK(fr::DescribeEntitlementBook({}) == "none learned");
    CHECK(fr::DescribeEntitlementBook(s_Book) == "owned: H3_VANITY_EG05, LOCATION_GOLDEN; not owned: H3_VANITY_EG06");
}

TEST_CASE("entitlements: an item's own flag first, else the book; the base game always") {
    fr::EntitlementBook s_Book;
    s_Book.Learn("H3_VANITY_EG06", false);
    s_Book.Learn("H3_VANITY_EG05", true);

    CHECK(fr::JudgeEntitled("", false, s_Book) == fr::Entitled::Yes); // no pack: a stray flag is ignored
    CHECK(fr::JudgeEntitled("H3_VANITY_EG05", false, s_Book) == fr::Entitled::No);
    CHECK(fr::JudgeEntitled("H3_VANITY_EG06", true, s_Book) == fr::Entitled::Yes);
    CHECK(fr::JudgeEntitled("H3_VANITY_EG06", std::nullopt, s_Book) == fr::Entitled::No);
    CHECK(fr::JudgeEntitled("H3_ET_SHAMROCK", std::nullopt, s_Book) == fr::Entitled::Unknown);

    // Crates offer only what is entitled for sure.
    CHECK(fr::CrateMayOffer(fr::Entitled::Yes));
    CHECK_FALSE(fr::CrateMayOffer(fr::Entitled::No));
    CHECK_FALSE(fr::CrateMayOffer(fr::Entitled::Unknown));
}

TEST_CASE("entitlements: the saved list's unentitled ids are removed, in order, never a wall item or a guess") {
    fr::EntitlementBook s_Book;
    s_Book.Learn("H3_VANITY_EG06", false);
    s_Book.Learn("H3_VANITY_EG05", true);
    const std::map<fr::Guid, std::string> s_Packs {
        {kPyro, "H3_VANITY_EG06"}, {kComic, "H3_VANITY_EG05"}, {kSieker, "H3_ET_SHAMROCK"}};

    const std::vector<fr::Guid> s_Saved {kEmetic, kRope, kPyro, kSieker, kComic, kPyro};
    const std::vector<fr::HandoutCheck> s_Checks = fr::CheckHandoutIds(s_Saved, s_Packs, s_Book, {});
    REQUIRE(s_Checks.size() == 5); // each id once
    CHECK(s_Checks[0].entitled == fr::Entitled::Yes);
    CHECK(s_Checks[2].id == kPyro);
    CHECK(s_Checks[2].entitlement == "H3_VANITY_EG06");
    CHECK(s_Checks[2].removal == fr::HandoutRemoval::Unentitled);
    CHECK(s_Checks[3].entitled == fr::Entitled::Unknown); // unknown pack: kept
    CHECK(s_Checks[3].removal == fr::HandoutRemoval::Keep);
    CHECK(s_Checks[4].removal == fr::HandoutRemoval::Keep);
    CHECK(fr::HandoutRemovals(s_Checks) == std::vector<fr::Guid> {kPyro});

    // On the gear wall: the player has it, so it is kept whatever the book says.
    const std::vector<fr::Guid> s_Wall {kPyro};
    const std::vector<fr::HandoutCheck> s_WallChecks = fr::CheckHandoutIds(s_Saved, s_Packs, s_Book, s_Wall);
    CHECK(s_WallChecks[2].removal == fr::HandoutRemoval::OnWall);
    CHECK(fr::HandoutRemovals(s_WallChecks).empty());

    // An empty book removes nothing.
    CHECK(fr::HandoutRemovals(fr::CheckHandoutIds(s_Saved, s_Packs, {}, {})).empty());
}

TEST_CASE("entitlements: the hand-out watch reports a stall once, on the last id") {
    fr::HandoutWatch s_Watch;
    s_Watch.Emitted(kEmetic);
    s_Watch.Emitted(kRope);
    s_Watch.Landed(kEmetic);
    s_Watch.Landed(kRope);
    s_Watch.Emitted(kPyro);

    // Game time before scene playing does not count.
    s_Watch.Advance(100.0, false);
    CHECK_FALSE(s_Watch.TakeStall());

    s_Watch.Advance(fr::kHandoutStallSeconds - 1.0, true);
    CHECK_FALSE(s_Watch.TakeStall());
    s_Watch.Advance(1.0, true);
    const std::optional<fr::Guid> s_Stall = s_Watch.TakeStall();
    REQUIRE(s_Stall);
    CHECK(*s_Stall == kPyro);
    CHECK_FALSE(s_Watch.IsLanded(2));
    CHECK(s_Watch.stalled());
    CHECK_FALSE(s_Watch.TakeStall()); // once
    CHECK(s_Watch.NotLanded() == std::vector<fr::Guid> {kPyro});
    CHECK(fr::DescribeHandout(s_Watch) ==
          "3 handed out, 2 landed (ItemPickedUp), NO OnDone: stalled on 7638f4e3-5e49-457f-a554-b117106ee60c");
}

TEST_CASE("entitlements: a hand-out that moves on or ends never stalls") {
    fr::HandoutWatch s_Watch;
    CHECK_FALSE(s_Watch.TakeStall()); // nothing handed out
    s_Watch.Advance(60.0, true);
    CHECK_FALSE(s_Watch.TakeStall());

    s_Watch.Emitted(kEmetic);
    s_Watch.Advance(fr::kHandoutStallSeconds - 1.0, true);
    s_Watch.Emitted(kRope); // the next id resets the clock
    s_Watch.Advance(fr::kHandoutStallSeconds - 1.0, true);
    CHECK_FALSE(s_Watch.TakeStall());

    s_Watch.Done();
    s_Watch.Advance(100.0, true);
    CHECK_FALSE(s_Watch.TakeStall());
    CHECK(fr::DescribeHandout(s_Watch) == "2 handed out, 0 landed (ItemPickedUp), OnDone");

    // Two copies of one id: each landing lands one.
    fr::HandoutWatch s_Twice;
    s_Twice.Emitted(kRope);
    s_Twice.Emitted(kRope);
    s_Twice.Landed(kRope);
    CHECK(s_Twice.landed() == 1);
    s_Twice.Landed(kRope);
    s_Twice.Landed(kRope);
    CHECK(s_Twice.landed() == 2);
    s_Twice.Reset();
    CHECK(s_Twice.emitted() == 0);
}

TEST_CASE("entitlements: a stall means unentitled only for an unlanded pack item not known owned, off the wall") {
    fr::EntitlementBook s_Book;
    s_Book.Learn("H3_VANITY_EG05", true);
    s_Book.Learn("H3_VANITY_EG06", false);

    CHECK(fr::StallMeansUnentitled("H3_VANITY_EG06", false, false, {}));     // unknown pack: the stall is the proof
    CHECK(fr::StallMeansUnentitled("H3_VANITY_EG06", false, false, s_Book)); // known not owned
    CHECK_FALSE(fr::StallMeansUnentitled("", false, false, s_Book));         // base game
    CHECK_FALSE(fr::StallMeansUnentitled("H3_VANITY_EG05", false, false, s_Book)); // owned
    CHECK_FALSE(fr::StallMeansUnentitled("H3_VANITY_EG06", true, false, s_Book));  // it landed
    CHECK_FALSE(fr::StallMeansUnentitled("H3_VANITY_EG06", false, true, s_Book));  // on the gear wall
}

TEST_CASE("entitlements: crate pools leave out items not entitled") {
    const auto s_Make = [](const char* id, const char* name, bool entitled) {
        fr::CrateCandidate s_Item;
        s_Item.item = G(id);
        s_Item.name = name;
        s_Item.icon = "distraction";
        s_Item.loaded = true;
        s_Item.onMap = true;
        s_Item.entitled = entitled;
        return s_Item;
    };
    const std::vector<fr::CrateCandidate> s_Candidates {
        s_Make("7638f4e3-5e49-457f-a554-b117106ee60c", "(Gadget) Rockstar_Pyro", false),
        s_Make("00000000-0000-0000-0000-000000000001", "Apple", true),
        s_Make("00000000-0000-0000-0000-000000000002", "Coin", true),
    };

    const fr::CratePools s_Pools = fr::BuildCratePools(s_Candidates, {}, true);
    CHECK(s_Pools.unentitled == 1);
    CHECK(s_Pools.regular.size() == 2);
    CHECK(std::find(s_Pools.regular.begin(), s_Pools.regular.end(), size_t {0}) == s_Pools.regular.end());
    CHECK(fr::DescribeCratePools(s_Pools).find(", 1 not entitled (packs you don't own)") != std::string::npos);
}
