#pragma once

// Reading a file another process (or the mod's own logger) may be writing: the bug report's logs and mods.ini, and the
// settings files of the other editions.

#include <filesystem>
#include <string>

namespace fr {

struct SharedFileRead {
    bool ok = false;      // the file was read whole
    bool missing = false; // no such file (or no such folder): ERROR_FILE_NOT_FOUND or ERROR_PATH_NOT_FOUND
    std::string bytes;
};

// A file's bytes, opened for shared reads, writes and deletes: the mod's logger keeps its log open for writing
// (spdlog opens it _SH_DENYNO), and a read must not stop it. A file over 32 MiB is not read.
SharedFileRead ReadSharedFile(const std::filesystem::path& p_Path);

} // namespace fr
