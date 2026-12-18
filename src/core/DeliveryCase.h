#pragma once

// Pure logic of random_loadout_bouquet_chance and random_loadout_bag_chance:
// the container a loadout's
// briefcase item comes in (Loadout.h, "briefcase delivery"). The game's
// purchase path spawns its container with the evergreen_setup "Briefcase"
// ItemSpawner, whose key ("ItemKey__Container_ ICA Briefcase", used by that
// spawner only) names the ICA Briefcase. The mod may write the Flower Bouquet
// or the Small Leather Bag into that key for one delivery, then write the
// briefcase back.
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

enum class DeliveryCase : uint8_t { Briefcase, Bouquet, LeatherBag };

struct DeliveryCaseInfo {
    DeliveryCase kind = DeliveryCase::Briefcase;
    std::string_view id;   // pro.repo id
    uint64_t runtime = 0;  // pro.repo Runtime: the item's template resource
    std::string_view name; // for the log
};

const DeliveryCaseInfo& DeliveryCaseOf(DeliveryCase kind);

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

struct CaseChoice {
    DeliveryCase kind = DeliveryCase::Briefcase;
    std::string why;
};

// random_loadout_bouquet_chance and random_loadout_bag_chance as fractions
// (the ini's percents / 100): the chance that a briefcase item comes in the
// Flower Bouquet or the Small Leather Bag; the briefcase gets the rest.
struct CaseChances {
    double bouquet = 0.0;
    double bag = 0.0;
};

// Each chance clamped to [0, 1] (not a number: 0); when they add up to more
// than 1, the bag gets what is left after the bouquet.
CaseChances ClampCaseChances(CaseChances chances);

// The container for a briefcase item: the briefcase when both chances are 0
// or the item does not fit a small one; else one roll of the campaign seed,
// scene and campaign step (DialHash, feature "loadout_case") picks the
// bouquet, the bag or the briefcase by the chances (ClampCaseChances).
CaseChoice ChooseDeliveryCase(const LoadoutItem& item, CaseChances chances, int32_t seed, std::string_view scene,
                              int32_t startCount);

} // namespace fr
