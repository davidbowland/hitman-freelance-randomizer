#pragma once

// The game's localized UI text for a localization key (a pro.repo item's Name_LOC, such as
// "ui_prop_tool_rusty_nail_onetimeuse_name"), through the game's own lookup (ZUIText::TryGetTextFromNameHash).
//
// The lookup is the game's original function (the SDK hook's CallOriginal), not the hook's Call: Call would run every
// mod's detours inside the SDK's hook lock, from the labels' walk. The accepted trade-off: other mods' text
// replacements don't apply to these names. The instance is Globals::UIText, read fresh each call (none is kept).
//
// The key's hash is the CRC-32 of the key in upper case (the localization tables' form), and, when that finds
// nothing, of the key as it is. The call is guarded: a fault gives no text. The text is cut to 159 bytes at a UTF-8
// character's start. After the first fault the lookup is not called again this session (logged once): every later
// call is Unavailable.
//
// Unconfirmed in the game: that Name_LOC hashes this way, and that the lookup is safe off the UI's own callers (it is
// called on the game thread, from the NPC labels' walk).

#include <cstdint>
#include <string>
#include <string_view>

enum class UiTextOutcome : uint8_t {
    Found,       // text holds the game's text
    NotFound,    // the lookup knows neither hash (or gave empty text)
    NoInstance,  // no Globals::UIText yet (try again later)
    Fault,       // the call faulted (code)
    Unavailable, // no lookup this session: the SDK hook has no original function, or an earlier call faulted
};

struct UiTextResult {
    UiTextOutcome outcome = UiTextOutcome::NotFound;
    std::string text;
    uint32_t hash = 0; // the hash that found the text, else the upper-case key's
    bool upper = true; // the upper-case key's hash found it (or was tried alone)
    uint32_t code = 0; // Fault: the exception code
};

// Game thread. Empty key: NotFound. Unavailable, before anything else, after a fault this session or while the hook's
// original function pointer is null (CallOriginal would call through it).
UiTextResult LookUpUiText(std::string_view p_Key);

// For the log: "found", "not found", "no Globals::UIText yet", "faulted 0x...", "unavailable (...)".
std::string UiTextOutcomeText(const UiTextResult& p_Result);
