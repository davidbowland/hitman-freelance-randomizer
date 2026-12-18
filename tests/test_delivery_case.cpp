#include "doctest.h"

#include "DeliveryCase.h"
#include "Loadout.h"

#include <set>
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

TEST_CASE("delivery case: the choice") {
    const fr::LoadoutItem rifle = Item("Jaeger 7 Lancer", "sniperrifle");
    const fr::LoadoutItem mallet = Item("Croquet Mallet", "melee");

    // Off: always the briefcase.
    for (int32_t step = 0; step < 50; ++step)
        CHECK(fr::ChooseDeliveryCase(rifle, false, 1234, "scene", step).kind == fr::DeliveryCase::Briefcase);

    std::set<fr::DeliveryCase> seen;

    for (int32_t step = 0; step < 200; ++step) {
        CAPTURE(step);
        const fr::CaseChoice choice = fr::ChooseDeliveryCase(rifle, true, 1234, "scene", step);
        seen.insert(choice.kind);
        // The same campaign, scene and step choose the same container.
        CHECK(fr::ChooseDeliveryCase(rifle, true, 1234, "scene", step).kind == choice.kind);
        // An item that does not fit keeps the briefcase.
        const fr::CaseChoice kept = fr::ChooseDeliveryCase(mallet, true, 1234, "scene", step);
        CHECK(kept.kind == fr::DeliveryCase::Briefcase);
        CHECK(kept.why.find("melee") != std::string::npos);
    }

    CHECK(seen.size() == 3);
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
