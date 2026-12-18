#include "doctest.h"

#include "DeliveryCase.h"
#include "Loadout.h"

#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace {

fr::LoadoutItem Item(std::string name, std::string icon, std::vector<std::string> traits = {}, std::string kind = {}) {
    fr::LoadoutItem item;
    item.name = std::move(name);
    item.icon = std::move(icon);
    item.traits = std::move(traits);
    item.kind = std::move(kind);
    item.briefcase = true;
    return item;
}

} // namespace

TEST_CASE("delivery case: what fits a small container") {
    CHECK(fr::JudgeSmallCaseFit(Item("Jaeger 7 Lancer", "sniperrifle")).fits);
    CHECK(fr::JudgeSmallCaseFit(Item("DAK SMG DTI Black Covert", "smg")).fits);
    CHECK(fr::JudgeSmallCaseFit(Item("Remote Explosive", "explosives")).fits);

    // Containers and melee items keep the briefcase.
    CHECK_FALSE(fr::JudgeSmallCaseFit(Item("(Container) ICA Briefcase", "suitcase", {"case"})).fits);
    CHECK_FALSE(fr::JudgeSmallCaseFit(Item("Some bag", "tool", {}, "eSuitcase")).fits);
    CHECK_FALSE(fr::JudgeSmallCaseFit(Item("Croquet Mallet", "melee")).fits);
    CHECK_FALSE(fr::JudgeSmallCaseFit(Item("Battle Axe", "MELEE")).fits);

    // A refused kind by a word of its name, whatever its icon; a word inside another word is not one.
    const fr::CaseFit radio = fr::JudgeSmallCaseFit(Item("Boombox_Radio", "distraction"));
    CHECK_FALSE(radio.fits);
    CHECK(radio.why.find("radio") != std::string::npos);
    CHECK_FALSE(fr::JudgeSmallCaseFit(Item("Golf Club", "tool")).fits);
    CHECK(fr::JudgeSmallCaseFit(Item("Combat Knife Batch", "tool")).fits);
    CHECK(fr::JudgeSmallCaseFit(Item("Taxed Radiograph", "tool")).fits);
}

namespace {

// How many of steps 0..count-1 (campaign 1234, one scene) choose each container.
std::map<fr::DeliveryCase, int> Tally(const fr::LoadoutItem& item, fr::CaseChances chances, int count) {
    std::map<fr::DeliveryCase, int> seen;

    for (int32_t step = 0; step < count; ++step)
        ++seen[fr::ChooseDeliveryCase(item, chances, 1234, "scene", step).kind];

    return seen;
}

} // namespace

TEST_CASE("delivery case: 0 and 0 always give the briefcase") {
    const fr::LoadoutItem rifle = Item("Jaeger 7 Lancer", "sniperrifle");
    const auto seen = Tally(rifle, {0.0, 0.0}, 500);
    CHECK(seen.size() == 1);
    CHECK(seen.at(fr::DeliveryCase::Briefcase) == 500);
}

TEST_CASE("delivery case: 100 for the bouquet always gives the bouquet when the item fits") {
    const fr::LoadoutItem rifle = Item("Jaeger 7 Lancer", "sniperrifle");
    const fr::LoadoutItem mallet = Item("Croquet Mallet", "melee");

    for (int32_t step = 0; step < 200; ++step) {
        CAPTURE(step);
        CHECK(fr::ChooseDeliveryCase(rifle, {1.0, 0.0}, 1234, "scene", step).kind == fr::DeliveryCase::Bouquet);
        // An item that does not fit keeps the briefcase, whatever the chances.
        const fr::CaseChoice kept = fr::ChooseDeliveryCase(mallet, {1.0, 0.0}, 1234, "scene", step);
        CHECK(kept.kind == fr::DeliveryCase::Briefcase);
        CHECK(kept.why.find("melee") != std::string::npos);
    }

    // 100 for the bag: always the bag.
    CHECK(Tally(rifle, {0.0, 1.0}, 200).at(fr::DeliveryCase::LeatherBag) == 200);
}

TEST_CASE("delivery case: over 100, the bag gets what is left after the bouquet") {
    const fr::CaseChances clamped = fr::ClampCaseChances({0.7, 0.6});
    CHECK(clamped.bouquet == doctest::Approx(0.7));
    CHECK(clamped.bag == doctest::Approx(0.3));

    // The bouquet at 100 leaves the bag nothing; out-of-range and non-numbers are clamped.
    CHECK(fr::ClampCaseChances({1.0, 0.5}).bag == 0.0);
    CHECK(fr::ClampCaseChances({1.5, -0.2}).bouquet == 1.0);
    CHECK(fr::ClampCaseChances({1.5, -0.2}).bag == 0.0);
    CHECK(fr::ClampCaseChances({std::nan(""), 0.4}).bouquet == 0.0);
    CHECK(fr::ClampCaseChances({std::nan(""), 0.4}).bag == doctest::Approx(0.4));

    // 70 and 60: never the briefcase, and roughly 70 / 30 between the bouquet and the bag.
    const fr::LoadoutItem rifle = Item("Jaeger 7 Lancer", "sniperrifle");
    const auto seen = Tally(rifle, {0.7, 0.6}, 4000);
    CHECK_FALSE(seen.contains(fr::DeliveryCase::Briefcase));
    CHECK(seen.at(fr::DeliveryCase::Bouquet) == doctest::Approx(2800).epsilon(0.08));
    CHECK(seen.at(fr::DeliveryCase::LeatherBag) == doctest::Approx(1200).epsilon(0.12));
}

TEST_CASE("delivery case: the chances hold over many rolls") {
    const fr::LoadoutItem rifle = Item("Jaeger 7 Lancer", "sniperrifle");
    const auto seen = Tally(rifle, {0.25, 0.15}, 8000);
    // 25% bouquet, 15% bag, 60% briefcase.
    CHECK(seen.at(fr::DeliveryCase::Bouquet) == doctest::Approx(2000).epsilon(0.1));
    CHECK(seen.at(fr::DeliveryCase::LeatherBag) == doctest::Approx(1200).epsilon(0.12));
    CHECK(seen.at(fr::DeliveryCase::Briefcase) == doctest::Approx(4800).epsilon(0.06));

    // Different campaigns roll differently, and the same campaign, scene and step always choose the same.
    std::map<fr::DeliveryCase, int> bySeed;

    for (int32_t seed = 0; seed < 3000; ++seed) {
        const fr::DeliveryCase kind = fr::ChooseDeliveryCase(rifle, {0.25, 0.15}, seed, "scene", 0).kind;
        CHECK(fr::ChooseDeliveryCase(rifle, {0.25, 0.15}, seed, "scene", 0).kind == kind);
        ++bySeed[kind];
    }

    CHECK(bySeed.at(fr::DeliveryCase::Bouquet) == doctest::Approx(750).epsilon(0.15));
    CHECK(bySeed.at(fr::DeliveryCase::LeatherBag) == doctest::Approx(450).epsilon(0.2));
    CHECK(bySeed.at(fr::DeliveryCase::Briefcase) == doctest::Approx(1800).epsilon(0.08));
}

TEST_CASE("delivery case: a small container's place needs an owner read") {
    using fr::BriefcaseVerdict;
    fr::BriefcaseProgress p;
    p.ownerProofNeeded = true;
    p.itemSpawned = p.setItemSent = p.pocketFailed = true;
    p.briefcaseSpawned = p.containerSet = p.placeSent = true;
    p.seconds = 2;
    p.secondsSincePlace = fr::kBriefcaseSettleSeconds + 1;
    // The settle time alone proves nothing: still pending, then failed (the item is undone, never lost).
    CHECK(fr::JudgeBriefcase(p) == BriefcaseVerdict::Pending);
    p.seconds = fr::kBriefcaseTimeoutSeconds;
    CHECK(fr::JudgeBriefcase(p) == BriefcaseVerdict::Failed);

    // The container's storage holds it: in.
    p.seconds = 2;
    p.ownerIsStorage = true;
    CHECK(fr::JudgeBriefcase(p) == BriefcaseVerdict::InBriefcase);
    p.ownerIsStorage.reset();
    p.ownerIsBriefcase = true;
    CHECK(fr::JudgeBriefcase(p) == BriefcaseVerdict::InBriefcase);
    CHECK(fr::BriefcaseProgressText(p).find("owner read") != std::string::npos);
}
