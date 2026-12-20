#pragma once

// Guarded reads of a template blueprint's pin connections and forwardings (the links the template was authored
// with), on top of the shared TemplateBlueprint.h (the blueprint itself, sub-entity names, the owning template's
// sub-entity). Used to name objectives and to copy briefing graphs. Game thread.

#include "../core/DianaBriefing.h"
#include "TemplateBlueprint.h"

#include <Glacier/ZEntity.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// One pin connection or forwarding of a template blueprint, copied out
// (Diana's briefing finder). Pin names longer than the buffers are cut.
struct BlueprintLink {
    enum class Kind { Connection, InputForwarding, OutputForwarding };

    Kind kind;
    int32_t from;
    int32_t to;
    char fromPin[96];
    char toPin[96];
};

// The blueprint's pin connections, input forwardings and output forwardings,
// in that order, read guarded. Empty with *p_Why set on a fault or an
// implausible count.
std::optional<std::vector<BlueprintLink>> ReadBlueprintLinks(const STemplateEntityBlueprint* p_Blueprint,
                                                             std::string* p_Why);

// Which of the pins BriefingGraphs.h copies blueprints for the blueprint's
// connections use, read guarded. Returns 0, or the fault code. Cheap: pin
// name lengths are compared first.
uint32_t ScanBriefingPins(const STemplateEntityBlueprint* p_Blueprint, bool* p_EventOccurredOut, bool* p_TriggerIn,
                          bool* p_StoryPinIn, bool* p_ExitPinIn = nullptr, bool* p_HintPinIn = nullptr);

// The blueprint's sub-entity ids and names and its pin connections and
// forwardings, copied out (fr::BriefingGraph), read guarded. Empty with
// *p_Why set on a fault or an implausible count.
std::optional<fr::BriefingGraph> CopyBriefingGraph(const STemplateEntityBlueprint* p_Blueprint, std::string* p_Why);

// The blueprint's root sub-entity index, read guarded. Returns 0, or the fault code.
uint32_t ReadBlueprintRoot(const STemplateEntityBlueprint* p_Blueprint, int32_t* p_Out);
