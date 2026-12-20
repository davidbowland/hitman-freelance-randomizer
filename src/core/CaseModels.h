#pragma once

// random_loadout_briefcase_chance and random_loadout_briefcase_models: what a
// Freelancer mission's briefcase may come as. 25 other briefcase models (all
// pro.repo eSuitcase items built on prop_container_suitcase_base with the ICA
// Briefcase's item slot, inventoryvault_container_2medium), the Flower Bouquet
// and the Leather Bag (DeliveryCase.h), their templates in chunk0, so their
// resources can be requested by Runtime id in any scene.
//
// Each mission rolls once (ChooseCaseModel); on a hit, one of the checked
// entries is the player's own packed briefcase and the random loadout's own
// briefcase delivery. A bouquet or bag holds only an item that fits one
// (FitCaseModel): for another item, a checked briefcase model is picked instead.

#include "DeliveryCase.h"

#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

struct CaseModel {
    // random_loadout_briefcase_models' id: 1..27, stable (the table is append-only, so a saved ini keeps its meaning).
    int32_t settingId = 0;
    // info.name: the in-game name (the menu's label and the log's); info.kind: a briefcase model, the bouquet or the
    // bag.
    DeliveryCaseInfo info;
};

// Every entry (the models, then the bouquet and the bag) by setting id.
std::span<const CaseModel> CaseModels();

// The entry with this setting id, or null.
const CaseModel* FindCaseModelBySettingId(int32_t id);

// Every setting id: random_loadout_briefcase_models' default (all checked).
std::set<int32_t> AllCaseModelIds();

// The same ids as ini text (a literal: SettingInfo::def is a string_view in a static table).
inline constexpr std::string_view kDefaultCaseModelList =
    "1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27";

// Parses random_loadout_briefcase_models (fr::ParseClientReqIds): the ids that
// name an entry; every other entry (not a positive number, or an id no entry
// has) is added to bad.
std::set<int32_t> ParseCaseModelIds(std::string_view text, std::vector<std::string>& bad);

struct CaseModelChoice {
    const DeliveryCaseInfo* model = nullptr; // null: the normal ICA Briefcase
    std::string why;                         // for the log
};

// This mission's pick. chance: a fraction (clamped to [0, 1]; not a number:
// 0). One roll of the campaign seed, scene and campaign step (DialHash,
// feature "loadout_briefcase_model") against the chance; on a hit, a second
// hash (feature "loadout_briefcase_model_pick") picks one of the enabled ids
// that name an entry, each with the same odds. Null when the chance is 0, no
// enabled id names an entry, or the roll misses.
CaseModelChoice ChooseCaseModel(double chance, const std::set<int32_t>& enabled, int32_t seed, std::string_view scene,
                                int32_t startCount);

// The container one briefcase item comes in, from this mission's pick (the
// same inputs): the pick itself, unless it is the bouquet or the bag and the
// item does not fit one (JudgeSmallCaseFit; item null: no item known, never
// judged to fit). Then a third hash (feature "loadout_briefcase_model_fit")
// picks one of the enabled briefcase models, each with the same odds; with
// none enabled, null (the ICA Briefcase).
CaseModelChoice FitCaseModel(const CaseModelChoice& pick, const std::set<int32_t>& enabled, const LoadoutItem* item,
                             int32_t seed, std::string_view scene, int32_t startCount);

} // namespace fr
