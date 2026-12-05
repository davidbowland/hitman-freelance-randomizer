#include "doctest.h"

#include "SupplierForcePick.h"
#include "SupplierRules.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace {

// The slots JudgeForcePick would force, in order.
std::vector<size_t> SlotsToForce(const std::vector<fr::ForcePickSlot>& slots) {
    std::vector<size_t> out;

    for (size_t i = 0; i < slots.size(); ++i) {
        if (fr::JudgeForcePick(slots[i]) == fr::ForcePickVerdict::Force)
            out.push_back(i);
    }

    return out;
}

// The alternative-stand offers among these positions of the options in no
// selector (count of them: the layout), as StockSteer counts them.
size_t StandOffers(const std::vector<size_t>& positions, size_t count) {
    size_t out = 0;

    for (const size_t s_Position : positions)
        out += fr::IsAlternativeStandBlock(fr::LooseBlockOf(s_Position, count)) ? 1 : 0;

    return out;
}

// A visit's five gun selectors (AR, sniper, pistol, SMG, shotgun): each
// picked (OnPickDone) or, for the pistol, silent with 35 eligible pistols.
std::vector<fr::ForcePickSlot> Visit(bool pistolSilent, size_t standOffers) {
    std::vector<fr::ForcePickSlot> s_Slots(5, fr::ForcePickSlot {1, 0, true, 13, false, standOffers});

    if (pistolSilent)
        s_Slots[2] = {0, 0, false, 35, false, standOffers};

    return s_Slots;
}

// Positions of offered items (the copy is not logged; every copy of an item
// sits on the same kind of stand, see "every copy ..." below). 287 layout:
// Tools categories at 66, 78, 150 (Coin +0, Lock pick +3, Crowbar +4, Kalmer 2
// +9), Melee at 90, 162 (Tonfa +26, Ancestral Knife +40, Katana Engraved +15,
// Shuriken +43), Consumables at 1, 222 (Breach Charge +11, Remote Explosive
// S3 +15, Explosive Pen +31, Lethal Poison Syringe Antique +29). 279 layout:
// Tools at 64, 76, 146, Consumables at 1, 216 (Breach Charge +10, Remote
// Explosive S3 +14).
constexpr size_t kCoin287 = 78, kCrowbar287 = 82, kLockpick287 = 69, kKalmer287 = 87;
constexpr size_t kTonfa287 = 116, kAncestralKnife287 = 202, kKatana287 = 105, kShuriken287 = 133;
constexpr size_t kBreach287 = 233, kRemoteS3_287 = 16, kPen287 = 253, kLethalSyringe287 = 251;
constexpr size_t kCoin279 = 76, kCrowbar279 = 80, kBreach279 = 226, kRemoteS3_279 = 15;

} // namespace

TEST_CASE("force pick: only a silent slot with eligible guns that never picked is forced") {
    // Game data, Mumbai: #8, #7, #4, #5 sent OnPickFailed twice (no eligible
    // gun), #6 (pistol, 6 eligible) sent nothing.
    const std::vector<fr::ForcePickSlot> s_Slots {
        {0, 2, false, 0, false}, // #4 assault rifle
        {0, 2, false, 0, false}, // #5 sniper
        {0, 0, false, 6, false}, // #6 pistol: silent
        {0, 2, false, 0, false}, // #7 SMG
        {0, 2, false, 0, false}, // #8 shotgun
    };
    CHECK(SlotsToForce(s_Slots) == std::vector<size_t> {2});
}

TEST_CASE("force pick: forced only when unanswered, never picked, something eligible and not yet forced") {
    // Answered in this burst (either signal): never forced.
    CHECK(fr::JudgeForcePick({1, 0, false, 6, false}) == fr::ForcePickVerdict::Signaled);
    CHECK(fr::JudgeForcePick({0, 1, false, 6, false}) == fr::ForcePickVerdict::Signaled);
    // Picked in an earlier visit: never forced again.
    CHECK(fr::JudgeForcePick({0, 0, true, 6, false}) == fr::ForcePickVerdict::PickedBefore);
    // Nothing eligible: silent is as good as failed.
    CHECK(fr::JudgeForcePick({0, 0, false, 0, false}) == fr::ForcePickVerdict::NoEligible);
    // Once per burst.
    CHECK(fr::JudgeForcePick({0, 0, false, 6, true}) == fr::ForcePickVerdict::AlreadyForced);
    // One eligible gun is enough.
    CHECK(fr::JudgeForcePick({0, 0, false, 1, false}) == fr::ForcePickVerdict::Force);
    CHECK(SlotsToForce({}).empty());
}

TEST_CASE("force pick: never when the supplier filled its stands with other items") {
    // Game data, Ambrose Island: the pistol selector (2 eligible) stayed
    // silent while (COMIC) Knife (block E) and (COMIC) Sword (block C) were
    // offered; the forced Pick put the Hero 50AE on a stand that held one.
    const std::vector<fr::ForcePickSlot> s_Slots {
        {0, 3, false, 0, false, 2}, // #0 assault rifle
        {0, 3, false, 0, false, 2}, // #1 sniper
        {0, 0, false, 2, false, 2}, // #2 pistol: silent
        {0, 3, false, 0, false, 2}, // #3 SMG
        {1, 0, false, 1, false, 2}, // #4 shotgun
    };
    CHECK(SlotsToForce(s_Slots).empty());
    CHECK(fr::JudgeForcePick(s_Slots[2]) == fr::ForcePickVerdict::StandFilled);
    // The other verdicts come first: StandFilled is only for a slot that would be forced.
    CHECK(fr::JudgeForcePick({0, 3, false, 0, false, 2}) == fr::ForcePickVerdict::Signaled);
    CHECK(fr::JudgeForcePick({0, 0, false, 0, false, 2}) == fr::ForcePickVerdict::NoEligible);
    CHECK(fr::JudgeForcePick({0, 0, true, 2, false, 2}) == fr::ForcePickVerdict::PickedBefore);
    // Mumbai (no alternative stand offered): still forced.
    CHECK(fr::JudgeForcePick({0, 0, false, 6, false, 0}) == fr::ForcePickVerdict::Force);
    CHECK(std::string_view(fr::ForcePickVerdictText(fr::ForcePickVerdict::StandFilled)).find("left alone") !=
          std::string_view::npos);
}

TEST_CASE("force pick: the alternative stands are the melee blocks C and E") {
    CHECK_FALSE(fr::IsAlternativeStandBlock('A')); // gear, every visit
    CHECK_FALSE(fr::IsAlternativeStandBlock('B')); // tools: a stand of their own (Coin, Crowbar at all-picked visits)
    CHECK(fr::IsAlternativeStandBlock('C'));       // melee: fills a silent pistol's stand
    CHECK_FALSE(fr::IsAlternativeStandBlock('D')); // tools (Tools 3)
    CHECK(fr::IsAlternativeStandBlock('E'));       // melee
    CHECK_FALSE(fr::IsAlternativeStandBlock('F')); // gear (a copy of A)
    CHECK(fr::IsAlternativeStandBlock('?'));       // an unknown layout: never force there
    CHECK_FALSE(fr::IsAlternativeStandBlock('\0'));
}

TEST_CASE("force pick: every copy of a category is the same kind of stand") {
    for (const size_t s_Count : {size_t {279}, size_t {287}}) {
        CAPTURE(s_Count);

        for (size_t p = 0; p < s_Count; ++p) {
            const char s_Block = fr::LooseBlockOf(p, s_Count);
            CHECK(fr::IsAlternativeStandBlock(s_Block) == (s_Block == 'C' || s_Block == 'E'));
        }
    }
}

TEST_CASE("force pick replay: all-picked visits are never forced") {
    // 2026-11-25 03:23 (279 options): Coin, Crowbar, Remote Explosive S3,
    // Breach Charge; every gun slot picked.
    const size_t s_Old = StandOffers({kCoin279, kCrowbar279, kRemoteS3_279, kBreach279}, 279);
    CHECK(s_Old == 0);
    CHECK(SlotsToForce(Visit(false, s_Old)).empty());

    // 2026-11-28 531.74 s (287): Crowbar, Coin, Explosive Pen, Breach Charge.
    const size_t s_New = StandOffers({kCrowbar287, kCoin287, kPen287, kBreach287}, 287);
    CHECK(s_New == 0);

    for (const fr::ForcePickSlot& s_Slot : Visit(false, s_New))
        CHECK(fr::JudgeForcePick(s_Slot) == fr::ForcePickVerdict::Signaled);
}

TEST_CASE("force pick replay: a silent pistol with only tools and gear offered is forced") {
    // Constructed (no logged visit had it): the 2026-11-25 03:23 offers (Coin,
    // Crowbar: tools; Remote Explosive S3, Breach Charge: gear) with the pistol
    // silent. Blocks B to E as alternative stands left it alone.
    const size_t s_Old = StandOffers({kCoin279, kCrowbar279, kRemoteS3_279, kBreach279}, 279);
    CHECK(SlotsToForce(Visit(true, s_Old)) == std::vector<size_t> {2});

    const size_t s_New = StandOffers({kCrowbar287, kCoin287, kLockpick287, kBreach287}, 287);
    CHECK(SlotsToForce(Visit(true, s_New)) == std::vector<size_t> {2});

    // A dartgun of a tools category is that stand's pick, not the pistol's.
    CHECK(SlotsToForce(Visit(true, StandOffers({kKalmer287, kCoin287, kBreach287}, 287))) == std::vector<size_t> {2});
}

TEST_CASE("force pick replay: a silent pistol with a melee item offered is left alone") {
    // The Mutiny, 2026-11-28 436.07 s: Lethal Poison Syringe Antique, Katana
    // Engraved, Ninja Tonfa, Lock pick S3.
    const size_t s_Mutiny = StandOffers({kLethalSyringe287, kKatana287, kTonfa287, kLockpick287}, 287);
    CHECK(s_Mutiny == 2);
    CHECK(SlotsToForce(Visit(true, s_Mutiny)).empty());
    CHECK(fr::JudgeForcePick(Visit(true, s_Mutiny)[2]) == fr::ForcePickVerdict::StandFilled);

    // Marrakesh, 2026-11-28 265.59 s: Lock pick, Ancestral Knife, Crowbar, Breach
    // Charge, Coin.
    CHECK(SlotsToForce(
              Visit(true, StandOffers({kLockpick287, kAncestralKnife287, kCrowbar287, kBreach287, kCoin287}, 287)))
              .empty());

    // Hokkaido, 2026-11-28 525.57 s: the Kalmer 2 (tools) first, then the
    // Coin, a Shuriken (melee), two gear items: left alone for the Shuriken.
    CHECK(SlotsToForce(Visit(true, StandOffers({kKalmer287, kCoin287, kShuriken287, kRemoteS3_287}, 287))).empty());
}

TEST_CASE("force pick: the burst is judged late enough for the stands' offers") {
    // Ambrose Island: the alternative stands' offers came 0.23-0.26 s after
    // the burst's signals; the old 0.3 s judged 0.05 s after the last one.
    CHECK(fr::kForcePickQuietSeconds >= 0.8);
    fr::GunPickBurst s_Burst;
    s_Burst.OnSignal(65.84);
    s_Burst.OnOffer(66.07);
    s_Burst.OnOffer(66.10);
    CHECK_FALSE(s_Burst.Due(66.15));
    CHECK_FALSE(s_Burst.Due(65.84 + fr::kForcePickQuietSeconds));
    CHECK(s_Burst.Due(66.10 + fr::kForcePickQuietSeconds + 0.001));
}

TEST_CASE("force pick: the burst waits for its first offer (The Mutiny, 2026-11-28)") {
    // The burst at 436.07 s, the first offer 1.06 s later, the Ninja Tonfa
    // (an alternative stand) at 437.18 s, the last offer at 437.26 s. The
    // old rule judged at 437.10 s, before any offer, and forced the pistol.
    fr::GunPickBurst s_Burst;
    s_Burst.OnSignal(436.07);
    CHECK_FALSE(s_Burst.Due(437.10));
    CHECK_FALSE(s_Burst.Due(438.0));
    s_Burst.OnOffer(437.13);
    s_Burst.OnOffer(437.18);
    s_Burst.OnOffer(437.26);
    CHECK(s_Burst.Offers() == 3);
    CHECK_FALSE(s_Burst.Due(437.26 + fr::kForcePickQuietSeconds - 0.01));
    CHECK(s_Burst.Due(437.26 + fr::kForcePickQuietSeconds + 0.001));
}

TEST_CASE("force pick: a burst with no offer is judged at the cap") {
    fr::GunPickBurst s_Burst;
    s_Burst.OnSignal(100.0);
    CHECK_FALSE(s_Burst.Due(100.0 + fr::kForcePickQuietSeconds));
    CHECK_FALSE(s_Burst.Due(100.0 + fr::kForcePickNoOfferSeconds - 0.01));
    CHECK(s_Burst.Due(100.0 + fr::kForcePickNoOfferSeconds));

    // Offers that keep coming do not hold it off past the cap either.
    fr::GunPickBurst s_Busy;
    s_Busy.OnSignal(200.0);

    for (double t = 200.1; t < 200.0 + fr::kForcePickNoOfferSeconds; t += 0.5)
        s_Busy.OnOffer(t);

    CHECK(s_Busy.Due(200.0 + fr::kForcePickNoOfferSeconds));

    // An offer while closed is ignored; a new burst starts with no offers.
    s_Busy.Close();
    s_Busy.OnOffer(300.0);
    CHECK(s_Busy.OnSignal(400.0));
    CHECK(s_Busy.Offers() == 0);
    CHECK_FALSE(s_Busy.Due(400.0 + fr::kForcePickQuietSeconds));
}

TEST_CASE("force pick: burst of pick signals") {
    fr::GunPickBurst s_Burst(0.3);
    CHECK_FALSE(s_Burst.Open());
    CHECK_FALSE(s_Burst.Due(100.0));

    // The five slots within one frame of play time (486.11 s), an offer, then quiet.
    CHECK(s_Burst.OnSignal(486.11));
    CHECK_FALSE(s_Burst.OnSignal(486.11));
    CHECK_FALSE(s_Burst.OnSignal(486.13));
    s_Burst.OnOffer(486.12);
    CHECK(s_Burst.Open());
    CHECK(s_Burst.Visits() == 1);
    CHECK(s_Burst.First() == doctest::Approx(486.11));
    CHECK(s_Burst.Last() == doctest::Approx(486.13));
    CHECK_FALSE(s_Burst.Due(486.40));
    CHECK(s_Burst.Due(486.43));

    // A late signal pushes the end out; an out-of-order one does not pull it back.
    CHECK_FALSE(s_Burst.OnSignal(486.42));
    CHECK_FALSE(s_Burst.OnSignal(486.20));
    CHECK(s_Burst.Last() == doctest::Approx(486.42));
    CHECK_FALSE(s_Burst.Due(486.60));
    CHECK(s_Burst.Due(486.72));

    s_Burst.Close();
    CHECK_FALSE(s_Burst.Open());
    CHECK_FALSE(s_Burst.Due(500.0));

    // A second visit opens a new burst.
    CHECK(s_Burst.OnSignal(600.0));
    CHECK(s_Burst.Visits() == 2);
    CHECK(s_Burst.First() == doctest::Approx(600.0));
    CHECK(s_Burst.Last() == doctest::Approx(600.0));
}

TEST_CASE("force pick: outcome of the forced Pick") {
    CHECK(fr::ForcePickOutcomeOf(1, 0) == fr::ForcePickOutcome::Picked);
    CHECK(fr::ForcePickOutcomeOf(1, 2) == fr::ForcePickOutcome::Picked);
    CHECK(fr::ForcePickOutcomeOf(0, 2) == fr::ForcePickOutcome::Failed);
    CHECK(fr::ForcePickOutcomeOf(0, 0) == fr::ForcePickOutcome::Swallowed);
    CHECK(std::string_view(fr::ForcePickOutcomeText(fr::ForcePickOutcome::Swallowed)).starts_with("SWALLOWED"));
}
