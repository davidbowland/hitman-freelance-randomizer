#include "doctest.h"

#include "OwnershipState.h"

#include <stdexcept>
#include <string>

namespace {

const std::string kWall = "3c52b8c3-f4a5-4fcd-ae16-ff45b56d4351";
const std::string kPacked = "d3387f28-866d-4262-88cb-6e5b1076bac0";

std::string CpdSet(const std::string& p_Packed) {
    return R"({"Name":"CpdSet","Value":{"InventoryItems":[")" + p_Packed + R"("],"PersistentItems":[")" + kWall +
           R"("],"OptinPayoutObjective":7}})";
}

std::string CaseSet() {
    return R"({"Name":"CpdSet","Value":{"TransientItems":[")" + kPacked + R"("]}})";
}

// The state after a game restart: saved and read back.
fr::OwnershipState Reloaded(const fr::OwnershipState& p_State) {
    fr::OwnershipState s_Back;
    s_Back.LoadFileText(p_State.FileText());
    return s_Back;
}

size_t PackedCount(const fr::LoadoutState& p_State) {
    const auto* s_List = p_State.List("InventoryItems");
    return s_List ? s_List->size() : 0;
}

} // namespace

TEST_CASE("ownership state: the first mission load freezes the departure snapshot") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CpdSet(kPacked), false, 10);

    CHECK(s_State.FreezeForMission());
    REQUIRE(s_State.departure);
    CHECK(PackedCount(*s_State.departure) == 1);
    CHECK_FALSE(s_State.safehouseCpdSinceFreeze);
}

TEST_CASE("ownership state: a restart keeps the snapshot even after mission CpdSets") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 10);
    REQUIRE(s_State.FreezeForMission());

    // The mission empties the packed list; the restart must still plan from the departure.
    s_State.ApplyCpdSet(R"({"Name":"CpdSet","Value":{"InventoryItems":[]}})", false, 20);
    CHECK(PackedCount(s_State.live) == 0);

    CHECK_FALSE(s_State.FreezeForMission());
    REQUIRE(s_State.departure);
    CHECK(PackedCount(*s_State.departure) == 1);
}

TEST_CASE("ownership state: a safehouse change since the freeze freezes again") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 10);
    REQUIRE(s_State.FreezeForMission());

    s_State.ApplyCpdSet(R"({"Name":"CpdSet","Value":{"InventoryItems":[]}})", true, 30);
    CHECK(s_State.safehouseCpdSinceFreeze);

    CHECK(s_State.FreezeForMission());
    REQUIRE(s_State.departure);
    CHECK(PackedCount(*s_State.departure) == 0);
    CHECK(s_State.departure->updatedUnix == 30);
}

TEST_CASE("ownership state: a CpdSet is dirty only when it merged something") {
    fr::OwnershipState s_State;

    const fr::OwnershipApply s_Nothing = s_State.ApplyCpdSet(R"({"Name":"CpdSet","Value":{"MyMoney":5}})", true, 50);
    CHECK_FALSE(s_Nothing.dirty);
    CHECK(s_State.live.updatedUnix == 0);
    CHECK_FALSE(s_State.safehouseCpdSinceFreeze);

    const fr::OwnershipApply s_Mission = s_State.ApplyCpdSet(CpdSet(kPacked), false, 60);
    CHECK(s_Mission.dirty);
    CHECK_FALSE(s_Mission.merge.lists.empty());
    CHECK(s_State.live.updatedUnix == 60);
    CHECK_FALSE(s_State.safehouseCpdSinceFreeze); // a mission's CpdSet does not stale the departure

    const fr::OwnershipApply s_Safehouse = s_State.ApplyCpdSet(CpdSet(kPacked), true, 70);
    CHECK(s_Safehouse.dirty);
    CHECK(s_State.live.updatedUnix == 70);
    CHECK(s_State.safehouseCpdSinceFreeze);
}

TEST_CASE("ownership state: gear slots count only in the safehouse and only when changed") {
    fr::OwnershipState s_State;
    const std::string s_Fifteen = R"({"Name":"GearSlotsTotal","Value":"15"})";

    const fr::OwnershipApply s_InMission = s_State.ApplyGearSlots(true, s_Fifteen, false, 5);
    CHECK_FALSE(s_InMission.dirty);
    CHECK_FALSE(s_State.live.slotsTotal);

    const fr::OwnershipApply s_First = s_State.ApplyGearSlots(true, s_Fifteen, true, 6);
    CHECK(s_First.dirty);
    CHECK_FALSE(s_First.slotsWas);
    CHECK(s_State.live.slotsTotal == std::optional<int32_t>(15));
    CHECK_FALSE(s_State.live.slotsUsed);
    CHECK(s_State.live.updatedUnix == 6);
    CHECK(s_State.safehouseCpdSinceFreeze);

    s_State.safehouseCpdSinceFreeze = false;
    const fr::OwnershipApply s_Same = s_State.ApplyGearSlots(true, s_Fifteen, true, 7);
    CHECK_FALSE(s_Same.dirty);
    CHECK(s_State.live.updatedUnix == 6);
    CHECK_FALSE(s_State.safehouseCpdSinceFreeze);

    const fr::OwnershipApply s_Used = s_State.ApplyGearSlots(false, R"({"Name":"GearSlotsUsed","Value":"3"})", true, 8);
    CHECK(s_Used.dirty);
    CHECK(s_State.live.slotsUsed == std::optional<int32_t>(3));

    const fr::OwnershipApply s_Changed =
        s_State.ApplyGearSlots(true, R"({"Name":"GearSlotsTotal","Value":"16"})", true, 9);
    CHECK(s_Changed.dirty);
    CHECK(s_Changed.slotsWas == std::optional<int32_t>(15));
    CHECK(s_State.live.slotsTotal == std::optional<int32_t>(16));
}

TEST_CASE("ownership state: the state file round trip keeps live, departure and the meta flag") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 100);
    s_State.ApplyGearSlots(true, R"({"Name":"GearSlotsTotal","Value":"15"})", true, 101);
    REQUIRE(s_State.FreezeForMission());
    s_State.ApplyCpdSet(R"({"Name":"CpdSet","Value":{"InventoryItems":[]}})", true, 200);
    REQUIRE(s_State.safehouseCpdSinceFreeze);

    const std::string s_Text = s_State.FileText();
    CHECK(s_Text.starts_with(std::string(fr::LoadoutStateHeader()) + "\n"));
    CHECK(s_Text.ends_with("meta.safehouse_cpd_since_freeze=1\n"));

    // Another section's lines follow in the file; they are not the ownership state's.
    fr::OwnershipState s_Back;
    s_Back.LoadFileText(s_Text + "loan.0=" + kWall + "\n");

    CHECK(s_Back.live.lists == s_State.live.lists);
    CHECK(s_Back.live.ints == s_State.live.ints);
    CHECK(s_Back.live.slotsTotal == std::optional<int32_t>(15));
    CHECK(s_Back.live.updatedUnix == 200);
    REQUIRE(s_Back.departure);
    CHECK(s_Back.departure->lists == s_State.departure->lists);
    CHECK(s_Back.departure->updatedUnix == 101);
    CHECK(s_Back.safehouseCpdSinceFreeze);
    CHECK(s_Back.FileText() == s_Text);
}

TEST_CASE("ownership state: the round trip without a departure snapshot keeps none") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CpdSet(kPacked), false, 100);
    REQUIRE_FALSE(s_State.departure);

    const std::string s_Text = s_State.FileText();
    CHECK(s_Text.ends_with("meta.safehouse_cpd_since_freeze=0\n"));

    fr::OwnershipState s_Back;
    s_Back.departure = s_State.live; // a stale snapshot is replaced by the file's (none)
    s_Back.safehouseCpdSinceFreeze = true;
    s_Back.LoadFileText(s_Text);

    CHECK_FALSE(s_Back.departure);
    CHECK_FALSE(s_Back.safehouseCpdSinceFreeze);
    CHECK(PackedCount(s_Back.live) == 1);
    CHECK(s_Back.FileText() == s_Text);
}

TEST_CASE("ownership state: a file without a live section keeps the live state") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CpdSet(kPacked), false, 100);

    s_State.LoadFileText("garbage");
    CHECK(PackedCount(s_State.live) == 1);
    CHECK(s_State.live.updatedUnix == 100);
}

TEST_CASE("ownership state: a heal in the safehouse marks the case stale, through the freeze and the file") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CaseSet(), true, 10);
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 10);
    CHECK_FALSE(s_State.live.caseStale);

    // A hand-out that matches the record says nothing against the case.
    s_State.HealInventoryItems({*fr::ParseGuid(kPacked)}, {}, false, 20);
    CHECK_FALSE(s_State.live.caseStale);

    s_State.HealInventoryItems({}, {}, false, 20);
    s_State = Reloaded(s_State);
    CHECK(s_State.live.caseStale);

    // A CpdSet without the case doesn't settle it.
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 30);
    REQUIRE(s_State.FreezeForMission());
    s_State = Reloaded(s_State);
    CHECK(s_State.departure->caseStale);

    // The mission's save carries the case: the next departure has it right, this one (a restart) doesn't.
    s_State.ApplyCpdSet(CaseSet(), false, 40);
    s_State = Reloaded(s_State);
    CHECK_FALSE(s_State.live.caseStale);
    CHECK(s_State.departure->caseStale);
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 50);
    REQUIRE(s_State.FreezeForMission());
    CHECK_FALSE(s_State.departure->caseStale);
}

TEST_CASE("ownership state: a case list merged before the departure settles a heal") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 10);
    s_State.HealInventoryItems({}, {}, false, 20);
    REQUIRE(s_State.live.caseStale);
    s_State.ApplyCpdSet(CaseSet(), true, 30);
    REQUIRE(s_State.FreezeForMission());
    s_State = Reloaded(s_State);
    CHECK_FALSE(s_State.departure->caseStale);
}

TEST_CASE("ownership state: a heal in the mission marks the departure it comes after") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CaseSet(), true, 10);
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 10);
    REQUIRE(s_State.FreezeForMission());
    fr::OwnershipState s_Newer = s_State;

    s_State.HealInventoryItems({}, {}, true, 20);
    s_State = Reloaded(s_State);
    CHECK(s_State.departure->caseStale);
    CHECK(s_State.live.caseStale);
    CHECK_FALSE(s_State.FreezeForMission()); // a restart
    CHECK(s_State.departure->caseStale);

    // The live case is newer than the departure's: only the departure's is stale.
    s_Newer.ApplyCpdSet(R"({"Name":"CpdSet","Value":{"TransientItems":[]}})", false, 15);
    s_Newer.HealInventoryItems({}, {}, true, 20);
    CHECK(s_Newer.departure->caseStale);
    CHECK_FALSE(s_Newer.live.caseStale);
}

TEST_CASE("ownership state: a file from before the stale case mark reads as not stale") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 10);
    s_State.HealInventoryItems({}, {}, false, 20);
    REQUIRE(s_State.live.caseStale);

    s_State.LoadFileText(std::string(fr::LoadoutStateHeader()) + "\nlive.list.TransientItems=" + kPacked +
                         "\nlive.updated=5\ndeparture.list.TransientItems=" + kPacked + "\ndeparture.updated=5\n");
    REQUIRE(s_State.departure);
    CHECK_FALSE(s_State.live.caseStale);
    CHECK_FALSE(s_State.departure->caseStale);
}

TEST_CASE("ownership state: a pause marks the case once, and only a new case list clears it") {
    fr::OwnershipState s_State;
    CHECK_FALSE(s_State.MarkCaseStale()); // nothing stored: no file to write
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 10);
    CHECK_FALSE(s_State.MarkCaseStale()); // no case list
    s_State.ApplyCpdSet(CaseSet(), true, 10);
    REQUIRE(s_State.FreezeForMission());

    CHECK(s_State.MarkCaseStale());
    s_State = Reloaded(s_State);
    CHECK_FALSE(s_State.MarkCaseStale()); // the next paused start writes nothing
    CHECK(s_State.live.caseStale);
    CHECK(s_State.departure->caseStale);

    // A new case for the live state only: the next pause marks that one again.
    s_State.ApplyCpdSet(CaseSet(), false, 20);
    CHECK_FALSE(s_State.live.caseStale);
    CHECK(s_State.departure->caseStale);
    CHECK(s_State.MarkCaseStale());
    CHECK(s_State.live.caseStale);
}

TEST_CASE("ownership state: a start with the mod off marks the file's cases and keeps every other line") {
    fr::OwnershipState s_State;
    s_State.ApplyCpdSet(CpdSet(kPacked), true, 10);
    s_State.ApplyCpdSet(CaseSet(), true, 11);
    REQUIRE(s_State.FreezeForMission());
    const std::string s_Loans = "loan=" + kWall + ",0,11,Knife\nunknown=1";

    // As written, and with the last line's end missing.
    for (const std::string& s_End : {std::string("\n"), std::string()}) {
        const std::string s_File = s_State.FileText() + s_Loans + s_End;
        const auto s_Marked = fr::MarkFileCaseStale(s_File);
        REQUIRE(s_Marked);
        CHECK(s_Marked->starts_with(s_State.FileText() + s_Loans + "\n"));

        fr::OwnershipState s_Back;
        s_Back.LoadFileText(*s_Marked);
        CHECK(s_Back.live.caseStale);
        REQUIRE(s_Back.departure);
        CHECK(s_Back.departure->caseStale);
        CHECK(s_Back.live.lists == s_State.live.lists);
        CHECK(s_Back.departure->lists == s_State.departure->lists);
        CHECK(s_Back.live.updatedUnix == 11);

        CHECK_FALSE(fr::MarkFileCaseStale(*s_Marked)); // the next start with it off writes nothing
    }

    // Nothing to mark: no text, not a state file, no case list.
    CHECK_FALSE(fr::MarkFileCaseStale(""));
    CHECK_FALSE(fr::MarkFileCaseStale("live.list.TransientItems=" + kPacked + "\n"));
    fr::OwnershipState s_NoCase;
    s_NoCase.ApplyCpdSet(CpdSet(kPacked), true, 10);
    CHECK_FALSE(fr::MarkFileCaseStale(s_NoCase.FileText()));
}

TEST_CASE("apply once around: the hook calls apply once") {
    int s_Applied = 0;
    int s_SeenInHook = -1;
    fr::ApplyOnceAround(
        [&](const std::function<void()>& p_ApplyOnce) {
            p_ApplyOnce();
            s_SeenInHook = s_Applied;
        },
        [&] { ++s_Applied; });
    CHECK(s_SeenInHook == 1);
    CHECK(s_Applied == 1);
}

TEST_CASE("apply once around: a hook that skips apply still gets it applied after") {
    int s_Applied = 0;
    int s_SeenInHook = -1;
    fr::ApplyOnceAround([&](const std::function<void()>&) { s_SeenInHook = s_Applied; }, [&] { ++s_Applied; });
    CHECK(s_SeenInHook == 0);
    CHECK(s_Applied == 1);
}

TEST_CASE("apply once around: a hook that calls apply twice applies once") {
    int s_Applied = 0;
    fr::ApplyOnceAround(
        [&](const std::function<void()>& p_ApplyOnce) {
            p_ApplyOnce();
            p_ApplyOnce();
        },
        [&] { ++s_Applied; });
    CHECK(s_Applied == 1);
}

TEST_CASE("apply once around: a hook that throws still applies once and the exception goes on") {
    int s_Applied = 0;
    CHECK_THROWS_AS(fr::ApplyOnceAround([](const std::function<void()>&) { throw std::runtime_error("hook"); },
                                        [&] { ++s_Applied; }),
                    std::runtime_error);
    CHECK(s_Applied == 1);

    // Thrown after applying: still once.
    CHECK_THROWS_AS(fr::ApplyOnceAround(
                        [](const std::function<void()>& p_ApplyOnce) {
                            p_ApplyOnce();
                            throw std::runtime_error("hook");
                        },
                        [&] { ++s_Applied; }),
                    std::runtime_error);
    CHECK(s_Applied == 2);
}
