#pragma once

// Text of pro.repo values copied into fixed-size records (Repository.h). CopyStringOnly reads engine memory: call it
// inside a guarded pass.

#include <Glacier/CompileReflection.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZString.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string_view>

// p_Text cut to fit p_Out, null-terminated.
inline void CopyText(const char* p_Text, size_t p_Length, char* p_Out, size_t p_OutSize) {
    const size_t s_Count = std::min(p_Length, p_OutSize - 1);
    std::memcpy(p_Out, p_Text, s_Count);
    p_Out[s_Count] = '\0';
}

// A ZString value as text; other types leave p_Out empty.
inline void CopyStringOnly(const ZObjectRef& p_Value, char* p_Out, size_t p_OutSize) {
    if (const ZString* s_Text = p_Value.As<ZString>()) {
        const std::string_view s_View = s_Text->ToStringView();
        CopyText(s_View.data(), s_View.size(), p_Out, p_OutSize);
    }
}
