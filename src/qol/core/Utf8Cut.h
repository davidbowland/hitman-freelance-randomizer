#pragma once

// Cutting UTF-8 text to a byte budget without splitting a character (qol/mod/UiText.cpp cuts the game's UI text to its
// 159-byte buffer with it, and PickupNotice.h shortens notice lines).

#include <cstddef>
#include <string_view>

namespace fr {

// The length of text cut to at most max bytes without splitting a UTF-8 character: back off over continuation bytes
// (10xxxxxx) to the start of the character that would be cut. Text that fits is kept whole. Not a validator: malformed
// text is cut at a byte that is not a continuation byte.
inline size_t Utf8Cut(std::string_view text, size_t max) {
    if (text.size() <= max)
        return text.size();

    size_t s_Cut = max;

    while (s_Cut > 0 && (static_cast<unsigned char>(text[s_Cut]) & 0xC0) == 0x80)
        --s_Cut;

    return s_Cut;
}

} // namespace fr
