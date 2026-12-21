#pragma once

// Guarded reads of a template blueprint's pin connections and forwardings (the links the template was authored
// with), on top of the shared TemplateBlueprint.h. Game thread.

#include "TemplateBlueprint.h"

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
