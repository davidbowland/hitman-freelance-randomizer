#include "doctest.h"

#include "LongMeleeHolster.h"

TEST_CASE("long melee holster: large melee weapons are long ones") {
    CHECK(fr::IsLongMelee("Baseball bat", "Melee_BaseballBat", "melee", "ITEMSIZE_LARGE"));
    CHECK(fr::IsLongMelee("Croquet Mallet", "", "melee", "ITEMSIZE_LARGE"));
    CHECK(fr::IsLongMelee("Fire Axe", "Melee_FireAxe", "melee", "ITEMSIZE_LARGE"));
    CHECK(fr::IsLongMelee("Shovel", "Melee_Shovel", "melee", "ITEMSIZE_LARGE"));
    CHECK(fr::IsLongMelee("", "Melee_Cane", "melee", "ITEMSIZE_LARGE"));
    // The game's texts in another case.
    CHECK(fr::IsLongMelee("Baseball bat", "", "Melee", "itemsize_large"));
}

TEST_CASE("long melee holster: other items are no long melee weapon") {
    // Large melee items that are no weapon to carry on the back, named by either name.
    CHECK_FALSE(fr::IsLongMelee("Fire Extinguisher", "", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("", "Prop_FIREEXTINGUISHER", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Propane Flask", "", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Flask", "Prop_Propane_Flask", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Car Battery", "", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("", "Prop_Car_Battery", "melee", "ITEMSIZE_LARGE"));
    // Medium and small weapons, or no size known.
    CHECK_FALSE(fr::IsLongMelee("Hatchet", "", "melee", "ITEMSIZE_MEDIUM"));
    CHECK_FALSE(fr::IsLongMelee("Fire Poker", "", "melee", "ITEMSIZE_MEDIUM"));
    CHECK_FALSE(fr::IsLongMelee("Kitchen Knife", "", "melee", "ITEMSIZE_SMALL"));
    CHECK_FALSE(fr::IsLongMelee("Baseball bat", "", "melee", ""));
    // Every mace belongs to the mace's own setting, even a large one.
    CHECK_FALSE(fr::IsLongMelee("Mace", "Melee_Mace", "melee", "ITEMSIZE_MEDIUM"));
    CHECK_FALSE(fr::IsLongMelee("Ceremonial Mace", "", "melee", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("", "Melee_Mace", "melee", "ITEMSIZE_LARGE"));
    // Large items that are not melee.
    CHECK_FALSE(fr::IsLongMelee("Jaeger 7", "", "sniperrifle", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Briefcase", "", "suitcase", "ITEMSIZE_LARGE"));
    CHECK_FALSE(fr::IsLongMelee("Baseball bat", "", "", "ITEMSIZE_LARGE"));
}

TEST_CASE("long melee holster: only a long melee weapon that can't be holstered is changed") {
    const auto changed = [](std::string_view title, std::string_view itemSize, std::string_view holster) {
        return fr::ShouldHolsterOnBack(title, "", "melee", itemSize, holster);
    };

    CHECK(changed("Baseball bat", "ITEMSIZE_LARGE", "eCanNotBeHolstered"));
    // Already on the back, or into the pockets.
    CHECK_FALSE(changed("Katana", "ITEMSIZE_LARGE", "eHolsterTemporarilyOnly"));
    CHECK_FALSE(changed("Branding Iron", "ITEMSIZE_LARGE", "eHolsteringAllowed"));
    // Any other text, and none, stay as they are.
    CHECK_FALSE(changed("Baseball bat", "ITEMSIZE_LARGE", "eUndecided"));
    CHECK_FALSE(changed("Baseball bat", "ITEMSIZE_LARGE", "ecannotbeholstered"));
    CHECK_FALSE(changed("Baseball bat", "ITEMSIZE_LARGE", ""));
    // No long melee weapon, though it can't be holstered either.
    CHECK_FALSE(changed("Hatchet", "ITEMSIZE_MEDIUM", "eCanNotBeHolstered"));
    CHECK_FALSE(changed("Mace", "ITEMSIZE_LARGE", "eCanNotBeHolstered"));
    CHECK_FALSE(changed("Fire Extinguisher", "ITEMSIZE_LARGE", "eCanNotBeHolstered"));
}
