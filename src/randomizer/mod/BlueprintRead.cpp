#include "BlueprintRead.h"

#include "../core/MissionStories.h"
#include "../core/VariantComments.h"
#include "../core/VariantExits.h"
#include "BlueprintLinks.h"
#include "EngineText.h"
#include "Guard.h"

// EntityFactory.h needs ZEntity.h (and through it ZObject.h) first.
#include <Glacier/ZEntity.h>

#include <Glacier/CompileReflection.h>
#include <Glacier/EntityFactory.h>

#include <fmt/format.h>

#include <cstring>
#include <string_view>

namespace {

std::string FaultWhy(const char* p_Step, DWORD p_Code) {
    return fmt::format("{}: {}", p_Step, FaultText(p_Code));
}

// Workers and guards follow the pattern in Guard.h.

__declspec(noinline) void SubCountOf(const STemplateEntityBlueprint* p_Blueprint, size_t* p_Out) {
    *p_Out = p_Blueprint->subEntities.size();
}

__declspec(noinline) DWORD SafeSubCount(const STemplateEntityBlueprint* p_Blueprint, size_t* p_Out) {
    DWORD s_Code = 0;

    __try {
        SubCountOf(p_Blueprint, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

struct PinScan {
    bool eventOccurredOut;
    bool triggerIn;
    bool storyPinIn;
    bool exitPinIn;
    bool hintPinIn;
};

bool PinIs(const ZString& p_Name, std::string_view p_Want) {
    return p_Name.size() == p_Want.size() && std::memcmp(p_Name.c_str(), p_Want.data(), p_Want.size()) == 0;
}

__declspec(noinline) void PinScanOf(const STemplateEntityBlueprint* p_Blueprint, PinScan* p_Out) {
    *p_Out = {};
    const size_t s_Size = p_Blueprint->pinConnections.size();

    if (s_Size > kMaxBlueprintElements)
        return;

    for (size_t i = 0; i < s_Size && !(p_Out->eventOccurredOut && p_Out->triggerIn && p_Out->storyPinIn &&
                                       p_Out->exitPinIn && p_Out->hintPinIn);
         ++i) {
        const SEntityTemplatePinConnection& s_Link = p_Blueprint->pinConnections[i];

        if (!p_Out->eventOccurredOut && PinIs(s_Link.fromPinName, fr::kEventOccurredPin))
            p_Out->eventOccurredOut = true;

        if (!p_Out->triggerIn && PinIs(s_Link.toPinName, fr::kDianaLinePin))
            p_Out->triggerIn = true;

        const std::string_view s_To(s_Link.toPinName.c_str(), s_Link.toPinName.size());

        if (!p_Out->storyPinIn && fr::IsStoryInputPin(s_To))
            p_Out->storyPinIn = true;

        if (!p_Out->exitPinIn && PinIs(s_Link.toPinName, fr::kHijackerActivatePin))
            p_Out->exitPinIn = true;

        if (!p_Out->hintPinIn && fr::IsHintQueuePin(s_To))
            p_Out->hintPinIn = true;
    }
}

__declspec(noinline) DWORD SafePinScan(const STemplateEntityBlueprint* p_Blueprint, PinScan* p_Out) {
    DWORD s_Code = 0;

    __try {
        PinScanOf(p_Blueprint, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

} // namespace

uint32_t ScanBriefingPins(const STemplateEntityBlueprint* p_Blueprint, bool* p_EventOccurredOut, bool* p_TriggerIn,
                          bool* p_StoryPinIn, bool* p_ExitPinIn, bool* p_HintPinIn) {
    *p_EventOccurredOut = false;
    *p_TriggerIn = false;
    *p_StoryPinIn = false;

    if (p_ExitPinIn)
        *p_ExitPinIn = false;

    if (p_HintPinIn)
        *p_HintPinIn = false;

    if (!p_Blueprint)
        return 0;

    PinScan s_Scan {};

    if (const DWORD s_Code = SafePinScan(p_Blueprint, &s_Scan))
        return static_cast<uint32_t>(s_Code);

    *p_EventOccurredOut = s_Scan.eventOccurredOut;
    *p_TriggerIn = s_Scan.triggerIn;
    *p_StoryPinIn = s_Scan.storyPinIn;

    if (p_ExitPinIn)
        *p_ExitPinIn = s_Scan.exitPinIn;

    if (p_HintPinIn)
        *p_HintPinIn = s_Scan.hintPinIn;

    return 0;
}

std::optional<fr::BriefingGraph> CopyBriefingGraph(const STemplateEntityBlueprint* p_Blueprint, std::string* p_Why) {
    const std::optional<std::vector<BlueprintLink>> s_Links = ReadBlueprintLinks(p_Blueprint, p_Why);

    if (!s_Links)
        return std::nullopt;

    size_t s_Count = 0;

    if (const DWORD s_Code = SafeSubCount(p_Blueprint, &s_Count)) {
        *p_Why = FaultWhy("reading the sub-entity count", s_Code);
        return std::nullopt;
    }

    if (s_Count == 0 || s_Count > kMaxBlueprintElements) {
        *p_Why = fmt::format("implausible sub-entity count {}", s_Count);
        return std::nullopt;
    }

    fr::BriefingGraph s_Graph;
    s_Graph.ids.resize(s_Count);
    s_Graph.names.resize(s_Count);

    for (size_t i = 0; i < s_Count; ++i) {
        BlueprintSubName s_Name {};

        if (const DWORD s_Code = ReadBlueprintSubName(p_Blueprint, i, &s_Name)) {
            *p_Why = FaultWhy("reading a sub-entity name", s_Code);
            return std::nullopt;
        }

        s_Graph.ids[i] = s_Name.id;
        s_Graph.names[i] = s_Name.name;
    }

    s_Graph.links.reserve(s_Links->size());

    for (const BlueprintLink& s_Link : *s_Links) {
        const fr::BriefingLinkKind s_Kind =
            s_Link.kind == BlueprintLink::Kind::Connection         ? fr::BriefingLinkKind::Connection
            : s_Link.kind == BlueprintLink::Kind::OutputForwarding ? fr::BriefingLinkKind::OutputForwarding
                                                                   : fr::BriefingLinkKind::InputForwarding;
        s_Graph.links.push_back({s_Link.from, s_Link.fromPin, s_Link.to, s_Link.toPin, s_Kind});
    }

    return s_Graph;
}
