#pragma once

// Diana's briefing reads of a template blueprint: which briefing pins its connections use, and a copy of its graph,
// on top of TemplateBlueprint.h (the blueprint itself, sub-entity names, the owning template's sub-entity) and
// BlueprintLinks.h (its pin connections). Used to name objectives and to copy briefing graphs. Game thread.

#include "../core/DianaBriefing.h"
#include "TemplateBlueprint.h"

#include <Glacier/ZEntity.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Which of the pins BriefingGraphs.h copies blueprints for the blueprint's
// connections use, read guarded. Returns 0, or the fault code. Cheap: pin
// name lengths are compared first.
uint32_t ScanBriefingPins(const STemplateEntityBlueprint* p_Blueprint, bool* p_EventOccurredOut, bool* p_TriggerIn,
                          bool* p_StoryPinIn, bool* p_ExitPinIn = nullptr, bool* p_HintPinIn = nullptr);

// The blueprint's sub-entity ids and names and its pin connections and
// forwardings, copied out (fr::BriefingGraph), read guarded. Empty with
// *p_Why set on a fault or an implausible count.
std::optional<fr::BriefingGraph> CopyBriefingGraph(const STemplateEntityBlueprint* p_Blueprint, std::string* p_Why);
