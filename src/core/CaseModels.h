#pragma once

// probe_briefcase_models (Testing tools; removed once the briefcase looks are
// vetted): the other briefcase models a delivery could come in. All 25 are
// pro.repo eSuitcase items built on prop_container_suitcase_base with the ICA
// Briefcase's item slot (inventoryvault_container_2medium), their templates in
// chunk0, so their resources can be requested by Runtime id in any scene.
//
// The cycle shows the likeliest to work first (Gold, confirmed, then the other
// ICA, traveler and tool cases), the uncertain ones last (the four (S3) cases,
// GREENTINI, SUMMER, then the ICA Birth / Death / Life). One step per mission
// scene load, kept for the session, from the model probe_briefcase_models_start
// names (ParseCaseModelStart).

#include "DeliveryCase.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace fr {

// Every model in cycle order (DeliveryCaseInfo::kind is unused: Briefcase).
std::span<const DeliveryCaseInfo> CaseModels();

// The model a cycle step shows when the cycle starts at index start (0-based):
// step 0 is that model, wrapping after the last.
const DeliveryCaseInfo& CaseModelInCycle(uint32_t start, uint32_t step);

// Whether the model is one of the uncertain ones the cycle shows last.
bool CaseModelUncertain(const DeliveryCaseInfo& model);

// probe_briefcase_models_start: the 0-based cycle index to start at. Accepts a
// 1-based number into the cycle, a model's name (any case), or a piece of one
// name only (any case, "birth"). Empty or blank: 0. Nothing for anything else
// (0, past the last, a piece of several names, no match).
std::optional<uint32_t> ParseCaseModelStart(std::string_view text);

// The model with this pro.repo id (lowercase, as FormatGuid writes it), or null.
const DeliveryCaseInfo* FindCaseModel(std::string_view id);

} // namespace fr
