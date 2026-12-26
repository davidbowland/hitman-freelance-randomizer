// The updater's Windows side: the start-up check, the download and the install (Update.h has the rest). The
// work runs on m_UpdateThread; the overlay reads m_Update (UpdateUi.cpp).
#include <Common.h> // Windows.h with NOMINMAX, as the SDK headers need

#include "FreelancerMod.h"

#include "Edition.h"
#include "ModLog.h"
#include "PathText.h"

#include <IModSDK.h>

#include <bcrypt.h>
#include <shellapi.h>
#include <winhttp.h>

#include <array>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace {

constexpr std::string_view kReleases = "https://github.com/davidbowland/hitman-freelance-randomizer/releases";
// WinHttpSetTimeouts: name resolution, connect, send, and each receive.
constexpr int kResolveMs = 10'000;
constexpr int kConnectMs = 10'000;
constexpr int kSendMs = 15'000;
constexpr int kReceiveMs = 30'000;
// Shown when an exception ended the install part-way.
constexpr const char* kInstallBroke = "Something went wrong while updating. Nothing was changed.";

class InternetHandle {
public:
    explicit InternetHandle(HINTERNET p_Handle) : m_Handle(p_Handle) {}
    ~InternetHandle() {
        if (m_Handle)
            WinHttpCloseHandle(m_Handle);
    }
    InternetHandle(const InternetHandle&) = delete;
    InternetHandle& operator=(const InternetHandle&) = delete;

    HINTERNET get() const { return m_Handle; }
    explicit operator bool() const { return m_Handle != nullptr; }

private:
    HINTERNET m_Handle;
};

struct HttpResult {
    bool ok = false;
    std::string body;
    std::string error; // for the log
};

// "<modName>-updater", sent with every request.
const std::wstring& UserAgent() {
    static const std::wstring s_Agent = [] {
        const std::string_view s_Name = fr::EditionOf(fr::BuiltEdition()).modName;
        return std::wstring(s_Name.begin(), s_Name.end()) + L"-updater"; // the name is ASCII
    }();
    return s_Agent;
}

std::string LastErrorText(std::string_view p_Step) {
    return fmt::format("{} failed (error {})", p_Step, GetLastError());
}

// GETs an https URL (following redirects) into memory, at most p_MaxBytes. p_Received and p_Total, when given,
// follow the download for a progress bar. Gives up when p_Stop is requested.
HttpResult HttpGet(std::string_view p_Url, uint64_t p_MaxBytes, std::atomic<uint64_t>* p_Received,
                   std::atomic<uint64_t>* p_Total, const std::stop_token& p_Stop) {
    HttpResult s_Result;
    const std::wstring s_Url(p_Url.begin(), p_Url.end()); // the URLs are ASCII
    URL_COMPONENTS s_Parts {};
    s_Parts.dwStructSize = sizeof(s_Parts);
    s_Parts.dwHostNameLength = static_cast<DWORD>(-1);
    s_Parts.dwUrlPathLength = static_cast<DWORD>(-1);
    s_Parts.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!WinHttpCrackUrl(s_Url.c_str(), 0, 0, &s_Parts) || s_Parts.nScheme != INTERNET_SCHEME_HTTPS) {
        s_Result.error = "not an https URL";
        return s_Result;
    }

    const std::wstring s_Host(s_Parts.lpszHostName, s_Parts.dwHostNameLength);
    const std::wstring s_Path(s_Parts.lpszUrlPath, s_Parts.dwUrlPathLength + s_Parts.dwExtraInfoLength);

    // Windows 8.1 and later find the proxy themselves; older ones (and Wine without it) use the default.
    const wchar_t* s_Agent = UserAgent().c_str();
    HINTERNET s_Opened =
        WinHttpOpen(s_Agent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);

    if (!s_Opened)
        s_Opened =
            WinHttpOpen(s_Agent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);

    const InternetHandle s_Session(s_Opened);

    if (!s_Session) {
        s_Result.error = LastErrorText("WinHttpOpen");
        return s_Result;
    }

    WinHttpSetTimeouts(s_Session.get(), kResolveMs, kConnectMs, kSendMs, kReceiveMs);

    DWORD s_Protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
#ifdef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
    s_Protocols |= WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
#endif

    if (!WinHttpSetOption(s_Session.get(), WINHTTP_OPTION_SECURE_PROTOCOLS, &s_Protocols, sizeof(s_Protocols))) {
        s_Protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
        WinHttpSetOption(s_Session.get(), WINHTTP_OPTION_SECURE_PROTOCOLS, &s_Protocols, sizeof(s_Protocols));
    }

    const InternetHandle s_Connection(WinHttpConnect(s_Session.get(), s_Host.c_str(), s_Parts.nPort, 0));

    if (!s_Connection) {
        s_Result.error = LastErrorText("WinHttpConnect");
        return s_Result;
    }

    const InternetHandle s_Request(WinHttpOpenRequest(s_Connection.get(), L"GET", s_Path.c_str(), nullptr,
                                                      WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                      WINHTTP_FLAG_SECURE));

    if (!s_Request) {
        s_Result.error = LastErrorText("WinHttpOpenRequest");
        return s_Result;
    }

    if (!WinHttpSendRequest(s_Request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(s_Request.get(), nullptr)) {
        s_Result.error = LastErrorText("the request");
        return s_Result;
    }

    DWORD s_Status = 0;
    DWORD s_Size = sizeof(s_Status);

    if (!WinHttpQueryHeaders(s_Request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &s_Status, &s_Size, WINHTTP_NO_HEADER_INDEX)) {
        s_Result.error = LastErrorText("reading the status");
        return s_Result;
    }

    if (s_Status != 200) {
        s_Result.error = fmt::format("HTTP {}", s_Status);
        return s_Result;
    }

    DWORD s_Length = 0;
    s_Size = sizeof(s_Length);

    if (WinHttpQueryHeaders(s_Request.get(), WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &s_Length, &s_Size, WINHTTP_NO_HEADER_INDEX)) {
        if (s_Length > p_MaxBytes) {
            s_Result.error = fmt::format("{} bytes is more than the {} expected", s_Length, p_MaxBytes);
            return s_Result;
        }

        if (p_Total)
            p_Total->store(s_Length);
    }

    while (true) {
        if (p_Stop.stop_requested()) {
            s_Result.error = "stopped";
            return s_Result;
        }

        DWORD s_Available = 0;

        if (!WinHttpQueryDataAvailable(s_Request.get(), &s_Available)) {
            s_Result.error = LastErrorText("receiving");
            return s_Result;
        }

        if (s_Available == 0)
            break;

        if (s_Result.body.size() + s_Available > p_MaxBytes) {
            s_Result.error = fmt::format("more than the {} bytes expected", p_MaxBytes);
            return s_Result;
        }

        const size_t s_At = s_Result.body.size();
        s_Result.body.resize(s_At + s_Available);
        DWORD s_Read = 0;

        if (!WinHttpReadData(s_Request.get(), s_Result.body.data() + s_At, s_Available, &s_Read)) {
            s_Result.error = LastErrorText("reading");
            return s_Result;
        }

        s_Result.body.resize(s_At + s_Read);

        if (p_Received)
            p_Received->store(s_Result.body.size());
    }

    s_Result.ok = true;
    return s_Result;
}

// The SHA-256 of p_Bytes in hex, or empty when Windows can't compute it.
std::string Sha256Hex(std::string_view p_Bytes) {
    BCRYPT_ALG_HANDLE s_Algorithm = nullptr;

    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&s_Algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0)))
        return {};

    std::array<uint8_t, 32> s_Digest {};
    const NTSTATUS s_Status =
        BCryptHash(s_Algorithm, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(p_Bytes.data())),
                   static_cast<ULONG>(p_Bytes.size()), s_Digest.data(), static_cast<ULONG>(s_Digest.size()));
    BCryptCloseAlgorithmProvider(s_Algorithm, 0);

    return BCRYPT_SUCCESS(s_Status) ? fr::HexDigest(s_Digest) : std::string();
}

} // namespace

std::string FreelancerMod::ReleaseUrl(const fr::Version& p_Version) {
    return fmt::format("{}/tag/v{}", kReleases, fr::VersionText(p_Version));
}

void FreelancerMod::OpenUrl(std::string_view p_Tag, std::string_view p_What, const std::string& p_Url) {
    const std::wstring s_Url(p_Url.begin(), p_Url.end()); // the URLs are ASCII
    const auto s_Code =
        reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", s_Url.c_str(), nullptr, nullptr, SW_SHOWNORMAL));

    if (s_Code <= 32)
        LogError("{}: couldn't open {} (error {})", p_Tag, p_What, s_Code);
}

void FreelancerMod::InitUpdates(bool p_ExistingInstall, bool p_CheckForUpdates, bool p_AutoUpdate,
                                fr::UpdateChannel p_Channel) {
    m_CheckForUpdates.store(p_CheckForUpdates);
    m_AutoUpdate.store(p_AutoUpdate);
    m_UpdateChannel.store(p_Channel);
    m_Version = fr::ParseVersion(FR_VERSION).value_or(fr::Version {});
    m_SdkVersion = fr::ParseVersion(SDKVersion());
    m_CheckVersion = m_Version;

    if (HasSetting(kUpdates, kTestVersionKey)) {
        const std::string s_Test(GetSetting(kUpdates, kTestVersionKey, "").ToStringView());

        if (const std::optional<fr::Version> s_Parsed = fr::ParseVersion(s_Test)) {
            m_CheckVersion = *s_Parsed;
            Log("updates: {} is set: checking as if this were {} {}", kTestVersionKey,
                fr::EditionOf(fr::BuiltEdition()).displayName, fr::VersionText(m_CheckVersion));
        }
        else if (!s_Test.empty()) {
            LogError("updates: ignoring {} = '{}': not a version", kTestVersionKey, s_Test);
        }
    }

    if (HasSetting(kUpdates, kGoBackKey))
        m_SavedGoBack = GetSettingBool(kUpdates, kGoBackKey, false);

    // Dropped on Beta: the ini was edited since the request was saved.
    m_GoBackToStable.store(m_SavedGoBack && p_Channel == fr::UpdateChannel::Stable);

    std::optional<std::string> s_Stored;

    if (HasSetting(kUpdates, kLastVersionKey))
        s_Stored = std::string(GetSetting(kUpdates, kLastVersionKey, "").ToStringView());

    const fr::Version s_Previous = fr::PreviousVersion(s_Stored, p_ExistingInstall, m_Version);
    m_JustUpdated = s_Previous < m_Version;

    // Nothing to announce (a new install, a downgrade or an unreadable value): this version is the one seen. While
    // the mod is off no notice card can show (no scene hooks), so it is recorded now either way; the window's
    // update box still says "Updated to" this session.
    if ((!m_JustUpdated || !m_Config.enabled) && s_Stored != fr::VersionText(m_Version))
        SetSetting(kUpdates, kLastVersionKey, fr::VersionText(m_Version));

    const std::filesystem::path s_Dll = ModFile();
    const int s_Removed = s_Dll.empty() ? 0 : fr::RemoveUpdateLeftovers(s_Dll);

    Log("updates: {} {}, ZHMModSDK {}, last version seen {}, channel {}{}{}{}",
        fr::EditionOf(fr::BuiltEdition()).displayName, fr::VersionText(m_Version),
        m_SdkVersion ? fr::VersionText(*m_SdkVersion) : "unknown",
        s_Stored ? *s_Stored : (p_ExistingInstall ? "none (an older install)" : "none (a new install)"),
        fr::UpdateChannelName(p_Channel), m_GoBackToStable.load() ? "; going back to Stable" : "",
        m_JustUpdated ? "; announcing the update" : "",
        s_Removed ? fmt::format("; deleted {} file(s) left by the last update", s_Removed) : "");
}

void FreelancerMod::BeginUpdateChecks() {
    if (m_CheckForUpdates.load())
        StartUpdateWork(false);
    else
        Log("updates: not checking (check_for_updates is off)");
}

void FreelancerMod::StopUpdates() {
    m_UpdateThread.request_stop();

    if (m_UpdateThread.joinable())
        m_UpdateThread.join();
}

// Init or render thread.
bool FreelancerMod::StartUpdateWork(bool p_Install) {
    if (m_UpdateBusy.exchange(true))
        return false;

    // The thread before this one has finished (m_UpdateBusy was clear), so replacing it joins at once.
    m_UpdateThread = std::jthread([this, p_Install](std::stop_token p_Stop) {
        bool s_Install = p_Install;

        while (true) {
            // The channel the check used (the current one, should it throw before returning).
            fr::UpdateChannel s_Checked = m_UpdateChannel.load();

            Contained("updates", s_Install ? "the install" : "the check", [&] {
                if (s_Install)
                    RunUpdateInstall(p_Stop);
                else
                    s_Checked = RunUpdateCheck(p_Stop);
            });

            fr::UpdateChannel s_Now;
            bool s_AfterFailedInstall = false;
            bool s_GoBackPending = false;
            {
                std::lock_guard s_Lock(m_UpdateMutex);

                // An exception above may have left the status mid-way.
                if (m_Update.status == fr::UpdateStatus::Checking) {
                    m_Update.status = fr::UpdateStatus::CheckFailed;
                }
                else if (m_Update.status == fr::UpdateStatus::Downloading) {
                    m_Update.status = fr::UpdateStatus::InstallFailed;
                    m_Update.error = kInstallBroke;
                    m_Update.dllMissing = false;
                }

                // A channel change after the work's last look at it isn't lost: ApplyUpdateChannel stores the
                // channel and reads the status under this lock, so either it saw this worker done (busy clear) and
                // starts its own check, or this sees the new channel here and checks again:
                // - a finished check (up to date, available, needs-SDK or failed) on another channel than s_Now;
                // - a failed install (one that left the DLL in place) of another channel's release, whether the
                //   install was asked for or the check started it (auto_update, or going back);
                // - a check on Stable while a request to go back stands and check_for_updates is on: one that ended up
                //   to date may have missed a request made as it finished (Beta, then Stable picked again), and one
                //   that ended off had checks turned back on while this worker was busy.
                // An Installed or "rename the DLL back" status stays. The first two need the channel to differ from
                // the last result's, and a check's result is on the channel it returns (a failed install after it is
                // of the release it stored, with that channel). The third's re-check sees the request, and settles
                // it, installs, or ends in another status. So this ends unless the player changes a setting again.
                s_Now = m_UpdateChannel.load();
                const fr::UpdateStatus s_Status = m_Update.status;
                const bool s_Finished =
                    s_Status == fr::UpdateStatus::UpToDate || s_Status == fr::UpdateStatus::Available ||
                    s_Status == fr::UpdateStatus::NeedsSdk || s_Status == fr::UpdateStatus::CheckFailed;
                const bool s_CheckStale = !s_Install && s_Finished && s_Checked != s_Now;
                s_AfterFailedInstall = s_Status == fr::UpdateStatus::InstallFailed && !m_Update.dllMissing &&
                                       m_Update.release && m_Update.releaseChannel != s_Now;
                s_GoBackPending = !s_Install && !s_CheckStale &&
                                  (s_Status == fr::UpdateStatus::UpToDate || s_Status == fr::UpdateStatus::Off) &&
                                  s_Now == fr::UpdateChannel::Stable && m_CheckForUpdates.load() &&
                                  m_GoBackToStable.load();

                if (p_Stop.stop_requested() || (!s_CheckStale && !s_AfterFailedInstall && !s_GoBackPending)) {
                    m_UpdateBusy.store(false);
                    return;
                }
            }

            s_Install = false;

            if (s_GoBackPending) {
                Log("updates: going back to Stable is still pending after the check; checking again");
                continue;
            }

            Log("updates: the channel changed as the {} finished; checking the {} channel",
                s_AfterFailedInstall ? "failed install" : "check", fr::UpdateChannelName(s_Now));
        }
    });
    return true;
}

void FreelancerMod::SetUpdateStatus(fr::UpdateStatus p_Status, std::string p_Error, bool p_DllMissing) {
    std::lock_guard s_Lock(m_UpdateMutex);
    m_Update.status = p_Status;
    m_Update.error = std::move(p_Error);
    m_Update.dllMissing = p_DllMissing;
}

FreelancerMod::UpdateShared FreelancerMod::ReadUpdate() {
    std::lock_guard s_Lock(m_UpdateMutex);
    return m_Update;
}

void FreelancerMod::ApplyUpdateSetting(std::string_view p_Key, bool p_On) {
    const bool s_Check = p_Key == "check_for_updates";
    // Stored and read under the lock StartUpdateWork's worker decides under, so the change can't slip between them.
    fr::UpdateStatus s_Status;
    {
        std::lock_guard s_Lock(m_UpdateMutex);

        if (s_Check)
            m_CheckForUpdates.store(p_On);

        s_Status = m_Update.status;
    }

    if (s_Check) {
        if (p_On && s_Status == fr::UpdateStatus::Off && StartUpdateWork(false))
            Log("updates: check_for_updates turned on; checking now");
    }
    else if (p_Key == "auto_update") {
        m_AutoUpdate.store(p_On);

        if (p_On && m_CheckForUpdates.load() && s_Status == fr::UpdateStatus::Available && StartUpdateWork(true))
            Log("updates: auto_update turned on; installing the waiting update");
    }
}

void FreelancerMod::SaveGoBack() {
    const bool s_GoBack = m_GoBackToStable.load();

    if (s_GoBack == m_SavedGoBack)
        return;

    // First, so a write that fails isn't tried again every frame.
    m_SavedGoBack = s_GoBack;
    Contained("updates", "saving whether to go back to Stable",
              [&] { SetSettingBool(kUpdates, kGoBackKey, s_GoBack); });
}

// Render thread. A finished check (up to date, available, needs-SDK or failed) or a failed install that left the
// DLL in place is followed by a check on the new channel; a running check switches to it after its download
// (RunUpdateCheck) or as it finishes (StartUpdateWork).
void FreelancerMod::ApplyUpdateChannel(fr::UpdateChannel p_Channel, bool p_Picked) {
    // Before the channel, so a check that sees the new channel sees the request too.
    if (p_Picked || p_Channel == fr::UpdateChannel::Beta) {
        const bool s_Before = m_GoBackToStable.load();
        const bool s_After = fr::GoBackAfterChannelPick(s_Before, m_UpdateChannel.load(), p_Channel);

        // Not stored when unchanged: the updater thread may have settled the request since.
        if (s_After != s_Before)
            m_GoBackToStable.store(s_After);
    }

    // Stored and read under the lock StartUpdateWork's worker decides under, so the change can't slip between them.
    fr::UpdateStatus s_Status;
    bool s_DllMissing;
    {
        std::lock_guard s_Lock(m_UpdateMutex);
        m_UpdateChannel.store(p_Channel);
        s_Status = m_Update.status;
        s_DllMissing = m_Update.dllMissing;
    }

    if (!m_CheckForUpdates.load())
        return;

    switch (s_Status) {
        case fr::UpdateStatus::Off: return;

        case fr::UpdateStatus::Checking:
            Log("updates: update_channel changed; the running check switches to it, unless it installs an update "
                "first (then the next game start checks the new channel)");
            return;

        case fr::UpdateStatus::InstallFailed:
            // Its "rename the DLL back" instructions stay until the next game start.
            if (s_DllMissing)
                break;

            [[fallthrough]];

        case fr::UpdateStatus::UpToDate:
        case fr::UpdateStatus::Available:
        case fr::UpdateStatus::NeedsSdk:
        case fr::UpdateStatus::CheckFailed:
            if (StartUpdateWork(false)) {
                Log("updates: update_channel changed; checking again");
                return;
            }

            // A worker is still finishing: StartUpdateWork's worker checks again on the new channel, unless what
            // it's running installs an update.
            Log("updates: update_channel changed while the updater is busy; it checks the new channel when the "
                "running work ends, unless that work installs an update (then the next game start does)");
            return;

        case fr::UpdateStatus::Downloading:
            // StartUpdateWork's worker checks the new channel if the install fails.
            Log("updates: update_channel changed during the download; the new channel is checked if the install "
                "fails, or at the next game start if it succeeds");
            return;

        case fr::UpdateStatus::Installed: break;
    }

    // The restart prompt or the "rename the DLL back" error stays.
    Log("updates: update_channel changed; the next game start checks the new channel");
}

fr::UpdateChannel FreelancerMod::RunUpdateCheck(const std::stop_token& p_Stop) {
    SetUpdateStatus(fr::UpdateStatus::Checking);

    // A channel changed during the check (after the download, or after reading the manifest) starts it over on the
    // new one, so the result always matches the dropdown. A stop request ends it through the download's "stopped"
    // failure.
    fr::UpdateChannel s_Channel = m_UpdateChannel.load();
    std::optional<fr::UpdateManifest> s_Release;
    const auto s_Changed = [&] {
        const fr::UpdateChannel s_Now = m_UpdateChannel.load();

        if (s_Now == s_Channel || p_Stop.stop_requested())
            return false;

        s_Channel = s_Now;
        Log("updates: the channel changed during the check; checking the {} channel", fr::UpdateChannelName(s_Now));
        return true;
    };

    while (true) {
        const std::string s_Url =
            fmt::format("{}{}", kReleases, fr::ManifestPath(s_Channel, fr::EditionOf(fr::BuiltEdition()).manifestName));
        const HttpResult s_Response = HttpGet(s_Url, fr::kMaxManifestBytes, nullptr, nullptr, p_Stop);

        if (s_Changed())
            continue;

        if (!s_Response.ok) {
            // Offline, GitHub down, a release from before the updater (no manifest: HTTP 404), or beta-channel's
            // manifest mid-replacement. The player sees nothing, unless they asked to go back to Stable
            // (fr::UpdateSection::GoBackWaiting).
            Log("updates: couldn't check for updates on the {} channel: {}", fr::UpdateChannelName(s_Channel),
                s_Response.error);
            SetUpdateStatus(fr::UpdateStatus::CheckFailed);
            return s_Channel;
        }

        std::string s_Why;
        s_Release = fr::ParseUpdateManifest(s_Response.body, &s_Why);

        // Rather than offer or install the old channel's release.
        if (s_Changed())
            continue;

        if (!s_Release) {
            LogError("updates: the {} channel's manifest is unreadable: {}", fr::UpdateChannelName(s_Channel), s_Why);
            SetUpdateStatus(fr::UpdateStatus::CheckFailed);
            return s_Channel;
        }

        break;
    }

    const std::string_view s_ChannelName = fr::UpdateChannelName(s_Channel);

    {
        std::lock_guard s_Lock(m_UpdateMutex);
        m_Update.release = s_Release;
        m_Update.releaseChannel = s_Channel;
    }

    const std::string s_Newest = fr::VersionText(s_Release->version);
    const bool s_GoBack = s_Channel == fr::UpdateChannel::Stable && m_GoBackToStable.load();
    const fr::UpdateOffer s_Offer = fr::DecideUpdate(m_CheckVersion, *s_Release, m_SdkVersion, s_GoBack);

    // Nothing older to go back to: the request is settled, and a newer release follows the ordinary update rules.
    if (s_GoBack && s_Release->version >= m_CheckVersion)
        m_GoBackToStable.store(false);

    switch (s_Offer) {
        case fr::UpdateOffer::UpToDate:
            Log("updates: up to date on the {} channel (the newest release is {})", s_ChannelName, s_Newest);
            SetUpdateStatus(fr::UpdateStatus::UpToDate);
            return s_Channel;

        case fr::UpdateOffer::NeedsSdk:
            Log("updates: {} is out on the {} channel but needs ZHMModSDK {} or newer", s_Newest, s_ChannelName,
                fr::VersionText(s_Release->minSdk));
            SetUpdateStatus(fr::UpdateStatus::NeedsSdk);
            return s_Channel;

        case fr::UpdateOffer::GoBack:
            // The request stays, so turning check_for_updates on again starts a check that goes back.
            if (!m_CheckForUpdates.load()) {
                Log("updates: not going back to {}: check_for_updates was turned off", s_Newest);
                SetUpdateStatus(fr::UpdateStatus::Off);
                return s_Channel;
            }

            // Whatever auto_update says: picking Stable asked for it.
            Log("updates: going back to {} on the {} channel; installing it", s_Newest, s_ChannelName);
            RunUpdateInstall(p_Stop);
            return s_Channel;

        case fr::UpdateOffer::Available: break;
    }

    if (!m_AutoUpdate.load() || !m_CheckForUpdates.load()) {
        Log("updates: {} is out on the {} channel", s_Newest, s_ChannelName);
        SetUpdateStatus(fr::UpdateStatus::Available);
        return s_Channel;
    }

    // Still inside this worker's m_UpdateBusy window, so nothing else can start an install meanwhile.
    Log("updates: {} is out on the {} channel; installing it (auto_update is on)", s_Newest, s_ChannelName);
    RunUpdateInstall(p_Stop);
    return s_Channel;
}

void FreelancerMod::RunUpdateInstall(const std::stop_token& p_Stop) {
    std::optional<fr::UpdateManifest> s_Release;
    fr::UpdateChannel s_ReleaseChannel;
    {
        std::lock_guard s_Lock(m_UpdateMutex);
        s_Release = m_Update.release;
        s_ReleaseChannel = m_Update.releaseChannel;
    }

    if (!s_Release)
        return;

    const std::string s_Version = fr::VersionText(s_Release->version);
    const fr::EditionInfo& s_Edition = fr::EditionOf(fr::BuiltEdition());
    const auto s_Fail = [&](std::string p_Log, std::string p_Shown, bool p_DllMissing = false) {
        SetUpdateStatus(fr::UpdateStatus::InstallFailed, std::move(p_Shown), p_DllMissing);
        LogError("updates: {} not installed: {}", s_Version, p_Log);
    };

    m_UpdateReceived.store(0);
    m_UpdateTotal.store(s_Release->size);
    SetUpdateStatus(fr::UpdateStatus::Downloading);

    const std::string s_Url = fmt::format("{}/download/v{}/{}.dll", kReleases, s_Version, s_Edition.modName);
    const HttpResult s_Response = HttpGet(s_Url, s_Release->size, &m_UpdateReceived, &m_UpdateTotal, p_Stop);

    if (!s_Response.ok)
        return s_Fail(fmt::format("download failed: {}", s_Response.error),
                      fmt::format("Couldn't download {} {}. Check your connection and try again. Nothing was "
                                  "changed.",
                                  s_Edition.displayName, s_Version));

    const std::string s_Digest = Sha256Hex(s_Response.body);

    if (s_Response.body.size() != s_Release->size || s_Digest != s_Release->sha256)
        return s_Fail(fmt::format("the download ({} bytes, SHA-256 {}) doesn't match the manifest ({} bytes, {})",
                                  s_Response.body.size(), s_Digest.empty() ? "unavailable" : s_Digest, s_Release->size,
                                  s_Release->sha256),
                      "The download didn't match the release, so it wasn't installed. Try again. Nothing was "
                      "changed.");

    // Under Proton the module path comes back in lower case; the swap keeps the file's own spelling.
    const std::filesystem::path s_Dll = fr::OnDiskName(ModFile());
    std::error_code s_Error;

    if (s_Dll.empty() || !std::filesystem::is_regular_file(s_Dll, s_Error))
        return s_Fail(
            fmt::format("the mod's DLL wasn't found ({})", s_Dll.empty() ? "no module path" : fr::PathUtf8(s_Dll)),
            fmt::format("Couldn't find {}.dll. Nothing was changed.", s_Edition.modName));

    const fr::InstallResult s_Result = fr::InstallUpdate(
        s_Dll, std::span(reinterpret_cast<const uint8_t*>(s_Response.body.data()), s_Response.body.size()));

    if (!s_Result.ok && s_Result.dllMissing)
        return s_Fail(fmt::format("{}; and {} couldn't be renamed back", s_Result.error,
                                  fr::PathUtf8(fr::UpdateOldPath(s_Dll).filename())),
                      fmt::format("Couldn't finish the update. Before you start the game again, rename {} in the "
                                  "Retail\\mods folder to {}.",
                                  fr::PathUtf8(fr::UpdateOldPath(s_Dll).filename()), fr::PathUtf8(s_Dll.filename())),
                      true);

    if (!s_Result.ok) {
        // The reason may end in a period (a system message): one period before "Nothing was changed."
        std::string_view s_Reason = s_Result.error;

        while (!s_Reason.empty() && s_Reason.back() == '.')
            s_Reason.remove_suffix(1);

        return s_Fail(s_Result.error, fmt::format("Couldn't install the update: {}. Nothing was changed.", s_Reason));
    }

    // Before the log line: the swap is done whatever the log does.
    SetUpdateStatus(fr::UpdateStatus::Installed);

    // A beta that finishes installing after the player picked Stable leaves the request for the next game start.
    if (s_ReleaseChannel == fr::UpdateChannel::Stable)
        m_GoBackToStable.store(false);

    Log("updates: installed {} as {}; it runs from the next game start", s_Version, fr::PathUtf8(s_Dll.filename()));
}
