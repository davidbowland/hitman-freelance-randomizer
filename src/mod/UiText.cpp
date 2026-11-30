// The game's UI text lookup (see UiText.h). The one engine call is guarded as Guard.h says.

#include "UiText.h"

#include "EngineText.h"
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"

#include "../core/Utf8Cut.h"

#include <Globals.h>
#include <Hooks.h>

#include <Glacier/Hash.h>
#include <Glacier/ZString.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace {

// HookBase::m_OriginalFunc is protected: a pointer to it taken in a derived class's scope reads it from any hook. The
// class is never made (HookBase is abstract).
struct OriginalOf : HookBase {
    static void* Of(const HookBase& p_Hook) { return p_Hook.*(&OriginalOf::m_OriginalFunc); }
};

struct LookupArgs {
    ZUIText* instance;
    int32_t hash;
    bool found;
    char text[160]; // cut to fit, at a UTF-8 character's start
};

__declspec(noinline) void LookupOf(LookupArgs* p_Args) {
    ZString s_Result;
    int32_t s_Markup = 0;
    // CallOriginal: the game's function itself, not Call, which runs every mod's detours inside the SDK's hook lock.
    // So other mods' text replacements don't apply to these names (accepted: the labels are the mod's own).
    p_Args->found =
        Hooks::ZUIText_TryGetTextFromNameHash->CallOriginal(p_Args->instance, p_Args->hash, s_Result, s_Markup);

    if (!p_Args->found)
        return;

    const std::string_view s_Text = s_Result.ToStringView();
    const size_t s_Count = fr::Utf8Cut(s_Text, sizeof(p_Args->text) - 1);
    std::memcpy(p_Args->text, s_Text.data(), s_Count);
    p_Args->text[s_Count] = '\0';
}

__declspec(noinline) DWORD SafeLookup(LookupArgs* p_Args) {
    DWORD s_Code = 0;

    __try {
        LookupOf(p_Args);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// Set at the first fault: the lookup is not called again this session (Unavailable). Game thread only.
bool g_Faulted = false;

std::string Trimmed(std::string_view p_Text) {
    constexpr std::string_view s_Space = " \t\r\n\f\v";
    const size_t s_First = p_Text.find_first_not_of(s_Space);

    if (s_First == std::string_view::npos)
        return {};

    return std::string(p_Text.substr(s_First, p_Text.find_last_not_of(s_Space) - s_First + 1));
}

} // namespace

UiTextResult LookUpUiText(std::string_view p_Key) {
    UiTextResult s_Out;
    const std::string s_Key = Trimmed(p_Key);

    if (s_Key.empty())
        return s_Out;

    if (g_Faulted) {
        s_Out.outcome = UiTextOutcome::Unavailable;
        return s_Out;
    }

    // CallOriginal calls through the hook's original function pointer, which the SDK sets when it installs the hook:
    // until then (or if it never does) there is nothing to call.
    if (!Hooks::ZUIText_TryGetTextFromNameHash || !OriginalOf::Of(*Hooks::ZUIText_TryGetTextFromNameHash)) {
        s_Out.outcome = UiTextOutcome::Unavailable;
        return s_Out;
    }

    // Read fresh each call: the game may replace its ZUIText (no instance is kept between calls).
    ZUIText* const s_Instance = Globals::UIText;

    if (!s_Instance) {
        s_Out.outcome = UiTextOutcome::NoInstance;
        return s_Out;
    }

    std::string s_Upper = s_Key;
    std::transform(s_Upper.begin(), s_Upper.end(), s_Upper.begin(),
                   [](unsigned char p_Char) { return static_cast<char>(std::toupper(p_Char)); });

    for (const bool s_IsUpper : {true, false}) {
        if (!s_IsUpper && s_Upper == s_Key)
            break;

        const std::string& s_Form = s_IsUpper ? s_Upper : s_Key;
        LookupArgs s_Args {};
        s_Args.instance = s_Instance;
        s_Args.hash = static_cast<int32_t>(Hash::Crc32(s_Form.data(), s_Form.size()));

        if (s_IsUpper)
            s_Out.hash = static_cast<uint32_t>(s_Args.hash);

        if (const DWORD s_Code = SafeLookup(&s_Args)) {
            g_Faulted = true;
            LogTo(fr::LogTopic::Loadout, "UI text lookup faulted ({}) for \"{}\": not called again this session",
                  FaultText(s_Code), s_Form);
            s_Out.outcome = UiTextOutcome::Fault;
            s_Out.code = s_Code;
            return s_Out;
        }

        std::string s_Text = s_Args.found ? Trimmed(s_Args.text) : std::string();

        if (!s_Text.empty()) {
            s_Out.outcome = UiTextOutcome::Found;
            s_Out.text = std::move(s_Text);
            s_Out.hash = static_cast<uint32_t>(s_Args.hash);
            s_Out.upper = s_IsUpper;
            return s_Out;
        }
    }

    s_Out.outcome = UiTextOutcome::NotFound;
    return s_Out;
}

std::string UiTextOutcomeText(const UiTextResult& p_Result) {
    switch (p_Result.outcome) {
        case UiTextOutcome::Found: return "found";
        case UiTextOutcome::NotFound: return "not found";
        case UiTextOutcome::NoInstance: return "no Globals::UIText yet";
        case UiTextOutcome::Unavailable: return "unavailable (no original function, or an earlier lookup faulted)";
        case UiTextOutcome::Fault: break;
    }

    char s_Text[32];
    std::snprintf(s_Text, sizeof(s_Text), "faulted 0x%08X", static_cast<unsigned>(p_Result.code));
    return s_Text;
}
