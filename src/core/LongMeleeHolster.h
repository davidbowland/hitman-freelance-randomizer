#pragma once

// Pure logic of holstering long melee weapons (holster_long_melee; glue in mod/MeleeHolster.cpp).
// A weapon's pro.repo "HolsterAbility" says where it goes when 47 puts it away: eHolsterTemporarilyOnly on his back
// (the katana, the rifles), eCanNotBeHolstered nowhere (a baseball bat, the croquet mallet, an axe, a shovel, a
// cane). A long melee weapon that holds the second gets the first. Its ItemSize stays large, so it still comes in a
// briefcase.

#include <string_view>

namespace fr {

inline constexpr std::string_view kCanNotBeHolstered = "eCanNotBeHolstered";
inline constexpr std::string_view kHolsterTemporarilyOnly = "eHolsterTemporarilyOnly";

// A long melee weapon by its pro.repo Title, CommonName, InventoryCategoryIcon and ItemSize: a large melee item.
// Not a mace of any size (concealable_mace owns those), nor the large melee items that are no long weapon: the fire
// extinguishers, the propane flasks and the car battery (by name, any case).
bool IsLongMelee(std::string_view title, std::string_view commonName, std::string_view icon, std::string_view itemSize);

// Whether an entry's HolsterAbility is to be changed to kHolsterTemporarilyOnly: a long melee weapon that holds
// exactly kCanNotBeHolstered. Any other text is left as it is.
bool ShouldHolsterOnBack(std::string_view title, std::string_view commonName, std::string_view icon,
                         std::string_view itemSize, std::string_view holster);

} // namespace fr
