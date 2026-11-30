#include "doctest.h"

#include "Utf8Cut.h"

#include <string>
#include <string_view>

namespace {

// The cut text itself.
std::string_view Cut(std::string_view p_Text, size_t p_Max) {
    return p_Text.substr(0, fr::Utf8Cut(p_Text, p_Max));
}

} // namespace

TEST_CASE("utf8 cut: ASCII is cut at the byte budget") {
    CHECK(fr::Utf8Cut("Sieger 300 Viper", 6) == 6);
    CHECK(Cut("Sieger 300 Viper", 6) == "Sieger");
    CHECK(fr::Utf8Cut("abc", 0) == 0);
}

TEST_CASE("utf8 cut: a two- or three-byte character across the budget is left out whole") {
    // "Café": 'é' is C3 A9 at bytes 3..4.
    const std::string_view s_Cafe = "Caf\xC3\xA9";
    CHECK(fr::Utf8Cut(s_Cafe, 4) == 3); // would split 'é'
    CHECK(fr::Utf8Cut(s_Cafe, 3) == 3); // the budget ends before it
    // "€" is E2 82 AC: any cut inside it backs off to its start.
    const std::string_view s_Euro = "1\xE2\x82\xAC";
    CHECK(fr::Utf8Cut(s_Euro, 2) == 1);
    CHECK(fr::Utf8Cut(s_Euro, 3) == 1);
}

TEST_CASE("utf8 cut: a four-byte character is never split") {
    // U+1F600 is F0 9F 98 80.
    const std::string_view s_Face = "ab\xF0\x9F\x98\x80"
                                    "cd";
    CHECK(fr::Utf8Cut(s_Face, 2) == 2);
    CHECK(fr::Utf8Cut(s_Face, 3) == 2);
    CHECK(fr::Utf8Cut(s_Face, 4) == 2);
    CHECK(fr::Utf8Cut(s_Face, 5) == 2);
    CHECK(fr::Utf8Cut(s_Face, 6) == 6);
    CHECK(Cut(s_Face, 7) == "ab\xF0\x9F\x98\x80"
                            "c");
    // Only the character: nothing fits short of all four bytes.
    CHECK(fr::Utf8Cut("\xF0\x9F\x98\x80", 3) == 0);
}

TEST_CASE("utf8 cut: text of exactly the budget, or shorter, is kept whole") {
    CHECK(fr::Utf8Cut("abcd", 4) == 4);
    CHECK(fr::Utf8Cut("Caf\xC3\xA9", 5) == 5); // ends in a multi-byte character
    CHECK(fr::Utf8Cut("abc", 159) == 3);
}

TEST_CASE("utf8 cut: empty text is empty") {
    CHECK(fr::Utf8Cut("", 0) == 0);
    CHECK(fr::Utf8Cut("", 159) == 0);
}

TEST_CASE("utf8 cut: the UI text buffer's 159 bytes on a character boundary") {
    // 158 ASCII bytes, then 'é' (2 bytes): 160 bytes, cut to 158.
    const std::string s_Long = std::string(158, 'a') + "\xC3\xA9";
    CHECK(fr::Utf8Cut(s_Long, 159) == 158);
    // 157 ASCII bytes, then 'é': 159 bytes, kept whole.
    const std::string s_Fits = std::string(157, 'a') + "\xC3\xA9";
    CHECK(fr::Utf8Cut(s_Fits, 159) == 159);
}
