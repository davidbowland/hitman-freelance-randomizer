#pragma once

// What kind of item a pro.repo entry is, and whether the player owns it: shared by the randomizer's supply crates
// (CrateItems.h, WeaponRarity.h), the pickup notice and NPC labels (PickupNotice.h) and putting gear away
// (GearReturn.h).

#include "Guid.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fr {

// Whether text contains p_Lower, ignoring the case of text's ASCII letters (p_Lower is lower case already; an empty
// p_Lower is found in any text).
bool ContainsLower(std::string_view p_Text, std::string_view p_Lower);

// A merces pickup (InventoryCategoryIcon evergreen_payout, or a
// Mercer_Pickup_* item).
bool IsMercesItem(std::string_view name, std::string_view icon);

// A firearm by its InventoryCategoryIcon (any case): pistol, smg,
// assaultrifle, shotgun, sniperrifle (or sniper).
bool IsFirearmIcon(std::string_view inventoryCategoryIcon);

// A Freelancer tool: a pro.repo item with Evergreen_LoseOnWounded true (the
// supplier's consumables, the CPD TransientItems: lockpicks, poisons, coins,
// explosives ...), neither a firearm nor merces.
bool IsFreelancerTool(bool loseOnWounded, std::string_view icon, std::string_view name);

// What the player has, as crate_items judges it: the ids the CPD lists
// (PersistentItems, the gear wall; TransientItems, the Freelancer tools kept
// between missions, one of each; InventoryItems, packed; AwardedItems) and
// the names of those items (pro.repo Title, else CommonName; folded by
// FoldCrateItemName). pro.repo has items that are the same thing to the
// player under two ids, such as the "ICA Titanium Crowbar" (both "(Tool)
// Crowbar Professional": 736132de-..., a Freelancer tool, and 4404fc8d-...,
// rarity 3, large, on the gear wall), so a shared
// name counts as owned too.
struct CrateOwnedItems {
    std::vector<Guid> ids;          // sorted, each once
    std::vector<std::string> names; // folded, sorted, each once; no empty name
};

// Trimmed, ASCII lower case ("  (Tool) Crowbar Professional " ->
// "(tool) crowbar professional").
std::string FoldCrateItemName(std::string_view name);

// named: every (id, name) the repository knows (any order; an id without an
// entry here adds no name).
CrateOwnedItems MakeCrateOwnedItems(std::span<const Guid> listed, std::span<const std::pair<Guid, std::string>> named);

enum class CrateOwnedBy : uint8_t {
    None, // not owned (as far as the lists tell)
    Id,   // the lists name this id
    Name, // another item with this name is listed
};

// name: the candidate's (unfolded) name; empty matches no name.
CrateOwnedBy CrateItemListed(const CrateOwnedItems& owned, const Guid& item, std::string_view name);

// The log's category: "key" for keys and keycards (icon or ItemType), else the icon in lower case ("?" for none).
std::string LevelItemCategory(std::string_view icon, std::string_view itemType);

} // namespace fr
