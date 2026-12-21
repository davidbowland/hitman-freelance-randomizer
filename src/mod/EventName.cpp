#include "EventName.h"

#include "Guard.h"

#include <Glacier/ZObject.h>
#include <Glacier/ZString.h>

#include <algorithm>
#include <cstring>
#include <string_view>

namespace {

using PairArray = TArray<SDynamicObjectKeyValuePair>;

// Workers and guards follow the pattern in Guard.h.

__declspec(noinline) void EventNameOf(const ZDynamicObject* p_Event, EventNameOut* p_Out) {
    p_Out->name[0] = '\0';
    const PairArray* s_Pairs = p_Event->As<PairArray>();

    if (!s_Pairs)
        return;

    for (size_t i = 0; i < s_Pairs->size(); ++i) {
        const SDynamicObjectKeyValuePair& s_Pair = (*s_Pairs)[i];

        if (s_Pair.sKey.ToStringView() != "Name")
            continue;

        if (const ZString* s_Text = s_Pair.value.As<ZString>()) {
            const std::string_view s_View = s_Text->ToStringView();
            const size_t s_Count = std::min(s_View.size(), sizeof(p_Out->name) - 1);
            std::memcpy(p_Out->name, s_View.data(), s_Count);
            p_Out->name[s_Count] = '\0';
        }

        return;
    }
}

__declspec(noinline) DWORD GuardedEventName(const ZDynamicObject* p_Event, EventNameOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        EventNameOf(p_Event, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

} // namespace

uint32_t SafeEventName(const ZDynamicObject* p_Event, EventNameOut* p_Out) {
    return static_cast<uint32_t>(GuardedEventName(p_Event, p_Out));
}
