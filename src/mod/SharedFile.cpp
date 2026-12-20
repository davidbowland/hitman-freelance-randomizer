#include <Common.h> // Windows.h with NOMINMAX, as the SDK headers need

#include "SharedFile.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace {

// The largest file read. The callers read a log (capped at 8 MiB as it is written, ModLogCap.h), mods.ini, or the
// other edition's settings file (the last two a few KiB), so 32 MiB is headroom over the largest of them. A bigger
// file is not one the mod expects, and is not read.
constexpr uint64_t kMaxSharedFileBytes = 32ull << 20;
// ReadFile's chunk.
constexpr DWORD kReadChunk = 1u << 20;

class FileHandle {
public:
    explicit FileHandle(HANDLE p_Handle) : m_Handle(p_Handle) {}
    ~FileHandle() {
        if (m_Handle != INVALID_HANDLE_VALUE)
            CloseHandle(m_Handle);
    }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;

    HANDLE get() const { return m_Handle; }
    explicit operator bool() const { return m_Handle != INVALID_HANDLE_VALUE; }

private:
    HANDLE m_Handle;
};

} // namespace

namespace fr {

SharedFileRead ReadSharedFile(const std::filesystem::path& p_Path) {
    SharedFileRead s_Read;
    const FileHandle s_File(CreateFileW(p_Path.c_str(), GENERIC_READ,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL, nullptr));

    if (!s_File) {
        const DWORD s_Error = GetLastError();
        s_Read.missing = s_Error == ERROR_FILE_NOT_FOUND || s_Error == ERROR_PATH_NOT_FOUND;
        return s_Read;
    }

    LARGE_INTEGER s_Size {};

    if (!GetFileSizeEx(s_File.get(), &s_Size) || s_Size.QuadPart < 0 ||
        static_cast<uint64_t>(s_Size.QuadPart) > kMaxSharedFileBytes)
        return s_Read;

    // The size when opened: lines written after it wait for the next read.
    s_Read.bytes.resize(static_cast<size_t>(s_Size.QuadPart));
    size_t s_At = 0;

    while (s_At < s_Read.bytes.size()) {
        const DWORD s_Want = static_cast<DWORD>(std::min<size_t>(s_Read.bytes.size() - s_At, kReadChunk));
        DWORD s_Got = 0;

        if (!ReadFile(s_File.get(), s_Read.bytes.data() + s_At, s_Want, &s_Got, nullptr))
            return s_Read;

        if (s_Got == 0)
            break;

        s_At += s_Got;
    }

    s_Read.bytes.resize(s_At);
    s_Read.ok = true;
    return s_Read;
}

} // namespace fr
