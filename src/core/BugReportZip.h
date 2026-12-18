#pragma once

// The bug report's zip file. The archive is built in memory with miniz (deflate), then written through
// std::filesystem, so a folder name outside the ANSI code page works, and it only takes its real name once it is
// complete: a failure never leaves a partial .zip behind.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace fr {

// Why WriteZipAtomic wrote nothing.
enum class ZipError : uint8_t {
    DiskFull,     // the drive has less free space than the archive, or the write ran out of space
    FolderCreate, // the target's folder is missing and couldn't be created
    Write,        // the archive couldn't be built, or its temp file couldn't be written
    Rename,       // the temp file couldn't take the target's name
    NameTaken,    // a file already has the target's name; it is left as it was, so pick another name
    Stopped,      // a stop was requested before the file was written
};

// Writes a zip at p_Path holding p_Entries (name, bytes), in order, each deflated. Creates p_Path's folder when it is
// missing. The archive goes to "<p_Path>.tmp" first and is then renamed to p_Path; an existing p_Path is never
// overwritten (NameTaken). On any failure the temp file is removed and nothing is left at p_Path.
//
// p_OnProgress (may be empty) is called after each entry is added, with (entries added, entry count). p_Stop is
// checked before each entry and before the file is written; a stop request returns Stopped and writes nothing.
//
// Empty on success.
std::optional<ZipError> WriteZipAtomic(const std::filesystem::path& p_Path,
                                       const std::vector<std::pair<std::string, std::string>>& p_Entries,
                                       const std::function<void(size_t, size_t)>& p_OnProgress, std::stop_token p_Stop);

// "<p_Path>.tmp": where WriteZipAtomic writes before renaming.
std::filesystem::path ZipTempPath(const std::filesystem::path& p_Path);

} // namespace fr
