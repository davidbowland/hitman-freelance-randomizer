#pragma once

// Pure logic of holstering long melee weapons (holster_long_melee; glue in qol/mod/MeleeHolster.cpp and
// qol/mod/BackAttach.cpp).
// A weapon's pro.repo "HolsterAbility" says where it goes when 47 puts it away: eHolsterTemporarilyOnly on his back
// (the katana, the rifles), eCanNotBeHolstered nowhere (a baseball bat, the croquet mallet, an axe, a shovel, a
// cane). A long melee weapon that holds the second gets the first. Its ItemSize stays large. The game packs an item in
// a briefcase only when it can't put it on 47: a packed croquet mallet starts on his back, an illegal long weapon still
// comes in a briefcase (that being legal decides it is inferred from these, not proven). The templates of these weapons
// have no back attach point either, so BackPose says how one hangs.

#include "SpatialMath.h"

#include <array>
#include <optional>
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

// A model's box: min x, y, z, then max x, y, z (m).
using ModelBounds = std::array<float, 6>;

// The box, in the art's axes, around a model whose own axes sit at model in the art's. Empty for bounds that are not
// finite, not positive in size, or over 5 m on a side.
std::optional<ModelBounds> BoundsInArt(const SpatialTransform& model, const ModelBounds& bounds);

// Where a long melee weapon hangs on 47's back: as the katana does (handle up, flat, leaning about 15 degrees), slid
// along its shaft (the art's Z axis) until the middle of the model is 0.08 m below the back frame's origin.
// The back frame has its origin on 47's back and Z up. The result is the back attach point's transform relative to the
// item art, and the game takes the same numbers, not their inverse, as the art's transform in the back frame: a point
// p in the art's axes lands at at + p.x X + p.y Y + p.z Z.
// bounds: the model's, in the art's axes. Without them, or with unusable ones (BoundsInArt), the katana's own place.
SpatialTransform BackPose(const std::optional<ModelBounds>& bounds);

} // namespace fr
