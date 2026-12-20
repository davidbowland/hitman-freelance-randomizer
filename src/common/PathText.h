#pragma once

// A path as UTF-8 text, for log lines and messages. Under MSVC path::string() converts to the ANSI code page and
// throws for a name outside it (a user or folder name in another script); these never throw.

#include <filesystem>
#include <string>

namespace fr {

// p_Path in UTF-8; empty when the path is empty or can't be converted.
inline std::string PathUtf8(const std::filesystem::path& p_Path) noexcept {
    try {
        const std::u8string s_Text = p_Path.u8string();
        return std::string(s_Text.begin(), s_Text.end());
    }
    catch (...) {
        return {};
    }
}

// p_Path in UTF-8 for a log line: "path unread" when empty, "path unreadable" when it can't be converted.
inline std::string LogPathText(const std::filesystem::path& p_Path) noexcept {
    try {
        if (p_Path.empty())
            return "path unread";

        const std::u8string s_Text = p_Path.u8string();
        return std::string(s_Text.begin(), s_Text.end());
    }
    catch (...) {
        return "path unreadable";
    }
}

} // namespace fr
