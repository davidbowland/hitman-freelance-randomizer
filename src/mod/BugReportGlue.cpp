// The bug report's Windows side: reading the logs while the mod writes them, the context the report carries (the
// platform, the other mods, the local time), the zip made on m_ReportThread, and Explorer for the folder
// (BugReport.h and BugReportZip.h have the rest; BugReportUi.cpp draws the tab). Nothing here uses the network: the
// GitHub form opens in the player's browser.
#include <Common.h> // Windows.h with NOMINMAX, as the SDK headers need

#include "FreelancerRandomizer.h"

#include "BugReportZip.h"
#include "ModLog.h"

#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <filesystem>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

// A log is capped at 8 MiB as it is written (ModLogCap.h); 32 MiB is deliberate headroom over that cap. A file
// bigger than this is not one of the mod's, and is not read.
constexpr uint64_t kMaxLogBytes = 32ull << 20;
// ReadFile's chunk.
constexpr DWORD kReadChunk = 1u << 20;
// Tries at a file name another process took between the check and the rename.
constexpr int kNameTries = 3;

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

struct FileRead {
    bool found = false; // the file exists
    bool ok = false;    // and was read whole
    std::string bytes;
};

// A file's bytes, opened for shared reads, writes and deletes: the mod's logger keeps its log open for writing
// (spdlog opens it _SH_DENYNO), and a read must not stop it.
FileRead ReadSharedFile(const std::filesystem::path& p_Path) {
    FileRead s_Read;
    const FileHandle s_File(CreateFileW(p_Path.c_str(), GENERIC_READ,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL, nullptr));

    if (!s_File) {
        const DWORD s_Error = GetLastError();
        s_Read.found = s_Error != ERROR_FILE_NOT_FOUND && s_Error != ERROR_PATH_NOT_FOUND;
        return s_Read;
    }

    s_Read.found = true;
    LARGE_INTEGER s_Size {};

    if (!GetFileSizeEx(s_File.get(), &s_Size) || s_Size.QuadPart < 0 ||
        static_cast<uint64_t>(s_Size.QuadPart) > kMaxLogBytes)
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

struct LogPaths {
    std::filesystem::path current;  // this launch's
    std::filesystem::path previous; // the launch before's
};

// A file's last write time, or empty when it is missing or its time can't be read.
std::optional<int64_t> WriteTime(const std::filesystem::path& p_Path) {
    std::error_code s_Error;
    const auto s_Time = std::filesystem::last_write_time(p_Path, s_Error);

    if (s_Error)
        return std::nullopt;

    return static_cast<int64_t>(s_Time.time_since_epoch().count());
}

// The logs to read in p_Folder (fr::ChooseLogNames says which).
LogPaths ChooseLogs(const std::filesystem::path& p_Folder) {
    const fr::ReportLogNames s_Names = fr::ChooseLogNames(WriteTime(p_Folder / "FreelancerRandomizer.log"),
                                                          WriteTime(p_Folder / "FreelancerRandomizer.new.log"));
    return {p_Folder / s_Names.current, p_Folder / s_Names.previous};
}

std::string Utf8(const std::filesystem::path& p_Path) {
    const std::u8string s_Text = p_Path.u8string();
    return std::string(s_Text.begin(), s_Text.end());
}

std::filesystem::path PathOfUtf8(std::string_view p_Text) {
    return std::filesystem::path(std::u8string(p_Text.begin(), p_Text.end()));
}

// The game's folder (Retail), where ZHMModSDK keeps mods.ini; empty when it can't be found.
std::filesystem::path GameDirectory() {
    // A long path (\\?\ or a long-path-aware install) can pass MAX_PATH: the buffer doubles until it fits, up to
    // the longest path Windows has (32,767 characters).
    std::vector<wchar_t> s_Path(MAX_PATH);

    while (true) {
        SetLastError(ERROR_SUCCESS);
        const DWORD s_Length = GetModuleFileNameW(nullptr, s_Path.data(), static_cast<DWORD>(s_Path.size()));

        if (s_Length == 0)
            return {};

        // Cut short, the length is the whole buffer and the error ERROR_INSUFFICIENT_BUFFER: try a bigger one.
        if (s_Length < s_Path.size() && GetLastError() != ERROR_INSUFFICIENT_BUFFER)
            return std::filesystem::path(std::wstring(s_Path.data(), s_Length)).parent_path();

        if (s_Path.size() >= 32768)
            return {};

        s_Path.resize(s_Path.size() * 2);
    }
}

// "Windows", or under Proton "Linux (Proton, Wine 9.0)": Wine's ntdll has wine_get_version, Windows' doesn't.
std::string PlatformText() {
    using WineVersion = const char* (*)();
    const HMODULE s_Ntdll = GetModuleHandleW(L"ntdll.dll");
    const FARPROC s_Proc = s_Ntdll ? GetProcAddress(s_Ntdll, "wine_get_version") : nullptr;

    if (!s_Proc)
        return "Windows";

    // Through void (*)(): the cast between unrelated function types that compilers accept without a warning.
    const auto s_WineVersion = reinterpret_cast<WineVersion>(reinterpret_cast<void (*)()>(s_Proc));
    const char* s_Version = s_WineVersion();
    return s_Version && *s_Version ? fmt::format("Linux (Proton, Wine {})", s_Version) : std::string("Linux (Proton)");
}

// %USERNAME%, which Redact also takes out of the logs; empty when unset.
std::string UsernameLeaf() {
    wchar_t s_Name[256] = {};
    const DWORD s_Length = GetEnvironmentVariableW(L"USERNAME", s_Name, static_cast<DWORD>(std::size(s_Name)));

    if (s_Length == 0 || s_Length >= std::size(s_Name))
        return {};

    return Utf8(std::filesystem::path(std::wstring(s_Name, s_Length)));
}

fr::LocalTime LocalTimeOf(const SYSTEMTIME& p_Time) {
    const std::chrono::local_days s_Day {std::chrono::year {p_Time.wYear} / std::chrono::month {p_Time.wMonth} /
                                         std::chrono::day {p_Time.wDay}};
    return fr::LocalTime {s_Day} + std::chrono::hours {p_Time.wHour} + std::chrono::minutes {p_Time.wMinute} +
           std::chrono::seconds {p_Time.wSecond} + std::chrono::milliseconds {p_Time.wMilliseconds};
}

// The letter of p_Path's drive ('C'), or 0 when it has none.
char DriveOf(const std::filesystem::path& p_Path) {
    const std::wstring s_Root = p_Path.root_name().wstring();

    if (s_Root.size() != 2 || s_Root[1] != L':')
        return 0;

    const wchar_t s_Letter = s_Root[0];

    if (s_Letter >= L'a' && s_Letter <= L'z')
        return static_cast<char>(s_Letter - L'a' + 'A');

    return s_Letter >= L'A' && s_Letter <= L'Z' ? static_cast<char>(s_Letter) : 0;
}

// What the failed box says for a zip write's error (NameTaken is retried before it gets here).
fr::ReportError ReportErrorOf(fr::ZipError p_Error) {
    switch (p_Error) {
        case fr::ZipError::DiskFull: return fr::ReportError::DiskFull;
        case fr::ZipError::FolderCreate: return fr::ReportError::FolderCreate;
        case fr::ZipError::Write: return fr::ReportError::Write;
        case fr::ZipError::Rename:
        case fr::ZipError::NameTaken: return fr::ReportError::Rename;
        case fr::ZipError::Stopped: break;
    }

    return fr::ReportError::Unknown;
}

// For the log.
std::string_view ZipErrorText(fr::ZipError p_Error) {
    switch (p_Error) {
        case fr::ZipError::DiskFull: return "the disk is full";
        case fr::ZipError::FolderCreate: return "the bug-reports folder can't be created";
        case fr::ZipError::Write: return "the zip couldn't be written";
        case fr::ZipError::Rename: return "the zip couldn't be renamed from its temp name";
        case fr::ZipError::NameTaken: return "every name tried was taken";
        case fr::ZipError::Stopped: break;
    }

    return "stopped";
}

// Both logs' parse, its views pointing into the text.
fr::ParsedLogs ParseReportLogs(const std::string& p_Current, const std::optional<std::string>& p_Previous) {
    fr::ReportLogs s_View {p_Current, std::nullopt};

    if (p_Previous)
        s_View.previous = *p_Previous;

    return fr::Parse(s_View);
}

std::string SizeText(uintmax_t p_Bytes) {
    if (p_Bytes < (1u << 20))
        return fmt::format("{} KB", (p_Bytes + 1023) / 1024);

    return fmt::format("{:.1f} MB", static_cast<double>(p_Bytes) / (1024.0 * 1024.0));
}

} // namespace

FreelancerRandomizer::ReportClock FreelancerRandomizer::ReportNow() {
    SYSTEMTIME s_Utc {};
    GetSystemTime(&s_Utc);
    SYSTEMTIME s_Local {};

    // The time zone the log's stamps use (spdlog's localtime_s).
    if (!SystemTimeToTzSpecificLocalTime(nullptr, &s_Utc, &s_Local))
        s_Local = s_Utc;

    ReportClock s_Clock;
    s_Clock.time = LocalTimeOf(s_Local);
    s_Clock.utcOffsetMinutes =
        static_cast<int>(std::chrono::duration_cast<std::chrono::minutes>(s_Clock.time - LocalTimeOf(s_Utc)).count());
    return s_Clock;
}

void FreelancerRandomizer::ReadReportLogs(ReportLogText& p_Logs) {
    const std::filesystem::path s_Folder = ModDirectory();

    if (s_Folder.empty())
        return;

    const LogPaths s_Paths = ChooseLogs(s_Folder);

    if (FileRead s_Current = ReadSharedFile(s_Paths.current); s_Current.ok) {
        p_Logs.current = fr::CompleteLines(std::move(s_Current.bytes));
        p_Logs.currentRead = true;
    }

    // A finished file: kept whole. One that can't be read is left out, as if there were none.
    if (FileRead s_Previous = ReadSharedFile(s_Paths.previous); s_Previous.ok && !s_Previous.bytes.empty())
        p_Logs.previous = std::move(s_Previous.bytes);
}

FreelancerRandomizer::ReportInputs FreelancerRandomizer::SnapshotReportInputs(const OverlaySnapshot& p_Snapshot) {
    ReportInputs s_Inputs;
    s_Inputs.description = m_ReportDescription;
    s_Inputs.range = m_ReportRange;
    s_Inputs.now = ReportNow();
    s_Inputs.scene = p_Snapshot.scene;
    s_Inputs.freelancerMission = p_Snapshot.isMission;
    const std::map<std::string, std::string> s_Settings = SettingsValues();
    s_Inputs.settings.insert(s_Settings.begin(), s_Settings.end());
    s_Inputs.usernameLeaf = UsernameLeaf();
    return s_Inputs;
}

bool FreelancerRandomizer::StartBundle(ReportInputs p_Inputs, double p_Now) {
    if (m_ReportBusy.exchange(true))
        return false;

    {
        std::lock_guard s_Lock(m_ReportMutex);

        if (!fr::BeginBundle(m_Bundle, p_Now)) {
            m_ReportBusy.store(false);
            return false;
        }

        m_ReportFormUrl.clear();
    }

    try {
        // The thread before this one has finished (m_ReportBusy was clear), so replacing it joins at once.
        m_ReportThread = std::jthread([this, s_Inputs = std::move(p_Inputs)](std::stop_token p_Stop) {
            // No exception leaves the thread: the box says something went wrong.
            try {
                RunBundle(s_Inputs, p_Stop);
            }
            catch (const std::exception& e) {
                LogError("bug report: failed: {}", e.what());
                std::lock_guard s_Lock(m_ReportMutex);
                fr::FailBundle(m_Bundle, fr::ReportError::Unknown, 0);
            }
            catch (...) {
                LogError("bug report: failed: unknown exception");
                std::lock_guard s_Lock(m_ReportMutex);
                fr::FailBundle(m_Bundle, fr::ReportError::Unknown, 0);
            }

            m_ReportBusy.store(false);
        });
    }
    catch (const std::exception& e) {
        LogError("bug report: failed: the thread couldn't start: {}", e.what());
        {
            std::lock_guard s_Lock(m_ReportMutex);
            fr::FailBundle(m_Bundle, fr::ReportError::Unknown, 0);
        }
        m_ReportBusy.store(false);
    }

    return true;
}

// m_ReportThread. Reads only p_Inputs, the files and what Init set (the SDK version).
void FreelancerRandomizer::RunBundle(const ReportInputs& p_Inputs, const std::stop_token& p_Stop) {
    const std::filesystem::path s_Mods = ModDirectory();
    const std::filesystem::path s_Folder = s_Mods.empty() ? std::filesystem::path() : s_Mods / "bug-reports";
    const char s_Drive = DriveOf(s_Folder);
    const auto s_Fail = [&](fr::ReportError p_Error, std::string_view p_Why) {
        LogError("bug report: failed: {}", p_Why);
        std::lock_guard s_Lock(m_ReportMutex);
        fr::FailBundle(m_Bundle, p_Error, s_Drive);
    };

    if (s_Mods.empty()) {
        s_Fail(fr::ReportError::FolderCreate, "the mod's folder can't be found");
        return;
    }

    fr::ReportContext s_Context;
    s_Context.modVersion = FR_VERSION;
    s_Context.sdkVersion = m_SdkVersion ? fr::VersionText(*m_SdkVersion) : std::string("unknown");
    s_Context.platform = PlatformText();
    s_Context.map = fr::WhereText(p_Inputs.scene, p_Inputs.freelancerMission);
    s_Context.freelancerMission = p_Inputs.freelancerMission;
    s_Context.localTime = p_Inputs.now.time;
    s_Context.utcOffsetMinutes = p_Inputs.now.utcOffsetMinutes;
    s_Context.settings = p_Inputs.settings;

    if (const std::filesystem::path s_Game = GameDirectory(); !s_Game.empty())
        s_Context.otherMods = fr::EnabledMods(ReadSharedFile(s_Game / "mods.ini").bytes);

    std::vector<std::pair<std::string, std::string>> s_Entries;
    std::string s_FormUrl;
    {
        // A fresh read, held only until the entries are made: the raw text is gone before the zip is written.
        ReportLogText s_Logs;
        ReadReportLogs(s_Logs);

        if (!s_Logs.currentRead) {
            s_Fail(fr::ReportError::LogRead, "this launch's log can't be read");
            return;
        }

        const fr::ParsedLogs s_Parsed = ParseReportLogs(s_Logs.current, s_Logs.previous);
        {
            // The tab's choices follow this read too.
            auto s_Summary = std::make_shared<const fr::ReportLogSummary>(fr::Summarize(s_Parsed));
            std::lock_guard s_Lock(m_ReportMutex);
            m_ReportSummary = std::move(s_Summary);
        }

        // Every entry is redacted as it is made.
        s_Entries = fr::ZipEntries(s_Context, p_Inputs.description, p_Inputs.range, s_Parsed, p_Inputs.now.time,
                                   p_Inputs.usernameLeaf);
        const std::string s_Span = fr::Span(p_Inputs.range, s_Parsed, p_Inputs.now.time);
        s_FormUrl = fr::GitHubFormUrl(fr::FormFieldsFor(s_Context, p_Inputs.description, p_Inputs.range, s_Span));
    }

    const auto s_Progress = [this](size_t p_Done, size_t p_Total) {
        std::lock_guard s_Lock(m_ReportMutex);

        if (fr::Busy(m_Bundle)) {
            m_Bundle.done = p_Done;
            m_Bundle.total = p_Total;
        }
    };
    s_Progress(0, s_Entries.size());

    for (int s_Try = 0; s_Try < kNameTries; ++s_Try) {
        const std::optional<std::string> s_Name = fr::BundleFileName(p_Inputs.now.time, [&](const std::string& p_Name) {
            std::error_code s_Error;
            return std::filesystem::exists(s_Folder / PathOfUtf8(p_Name), s_Error);
        });

        if (!s_Name) {
            s_Fail(fr::ReportError::Rename, "every file name for this time is taken");
            return;
        }

        const std::filesystem::path s_Path = s_Folder / PathOfUtf8(*s_Name);
        const std::optional<fr::ZipError> s_Error = fr::WriteZipAtomic(s_Path, s_Entries, s_Progress, p_Stop);

        if (!s_Error) {
            std::error_code s_SizeError;
            const uintmax_t s_Size = std::filesystem::file_size(s_Path, s_SizeError);
            Log("bug report: created {} ({})", *s_Name, s_SizeError ? std::string("size unknown") : SizeText(s_Size));
            std::lock_guard s_Lock(m_ReportMutex);
            m_ReportFormUrl = std::move(s_FormUrl);
            fr::FinishBundle(m_Bundle, Utf8(s_Path));
            return;
        }

        // Taken since the check: the next name.
        if (*s_Error == fr::ZipError::NameTaken)
            continue;

        // The mod is unloading: nothing to show.
        if (*s_Error == fr::ZipError::Stopped) {
            std::lock_guard s_Lock(m_ReportMutex);
            fr::FailBundle(m_Bundle, fr::ReportError::Unknown, s_Drive);
            return;
        }

        s_Fail(ReportErrorOf(*s_Error), ZipErrorText(*s_Error));
        return;
    }

    s_Fail(ReportErrorOf(fr::ZipError::NameTaken), ZipErrorText(fr::ZipError::NameTaken));
}

bool FreelancerRandomizer::StartReportScan() {
    if (m_ReportBusy.load() || m_ReportScanBusy.exchange(true))
        return false;

    try {
        m_ReportScanThread = std::jthread([this] {
            Contained("bug report", "reading the logs", [&] {
                std::shared_ptr<const fr::ReportLogSummary> s_Summary;
                {
                    // Only the summary is kept: the text and its parse go when this block ends.
                    ReportLogText s_Logs;
                    ReadReportLogs(s_Logs);
                    s_Summary = std::make_shared<const fr::ReportLogSummary>(
                        fr::Summarize(ParseReportLogs(s_Logs.current, s_Logs.previous)));
                }
                std::lock_guard s_Lock(m_ReportMutex);
                m_ReportSummary = std::move(s_Summary);
            });
            m_ReportScanBusy.store(false);
        });
    }
    catch (const std::exception& e) {
        LogError("bug report: reading the logs couldn't start: {}", e.what());
        m_ReportScanBusy.store(false);
        return false;
    }

    return true;
}

void FreelancerRandomizer::StopBugReport() {
    m_ReportThread.request_stop();
    m_ReportScanThread.request_stop();

    if (m_ReportThread.joinable())
        m_ReportThread.join();

    if (m_ReportScanThread.joinable())
        m_ReportScanThread.join();
}

void FreelancerRandomizer::OpenReportFolder(const std::string& p_Path) {
    // Explorer opens the folder with the zip selected; the path is quoted for its spaces.
    const std::wstring s_Arguments = L"/select,\"" + PathOfUtf8(p_Path).wstring() + L"\"";
    const auto s_Code = reinterpret_cast<INT_PTR>(
        ShellExecuteW(nullptr, L"open", L"explorer.exe", s_Arguments.c_str(), nullptr, SW_SHOWNORMAL));

    if (s_Code <= 32)
        LogError("bug report: couldn't open the folder of {} (error {})", p_Path, s_Code);
}
