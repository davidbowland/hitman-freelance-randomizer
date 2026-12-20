#include "BlueprintRead.h"

#include "../core/MissionStories.h"
#include "../core/VariantComments.h"
#include "../core/VariantExits.h"
#include "EngineText.h"
#include "Guard.h"

// EntityFactory.h needs ZEntity.h (and through it ZObject.h) first.
#include <Glacier/ZEntity.h>

#include <Glacier/CompileReflection.h>
#include <Glacier/EntityFactory.h>

#include <fmt/format.h>

#include <algorithm>
#include <cstring>
#include <string_view>

namespace {

std::string FaultWhy(const char* p_Step, DWORD p_Code) {
    return fmt::format("{}: {}", p_Step, FaultText(p_Code));
}

// Workers and guards follow the pattern in Guard.h.

struct LinkCounts {
    size_t counts[3];
};

__declspec(noinline) void LinkCountsOf(const STemplateEntityBlueprint* p_Blueprint, LinkCounts* p_Out) {
    p_Out->counts[0] = p_Blueprint->pinConnections.size();
    p_Out->counts[1] = p_Blueprint->inputPinForwardings.size();
    p_Out->counts[2] = p_Blueprint->outputPinForwardings.size();
}

__declspec(noinline) DWORD SafeLinkCounts(const STemplateEntityBlueprint* p_Blueprint, LinkCounts* p_Out) {
    DWORD s_Code = 0;

    __try {
        LinkCountsOf(p_Blueprint, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

void CopyPin(const ZString& p_Name, char* p_Out, size_t p_Size) {
    const size_t s_Length = std::min<size_t>(p_Name.size(), p_Size - 1);

    if (s_Length > 0)
        std::memcpy(p_Out, p_Name.c_str(), s_Length);

    p_Out[s_Length] = '\0';
}

__declspec(noinline) void LinkOf(const STemplateEntityBlueprint* p_Blueprint, int p_Array, size_t p_Index,
                                 BlueprintLink* p_Out) {
    const TArray<SEntityTemplatePinConnection>& s_Array = p_Array == 0   ? p_Blueprint->pinConnections
                                                          : p_Array == 1 ? p_Blueprint->inputPinForwardings
                                                                         : p_Blueprint->outputPinForwardings;
    const SEntityTemplatePinConnection& s_Link = s_Array[p_Index];
    p_Out->from = s_Link.fromID;
    p_Out->to = s_Link.toID;
    CopyPin(s_Link.fromPinName, p_Out->fromPin, sizeof(p_Out->fromPin));
    CopyPin(s_Link.toPinName, p_Out->toPin, sizeof(p_Out->toPin));
}

__declspec(noinline) DWORD SafeLink(const STemplateEntityBlueprint* p_Blueprint, int p_Array, size_t p_Index,
                                    BlueprintLink* p_Out) {
    DWORD s_Code = 0;

    __try {
        LinkOf(p_Blueprint, p_Array, p_Index, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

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

__declspec(noinline) void RootOf(const STemplateEntityBlueprint* p_Blueprint, int32_t* p_Out) {
    *p_Out = p_Blueprint->rootEntityIndex;
}

__declspec(noinline) DWORD SafeRoot(const STemplateEntityBlueprint* p_Blueprint, int32_t* p_Out) {
    DWORD s_Code = 0;

    __try {
        RootOf(p_Blueprint, p_Out);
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

std::optional<std::vector<BlueprintLink>> ReadBlueprintLinks(const STemplateEntityBlueprint* p_Blueprint,
                                                             std::string* p_Why) {
    if (!p_Blueprint) {
        *p_Why = "no template blueprint";
        return std::nullopt;
    }

    LinkCounts s_Counts {};

    if (const DWORD s_Code = SafeLinkCounts(p_Blueprint, &s_Counts)) {
        *p_Why = FaultWhy("reading the pin connection counts", s_Code);
        return std::nullopt;
    }

    for (const size_t s_Count : s_Counts.counts) {
        if (s_Count > kMaxBlueprintElements) {
            *p_Why = fmt::format("implausible pin connection count {}", s_Count);
            return std::nullopt;
        }
    }

    constexpr BlueprintLink::Kind kKinds[3] {BlueprintLink::Kind::Connection, BlueprintLink::Kind::InputForwarding,
                                             BlueprintLink::Kind::OutputForwarding};
    std::vector<BlueprintLink> s_Links;
    s_Links.reserve(s_Counts.counts[0] + s_Counts.counts[1] + s_Counts.counts[2]);

    for (int a = 0; a < 3; ++a) {
        for (size_t i = 0; i < s_Counts.counts[a]; ++i) {
            BlueprintLink s_Link {};

            if (const DWORD s_Code = SafeLink(p_Blueprint, a, i, &s_Link)) {
                *p_Why = FaultWhy("reading a pin connection", s_Code);
                return std::nullopt;
            }

            s_Link.kind = kKinds[a];
            s_Links.push_back(s_Link);
        }
    }

    return s_Links;
}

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

uint32_t ReadBlueprintRoot(const STemplateEntityBlueprint* p_Blueprint, int32_t* p_Out) {
    if (!p_Blueprint)
        return EXCEPTION_ACCESS_VIOLATION;

    int32_t s_Root = -1;

    if (const DWORD s_Code = SafeRoot(p_Blueprint, &s_Root))
        return static_cast<uint32_t>(s_Code);

    *p_Out = s_Root;
    return 0;
}
