#pragma once

// Pure parts of the supplier walk (src/mod/SupplierWalk.h) and the steering
// it feeds: which entities the walk keeps, the classification of offered
// items, the supplier visit event and the blocks of the options in no
// selector.

#include "GameIds.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace fr {

// A class an option member is kept for (its values are read): the option's
// evergreen, mastery, unlock, repository, comparator, condition, poll,
// selector-choice, math and basic int / bool / float value entities.
bool IsStockFlagClass(std::string_view className);

// A random selector that may roll an offer (class has "Selector", not "Choice").
bool IsStockSelectorClass(std::string_view className);

// --- Items ---

enum class StockItemKind {
    Merces, // CommonName or title Mercer_* / *Merces*
    Weapon, // a firearm by its InventoryCategoryIcon
    Other,
};

StockItemKind ClassifyStockItem(std::string_view commonName, std::string_view title, std::string_view icon);

// The supplier's stock is rolled when 47 first reaches the supplier: the game
// sends SupplierVisited then.
bool IsSupplierVisitEvent(std::string_view name);

// --- The supplier's non-gun slots ---

// The options the walk maps to no selector come in six blocks by their
// position among them (the walk is breadth-first in sub-entity order, so they
// follow setpiece_evergreen_supplierroom 00A7DE3CC5CD9068): one loose gun
// option of the room first, then its vendor categories in sub-entity order,
// A "Consumables 2" (explosives, poisons, tools, distractions), B "Tools 2"
// and "Tools" (tools, the Coin, the Sieker and Kalmer dartguns), C "Melee 2",
// D "Tools 3", E "Melee", F "Consumables" (a copy of A). The count tells the
// layouts apart:
// - 279 (before the 2026-11-26 game update): 1 + 63 consumables + 2 x 12 tools
//   + 58 melee + 12 tools + 58 melee + 63 consumables: A 0-63, B 64-87,
//   C 88-145, D 146-157, E 158-215, F 216-278.
// - 287 (since): consumables 65 (+ PyrotechnicDevice, GuitarPick), melee 60
//   (+ PowerchordAGuitar, DrumStick): A 0-65, B 66-89, C 90-149, D 150-161,
//   E 162-221, F 222-286.
struct LooseLayout {
    size_t count;                 // options in no selector
    std::array<size_t, 5> starts; // first position of blocks B to F
    const char* source;           // the game version it was read from
};

// The layouts above, oldest first.
std::span<const LooseLayout> KnownLooseLayouts();

// The layout of that many options in no selector, or null for none known.
const LooseLayout* LooseLayoutOf(size_t count);

// The block letter of a position among count options in no selector, or '?'
// when no layout of that count is known or the position is past it.
char LooseBlockOf(size_t position, size_t count);

// "287 options in no selector: the layout since the 2026-11-26 game update: A
// 0-65, B 66-89, ...", or for a count with no layout a line saying so, the
// known counts and what '?' does to the force pick.
std::string LooseLayoutText(size_t count);

// "melee 57, tool 3, ? 1": each distinct key with its count, most first, then
// by key; an empty key counts as "?"; "none" when there are no keys.
std::string TallyText(std::span<const std::string> keys);

} // namespace fr
