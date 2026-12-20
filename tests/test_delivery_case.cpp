#include "doctest.h"

#include "DeliveryCase.h"
#include "Loadout.h"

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
