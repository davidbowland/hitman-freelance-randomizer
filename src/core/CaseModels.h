#pragma once

// random_loadout_briefcase_chance and random_loadout_briefcase_models: the
// other briefcase models a Freelancer mission's briefcase may come as. All 25
// are pro.repo eSuitcase items built on prop_container_suitcase_base with the
// ICA Briefcase's item slot (inventoryvault_container_2medium), their templates
// in chunk0, so their resources can be requested by Runtime id in any scene.
//
// Each mission rolls once (ChooseCaseModel); on a hit, one of the checked
// models is the player's own packed briefcase and the random loadout's own
// briefcase delivery (unless that one comes in a bouquet or leather bag:
// DeliveryCase.h).

#include "DeliveryCase.h"

#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

struct CaseModel {
    // random_loadout_briefcase_models' id: 1..25, stable (the table is append-only, so a saved ini keeps its meaning).
    int32_t settingId = 0;
    // info.name: the in-game name (the menu's label and the log's). info.kind is unused (Briefcase).
    DeliveryCaseInfo info;
};

// Every model by setting id.
std::span<const CaseModel> CaseModels();

// The model with this setting id, or null.
const CaseModel* FindCaseModelBySettingId(int32_t id);

// Every setting id: random_loadout_briefcase_models' default (all checked).
std::set<int32_t> AllCaseModelIds();

// The same ids as ini text (a literal: SettingInfo::def is a string_view in a static table).
inline constexpr std::string_view kDefaultCaseModelList =
    "1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25";

// Parses random_loadout_briefcase_models (fr::ParseClientReqIds): the ids that
// name a model; every other entry (not a positive number, or an id no model
// has) is added to bad.
std::set<int32_t> ParseCaseModelIds(std::string_view text, std::vector<std::string>& bad);

struct CaseModelChoice {
    const DeliveryCaseInfo* model = nullptr; // null: the normal ICA Briefcase
    std::string why;                         // for the log
};

// This mission's briefcase model. chance: a fraction (clamped to [0, 1]; not a
// number: 0). One roll of the campaign seed, scene and campaign step (DialHash,
// feature "loadout_briefcase_model") against the chance; on a hit, a second
// hash (feature "loadout_briefcase_model_pick") picks one of the enabled ids
// that name a model, each with the same odds. Null when the chance is 0, no
// enabled id names a model, or the roll misses.
CaseModelChoice ChooseCaseModel(double chance, const std::set<int32_t>& enabled, int32_t seed, std::string_view scene,
                                int32_t startCount);

// The model with this pro.repo id (lowercase, as FormatGuid writes it), or null.
const DeliveryCaseInfo* FindCaseModel(std::string_view id);

} // namespace fr
