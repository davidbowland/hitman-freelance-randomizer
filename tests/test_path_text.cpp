#include "doctest.h"

#include "PathText.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace {

// UTF-8 bytes as a std::string (u8"" literals are char8_t).
std::string Bytes(std::u8string_view p_Text) {
    return std::string(p_Text.begin(), p_Text.end());
}

} // namespace

TEST_CASE("path text: a name outside ASCII comes back as its UTF-8 bytes") {
    const std::filesystem::path s_Path(
        std::u8string(u8"J\u00fcrgen/Retail/mods/\u0397\u03bb\u03af\u03b1\u03c2/FreelancerEssentials.dll"));

    CHECK(fr::PathUtf8(s_Path) ==
          Bytes(u8"J\u00fcrgen/Retail/mods/\u0397\u03bb\u03af\u03b1\u03c2/FreelancerEssentials.dll"));
    CHECK(fr::PathUtf8(s_Path.parent_path().filename()) == Bytes(u8"\u0397\u03bb\u03af\u03b1\u03c2"));
    CHECK(fr::LogPathText(s_Path) == fr::PathUtf8(s_Path));
}

TEST_CASE("path text: an empty path") {
    CHECK(fr::PathUtf8(std::filesystem::path()).empty());
    CHECK(fr::LogPathText(std::filesystem::path()) == "path unread");
}
