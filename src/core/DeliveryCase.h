#pragma once

// The containers a briefcase item may come in (random_loadout_briefcase_chance
// and its checklist, CaseModels.h): the ICA Briefcase, the Flower Bouquet, the
// Small Leather Bag, and the other briefcase models. The game spawns the
// player's packed briefcase with the evergreen_setup "Briefcase Spawner" and
// the loadout's own delivery with the "Briefcase" ItemSpawner; each key names
// the ICA Briefcase, and the mod may write another container into it, then
// write the briefcase back.
//
// The two small containers (pro.repo, CheatGroup eCGExotics, rarity 0; both
// prop_container_small_base) are eSuitcase items carried in one hand like the
// briefcase, with the same "Conceal sniper" / "Retrieve Sniper" interactions
// and the briefcase's UnconcealableItems keywords minus ITEM_REMOTE_DETONATOR
// and ITEM_HEROCAMERA (long melee weapons, the radio, a suitcase, fire). Their
// templates are in chunk0 (the base partition), so their resources can be
// requested by their Runtime ids in any scene.

#include "Loadout.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace fr {

enum class DeliveryCase : uint8_t {
    Briefcase, // the ICA Briefcase or another briefcase model
    Bouquet,
    LeatherBag,
};

struct DeliveryCaseInfo {
    DeliveryCase kind = DeliveryCase::Briefcase;
    std::string_view id;   // pro.repo id
    uint64_t runtime = 0;  // pro.repo Runtime: the item's template resource
    std::string_view name; // the menu's label and the log's
};

// The game's own briefcase: what a key holds before the mod swaps it, and what it writes back.
inline constexpr DeliveryCaseInfo kIcaBriefcaseCase {DeliveryCase::Briefcase, kIcaBriefcaseId, 0x009D5759779228B0ull,
                                                     "ICA Briefcase"};
inline constexpr DeliveryCaseInfo kBouquetCase {DeliveryCase::Bouquet, "ac2b3ae6-f0ff-423c-959e-da725618f7a6",
                                                0x0031D07D0A1C89CFull, "Flower Bouquet"};
// pro.repo's "Small Leather Bag".
inline constexpr DeliveryCaseInfo kLeatherBagCase {DeliveryCase::LeatherBag, "25ecb0e7-a297-43e2-a360-6ca085b73a75",
                                                   0x0036DD5373437F23ull, "Leather Bag"};

// Whether the item may come in a small container: never a container itself
// (trait "case" or ItemType eSuitcase) or a melee item (icon "melee": the
// small containers refuse the long ones by keyword, and pro.repo cannot tell
// which an item has), nor an item whose name has a word of the refused
// keywords (katana, rake, didgeridoo, bat, golf, sword, shovel, branding,
// axe, driftwood, radio, paddle). The why says which rule kept it out.
struct CaseFit {
    bool fits = false;
    std::string why;
};
CaseFit JudgeSmallCaseFit(const LoadoutItem& item);

} // namespace fr
