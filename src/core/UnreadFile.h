#pragma once

// Keeps a file that couldn't be read from being replaced: it is moved aside before a new one is written.

#include <cstdint>
#include <filesystem>
#include <system_error>

namespace fr {

enum class UnreadMove : uint8_t {
    Moved,   // it is at UnreadPath now
    Missing, // there is no such file any more, so nothing to keep
    Failed,  // it is still where it was: don't write there
};

// "<file>.unread": one fixed name, so there is never more than one.
std::filesystem::path UnreadPath(const std::filesystem::path& p_Path);

// Moves p_Path to UnreadPath(p_Path), replacing a file kept there earlier. p_Error says why it Failed.
UnreadMove MoveUnreadAside(const std::filesystem::path& p_Path, std::error_code& p_Error);

} // namespace fr
