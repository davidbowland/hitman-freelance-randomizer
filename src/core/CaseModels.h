#pragma once

// probe_briefcase_models (Testing tools; removed once the briefcase looks are
// vetted): the other briefcase models a delivery could come in. All 25 are
// pro.repo eSuitcase items built on prop_container_suitcase_base with the ICA
// Briefcase's item slot (inventoryvault_container_2medium), their templates in
// chunk0, so their resources can be requested by Runtime id in any scene.
//
// The cycle shows the uncertain ones first (Gold, the ICA Birth / Death / Life,
// the four (S3) cases, GREENTINI, SUMMER), then the rest. One step per mission
// scene load, kept for the session.

#include "DeliveryCase.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace fr {

// Every model in cycle order (DeliveryCaseInfo::kind is unused: Briefcase).
std::span<const DeliveryCaseInfo> CaseModels();

// The model a cycle step shows: step 0 the first, wrapping after the last.
const DeliveryCaseInfo& CaseModelAt(uint32_t step);

// The model with this pro.repo id (lowercase, as FormatGuid writes it), or null.
const DeliveryCaseInfo* FindCaseModel(std::string_view id);

} // namespace fr
