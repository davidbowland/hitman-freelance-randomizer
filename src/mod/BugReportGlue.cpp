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
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

namespace {

// The base name ModLog.cpp opens the log under (InitModLog).
constexpr std::string_view kLogBase = "FreelancerRandomizer";
// A log is capped at 8 MiB as it is written (ModLogCap.h); a bigger file is not one of the mod's.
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

// Up to the last complete line: the logger may be part-way through one.
std::string CompleteLines(std::string p_Text) {
    const size_t s_End = p_Text.rfind('\n');
    p_Text.resize(s_End == std::string::npos ? 0 : s_End + 1);
    return p_Text;
}

struct LogPaths {
    std::filesystem::path current;  // this launch's
    std::filesystem::path previous; // the launch before's
};

// ModLog.cpp renames the last launch's log to .prev.log; when it can't, it leaves it as .log and writes .new.log.
// A .new.log written after the .log is this launch's (an older one is left from an earlier launch).
LogPaths ChooseLogs(const std::filesystem::path& p_Folder) {
    const std::string s_Base(kLogBase);
    const std::filesystem::path s_Log = p_Folder / (s_Base + ".log");
    const std::filesystem::path s_New = p_Folder / (s_Base + ".new.log");
    std::error_code s_Error;

    if (std::filesystem::exists(s_New, s_Error)) {
        const auto s_NewTime = std::filesystem::last_write_time(s_New, s_Error);

        if (!s_Error) {
            std::error_code s_LogError;
            const auto s_LogTime = std::filesystem::last_write_time(s_Log, s_LogError);

            if (s_LogError || s_NewTime >= s_LogTime)
                return {s_New, s_Log};
        }
    }

    return {s_Log, p_Folder / (s_Base + ".prev.log")};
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
    wchar_t s_Path[MAX_PATH * 4] = {};
    const DWORD s_Length = GetModuleFileNameW(nullptr, s_Path, static_cast<DWORD>(std::size(s_Path)));

    if (s_Length == 0 || s_Length >= std::size(s_Path))
        return {};

    return std::filesystem::path(s_Path).parent_path();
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

std::shared_ptr<const FreelancerRandomizer::ReportLogText> FreelancerRandomizer::ReadReportLogs(uint64_t p_Markers) {
    // Built in place: the parse's views point into the text.
    auto s_Logs = std::make_shared<ReportLogText>();
    s_Logs->markers = p_Markers;

    if (const std::filesystem::path s_Folder = ModDirectory(); !s_Folder.empty()) {
        const LogPaths s_Paths = ChooseLogs(s_Folder);

        if (FileRead s_Current = ReadSharedFile(s_Paths.current); s_Current.ok) {
            s_Logs->current = CompleteLines(std::move(s_Current.bytes));
            s_Logs->currentRead = true;
        }

        // A finished file: kept whole. One that can't be read is left out, as if there were none.
        if (FileRead s_Previous = ReadSharedFile(s_Paths.previous); s_Previous.ok && !s_Previous.bytes.empty())
            s_Logs->previous = std::move(s_Previous.bytes);
    }

    fr::ReportLogs s_View {s_Logs->current, std::nullopt};

    if (s_Logs->previous)
        s_View.previous = *s_Logs->previous;

    s_Logs->parsed = fr::Parse(s_View);
    return s_Logs;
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

    const std::shared_ptr<const ReportLogText> s_Logs = ReadReportLogs(m_MissionMarkers.load());
    {
        // The tab's choices follow this read too.
        std::lock_guard s_Lock(m_ReportMutex);
        m_ReportLogs = s_Logs;
    }

    if (!s_Logs->currentRead) {
        s_Fail(fr::ReportError::LogRead, "this launch's log can't be read");
        return;
    }

    fr::ReportContext s_Context;
    s_Context.modVersion = FR_VERSION;
    s_Context.sdkVersion = m_SdkVersion ? fr::VersionText(*m_SdkVersion) : std::string("unknown");
    s_Context.platform = PlatformText();
    s_Context.map = p_Inputs.scene;
    s_Context.freelancerMission = p_Inputs.freelancerMission;
    s_Context.localTime = p_Inputs.now.time;
    s_Context.utcOffsetMinutes = p_Inputs.now.utcOffsetMinutes;
    s_Context.settings = p_Inputs.settings;

    if (const std::filesystem::path s_Game = GameDirectory(); !s_Game.empty())
        s_Context.otherMods = fr::EnabledMods(ReadSharedFile(s_Game / "mods.ini").bytes);

    // Every entry redacted as it is made; the raw text stays only in s_Logs, which the tab shares.
    const std::vector<std::pair<std::string, std::string>> s_Entries = fr::ZipEntries(
        s_Context, p_Inputs.description, p_Inputs.range, s_Logs->parsed, p_Inputs.now.time, p_Inputs.usernameLeaf);
    const std::string s_Span = fr::Span(p_Inputs.range, s_Logs->parsed, p_Inputs.now.time);
    std::string s_FormUrl =
        fr::GitHubFormUrl(fr::FormFieldsFor(s_Context, p_Inputs.description, p_Inputs.range, s_Span));

    const auto s_Progress = [this](size_t p_Done, size_t p_Total) {
        std::lock_guard s_Lock(m_ReportMutex);

        if (auto* s_Creating = std::get_if<fr::BundleCreating>(&m_Bundle)) {
            s_Creating->done = p_Done;
            s_Creating->total = p_Total;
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
                std::shared_ptr<const ReportLogText> s_Logs = ReadReportLogs(m_MissionMarkers.load());
                std::lock_guard s_Lock(m_ReportMutex);
                m_ReportLogs = std::move(s_Logs);
            });
            m_ReportScanBusy.store(false);
        });
    }
    catch (const std::exception& e) {
        LogError("bug report: reading the logs couldn't start: {}", e.what());
        m_ReportScanBusy.store(false);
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
