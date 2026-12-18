#include "BugReportZip.h"

#include <miniz.h>

#include <cerrno>
#include <chrono>
#include <fstream>
#include <memory>
#include <system_error>
#include <thread>

namespace fr {

namespace {

// A miniz heap writer, ended when it goes out of scope.
struct HeapZipWriter {
    mz_zip_archive zip {};
    bool open = false;

    HeapZipWriter() { open = mz_zip_writer_init_heap(&zip, 0, 0) != MZ_FALSE; }
    ~HeapZipWriter() {
        if (open)
            mz_zip_writer_end(&zip);
    }

    HeapZipWriter(const HeapZipWriter&) = delete;
    HeapZipWriter& operator=(const HeapZipWriter&) = delete;
};

struct MzFree {
    void operator()(void* p_Mem) const { mz_free(p_Mem); }
};

// A rename, tried a few times: antivirus often holds a freshly written file open for a moment.
void RenameWithRetry(const std::filesystem::path& p_From, const std::filesystem::path& p_To, std::error_code& p_Error) {
    constexpr int kTries = 5;
    constexpr auto kPause = std::chrono::milliseconds(200);

    for (int s_Try = 1;; ++s_Try) {
        std::filesystem::rename(p_From, p_To, p_Error);

        if (!p_Error || s_Try == kTries)
            return;

        std::this_thread::sleep_for(kPause);
    }
}

} // namespace

std::filesystem::path ZipTempPath(const std::filesystem::path& p_Path) {
    std::filesystem::path s_Path = p_Path;
    s_Path += ".tmp";
    return s_Path;
}

std::optional<ZipError> WriteZipAtomic(const std::filesystem::path& p_Path,
                                       const std::vector<std::pair<std::string, std::string>>& p_Entries,
                                       const std::function<void(size_t, size_t)>& p_OnProgress,
                                       std::stop_token p_Stop) {
    const std::filesystem::path s_Folder = p_Path.parent_path();
    std::error_code s_Error;

    if (!s_Folder.empty()) {
        std::filesystem::create_directories(s_Folder, s_Error);

        if (s_Error || !std::filesystem::is_directory(s_Folder, s_Error))
            return ZipError::FolderCreate;
    }

    HeapZipWriter s_Writer;

    if (!s_Writer.open)
        return ZipError::Write;

    for (size_t s_Index = 0; s_Index < p_Entries.size(); ++s_Index) {
        if (p_Stop.stop_requested())
            return ZipError::Stopped;

        const auto& [s_Name, s_Bytes] = p_Entries[s_Index];

        if (!mz_zip_writer_add_mem(&s_Writer.zip, s_Name.c_str(), s_Bytes.data(), s_Bytes.size(), MZ_DEFAULT_LEVEL))
            return ZipError::Write;

        if (p_OnProgress)
            p_OnProgress(s_Index + 1, p_Entries.size());
    }

    if (p_Stop.stop_requested())
        return ZipError::Stopped;

    void* s_Mem = nullptr;
    size_t s_Size = 0;

    if (!mz_zip_writer_finalize_heap_archive(&s_Writer.zip, &s_Mem, &s_Size))
        return ZipError::Write;

    const std::unique_ptr<void, MzFree> s_Archive(s_Mem);
    const std::filesystem::space_info s_Space =
        std::filesystem::space(s_Folder.empty() ? std::filesystem::path(".") : s_Folder, s_Error);

    if (!s_Error && s_Space.available < s_Size)
        return ZipError::DiskFull;

    const std::filesystem::path s_Temp = ZipTempPath(p_Path);

    const auto s_Fail = [&](ZipError p_Why) {
        std::error_code s_Ignored;
        std::filesystem::remove(s_Temp, s_Ignored);
        return p_Why;
    };

    {
        errno = 0;
        std::ofstream s_Out(s_Temp, std::ios::binary | std::ios::trunc);

        if (s_Out)
            s_Out.write(static_cast<const char*>(s_Archive.get()), static_cast<std::streamsize>(s_Size));

        s_Out.close();

        if (!s_Out)
            return s_Fail(errno == ENOSPC ? ZipError::DiskFull : ZipError::Write);
    }

    // std::filesystem::rename replaces an existing file, so the name is checked first.
    if (std::filesystem::exists(p_Path, s_Error) || s_Error)
        return s_Fail(s_Error ? ZipError::Rename : ZipError::NameTaken);

    RenameWithRetry(s_Temp, p_Path, s_Error);

    if (s_Error)
        return s_Fail(ZipError::Rename);

    return std::nullopt;
}

} // namespace fr
