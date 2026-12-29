#pragma once

// Replaces a small file whole, so a crash while writing never leaves half of it.

#include <filesystem>
#include <string_view>

namespace fr {

// Writes p_Text to "<file>.tmp" and renames that to p_Path. False when either fails: the file is as it was, and the
// temporary one is removed.
bool WriteFileAtomically(const std::filesystem::path& p_Path, std::string_view p_Text);

} // namespace fr
