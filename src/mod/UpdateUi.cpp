// The updater's drawing: the session's notice card (in the safehouse, or a small mod's main menu or a mission it runs
// in), and the update box at the top of the mod's window (UpdateGlue.cpp does the work).
#include "FreelancerMod.h"

#include "Edition.h"
#include "EditionPeers.h"
#include "ModLog.h"
#include "NewSettings.h"
#include "NoticeCardDraw.h"
#include "OverlayCallout.h"
#include "OverlayStyle.h"
#include "WrappedText.h"

#include <IconsMaterialDesign.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr const char* kSdkReleases = "https://github.com/OrfeasZ/ZHMModSDK/releases";
// Under a release of the Beta channel (a beta, or a stable release when that's the newest) that is downloading, or
// installed and waiting for a restart, when the player has picked Stable.
constexpr const char* kStableNext =
    "You picked Stable. If this version is newer than the stable one, the next game start goes back, and the stable "
    "version runs from the start after that.";
// Under an older stable release in the same states, when the player has picked Beta.
constexpr const char* kBetaNext = "You picked Beta. The next game start checks for the newest beta.";

std::string Megabytes(uint64_t p_Bytes) {
    return fmt::format("{:.1f} MB", static_cast<double>(p_Bytes) / (1024.0 * 1024.0));
}

// The other editions' DLLs in this process.
std::vector<fr::Edition> LoadedPeers() {
    std::vector<fr::Edition> s_Peers;

    for (size_t i = 0; i < fr::kEditionCount; ++i) {
        const fr::Edition s_Edition = static_cast<fr::Edition>(i);

        if (s_Edition != fr::BuiltEdition() && FindPeer(s_Edition).loaded)
            s_Peers.push_back(s_Edition);
    }

    return s_Peers;
}

} // namespace

bool FreelancerMod::ReleaseIsOlder(const UpdateShared& p_Update) const {
    return p_Update.release && p_Update.release->version < m_CheckVersion;
}

// The session's notice, picked once the updater has settled in the first scene the cards show in (CardScenePlaying). A
// check still running when the player leaves that scene waits for the next one. The mod's card (the Randomizer's
// migration notice) goes first: this one is picked after it ends. A disabled Randomizer beside a loaded Freelancer
// Essentials draws none. A paused Essentials posts its card once the active Randomizer says its cards are over
// (FrRandomizerCardsDone; an older Randomizer: after the fixed delay fr::UpdateCardDelaySeconds gives). Loud Footsteps
// beside Backup Investigations posts its card once Backup Investigations' is gone (fr::UpdateCardDelaySeconds), as
// both pick theirs as the same scene starts. A small mod's card never shows in the safehouse, the other two's only
// there (fr::IsUpdateCardScene).
void FreelancerMod::CheckUpdateNotice() {
    if (m_UpdateNoticeWait) {
        // A paused Essentials asks the active Randomizer whether its cards are done (one from before that answer
        // can't say: the fixed delay counts).
        const std::optional<bool> s_PeerDone = m_Paused.load() ? PeerRandomizerCardsDone() : std::nullopt;

        if (m_UpdateNoticeWait->Due(ImGui::GetTime(), s_PeerDone, m_CardScenePlaying.load())) {
            m_UpdateNoticeWait.reset();
            m_UpdateNotice.Post();
            Log("updates: card shown, after another mod's");
        }

        return;
    }

    if (m_UpdateNoticePicked || !m_CardScenePlaying.load() || m_SuppressUpdateCard.load())
        return;

    if (m_Mod->WantsNoticeCard())
        return;

    const UpdateShared s_Update = ReadUpdate();
    const std::optional<fr::UpdateNotice> s_Notice =
        fr::PickUpdateNotice(s_Update.status, m_AutoUpdate.load() || ReleaseIsOlder(s_Update), m_JustUpdated);

    if (!s_Notice)
        return;

    m_UpdateNoticePicked = true;
    m_UpdateNoticeKind = *s_Notice;
    m_UpdateNoticeVersion = fr::VersionText(
        *s_Notice == fr::UpdateNotice::Updated || !s_Update.release ? m_Version : s_Update.release->version);

    if (*s_Notice == fr::UpdateNotice::None)
        return;

    const bool s_AnyScene = m_Mod->RunsOutsideFreelancer(); // else only the safehouse
    // Looked up only now, once a session: every start-up mod has loaded.
    const double s_Delay =
        fr::UpdateCardDelaySeconds(fr::BuiltEdition(), LoadedPeers(), kUpdateNoticeSeconds, m_Paused.load());

    if (s_Delay > 0.0)
        m_UpdateNoticeWait.emplace(ImGui::GetTime(), s_Delay);
    else {
        m_UpdateNotice.Post();
    }

    // Announced once, by the card or by the window's box alone: the next session announces nothing for this version.
    if (*s_Notice == fr::UpdateNotice::Updated)
        Contained("updates", "saving the announced version",
                  [&] { SetSetting(kUpdates, kLastVersionKey, fr::VersionText(m_Version)); });

    constexpr std::array<const char*, 5> kNames {"none", "update available", "installed, restart to use it", "updated",
                                                 "needs attention"};
    Log("updates: {}: {} ({}){}", s_AnyScene ? "notice" : "safehouse notice", kNames[static_cast<size_t>(*s_Notice)],
        m_UpdateNoticeVersion,
        s_Delay <= 0.0    ? std::string()
        : m_Paused.load() ? std::string(": card once Freelancer Randomizer's cards are gone")
                          : fmt::format(": card in {:.0f} s, after another mod's", s_Delay));
}

void FreelancerMod::UpdateCardState(fr::SessionCards& p_Cards) {
    // With no update card this session (SuppressUpdateCard), there is none to wait for.
    p_Cards.updatePicked = m_UpdateNoticePicked || m_SuppressUpdateCard.load();
    p_Cards.updateWaiting = m_UpdateNoticeWait.has_value();
    p_Cards.updateVisible = m_UpdateNotice.Visible(ImGui::GetTime());
}

void FreelancerMod::DrawUpdateNotice() {
    if (!m_UpdateNotice.Visible(ImGui::GetTime()))
        return;

    const ImU32 s_Amber = ImGui::ColorConvertFloat4ToU32(kNotableColor);
    const ImU32 s_Green = ImGui::ColorConvertFloat4ToU32(kGoodColor);
    const std::string& s_Version = m_UpdateNoticeVersion;
    const std::string_view s_Name = fr::EditionOf(fr::BuiltEdition()).displayName;

    switch (m_UpdateNoticeKind) {
        case fr::UpdateNotice::Available:
            DrawNoticeCard(s_Amber, ICON_MD_SYSTEM_UPDATE, fmt::format("{} {} is available", s_Name, s_Version),
                           fmt::format("Press ~ and open {} to update.", s_Name));
            break;
        case fr::UpdateNotice::Installed:
            DrawNoticeCard(s_Green, ICON_MD_RESTART_ALT, fmt::format("{} {} has been installed", s_Name, s_Version),
                           "Restart the game to start using it.");
            break;
        case fr::UpdateNotice::Updated: {
            // Read once: the mod may be paused in between, and the count is then 0.
            const size_t s_New = NewSettingsShown();
            DrawNoticeCard(s_Green, ICON_MD_CHECK_CIRCLE, fmt::format("{} updated to {}", s_Name, s_Version),
                           fmt::format("Press ~ and open {} to see {}.", s_Name,
                                       s_New > 0 ? fr::NewSettingsCount(s_New) : std::string("what's new")));
            break;
        }
        case fr::UpdateNotice::Attention:
            DrawNoticeCard(s_Amber, ICON_MD_WARNING, fmt::format("{} update needs your attention", s_Name),
                           fmt::format("Press ~ and open {}.", s_Name));
            break;
        case fr::UpdateNotice::None: break;
    }
}

// The box at the top of the window, above the tabs, while there is an update to offer, under way, done or failed, a
// check for going back to Stable is running or failed, or this is the first session on a new version. Nothing
// otherwise.
void FreelancerMod::DrawUpdateSection() {
    const UpdateShared s_Update = ReadUpdate();
    // Only with update checks on: GoBackWaiting's button contacts GitHub.
    const bool s_GoBackPending = m_GoBackToStable.load() && m_CheckForUpdates.load();
    const fr::UpdateSection s_Section = fr::PickUpdateSection(s_Update.status, m_JustUpdated, s_GoBackPending);

    if (s_Section == fr::UpdateSection::Hidden)
        return;

    const std::string s_Newest = s_Update.release ? fr::VersionText(s_Update.release->version) : std::string();
    const std::string s_Current = fr::VersionText(m_Version);
    const bool s_ReleaseIsOlder = ReleaseIsOlder(s_Update);
    // Another channel was picked too late to stop this install: what the next game start does. Null when there's
    // nothing to say.
    const char* s_NextStart = nullptr;

    if (s_GoBackPending && s_Update.releaseChannel == fr::UpdateChannel::Beta)
        s_NextStart = kStableNext;
    else if (s_ReleaseIsOlder && m_UpdateChannel.load() == fr::UpdateChannel::Beta && m_CheckForUpdates.load())
        s_NextStart = kBetaNext;

    const ImVec4 s_Disabled = ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];
    const bool s_Good = s_Section == fr::UpdateSection::Installed || s_Section == fr::UpdateSection::JustUpdated;
    const ImVec4& s_Color = s_Good ? kGoodColor : kNotableColor;
    const std::string_view s_Name = fr::EditionOf(fr::BuiltEdition()).displayName;

    ImGui::PushID("fr-update");
    Callout(s_Color, [&](float p_Width) {
        switch (s_Section) {
            case fr::UpdateSection::Available:
                CalloutHeading(s_Color, ICON_MD_SYSTEM_UPDATE, "Update available", p_Width);
                WrappedText(
                    fmt::format("{} {} is out. You have {}.", s_Name, s_Newest, fr::VersionText(m_CheckVersion)),
                    p_Width);

                if (ImGui::Button(fmt::format(ICON_MD_DOWNLOAD " Update to {}", s_Newest).c_str()) &&
                    m_UpdateDebounce.Accept(ImGui::GetTime())) {
                    Log("updates: install {} chosen in the overlay", s_Newest);
                    StartUpdateWork(true);
                }

                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();

                if (ImGui::TextLink("What's new") && s_Update.release && m_UpdateDebounce.Accept(ImGui::GetTime()))
                    OpenUrl("updates", fmt::format("the release notes of {}", s_Newest),
                            ReleaseUrl(s_Update.release->version));

                WrappedText("The game keeps running. The new version starts the next time you open the game.", p_Width,
                            &s_Disabled);
                break;

            case fr::UpdateSection::Downloading: {
                const uint64_t s_Received = m_UpdateReceived.load();
                const uint64_t s_Total = std::max<uint64_t>(m_UpdateTotal.load(), 1);
                CalloutHeading(s_Color, ICON_MD_SYSTEM_UPDATE, s_ReleaseIsOlder ? "Going back to Stable" : "Updating",
                               p_Width);
                WrappedText(fmt::format("Downloading {} {}...", s_Name, s_Newest), p_Width);
                ImGui::ProgressBar(static_cast<float>(std::min(s_Received, s_Total)) / static_cast<float>(s_Total),
                                   ImVec2(p_Width, 0.0f),
                                   fmt::format("{} of {}", Megabytes(s_Received), Megabytes(s_Total)).c_str());

                if (s_NextStart)
                    WrappedText(s_NextStart, p_Width);

                break;
            }

            case fr::UpdateSection::Installed:
                CalloutHeading(s_Color, ICON_MD_CHECK_CIRCLE,
                               s_ReleaseIsOlder ? "Stable version installed" : "Update installed", p_Width);
                WrappedText(
                    fmt::format("{} {} has been installed. Restart the game to start using it.", s_Name, s_Newest),
                    p_Width);

                if (s_NextStart)
                    WrappedText(s_NextStart, p_Width);

                break;

            case fr::UpdateSection::NeedsSdk:
                CalloutHeading(s_Color, ICON_MD_WARNING, "Update ZHMModSDK first", p_Width);
                WrappedText(fmt::format("{} {} needs ZHMModSDK {} or newer. You have {}.", s_Name, s_Newest,
                                        s_Update.release ? fr::VersionText(s_Update.release->minSdk) : "a newer one",
                                        m_SdkVersion ? fr::VersionText(*m_SdkVersion) : "an unknown version"),
                            p_Width);

                if (ImGui::Button(ICON_MD_OPEN_IN_NEW " ZHMModSDK releases") &&
                    m_UpdateDebounce.Accept(ImGui::GetTime()))
                    OpenUrl("updates", "the ZHMModSDK releases page", kSdkReleases);

                WrappedText("github.com/OrfeasZ/ZHMModSDK/releases. After updating ZHMModSDK, restart the game and "
                            "come back here.",
                            p_Width, &s_Disabled);
                break;

            case fr::UpdateSection::Failed:
                CalloutHeading(s_Color, ICON_MD_ERROR_OUTLINE,
                               s_ReleaseIsOlder ? "Couldn't go back to Stable" : "Update failed", p_Width);
                WrappedText(s_Update.error, p_Width);

                // Not after a failure that left the DLL renamed: the text says how to put it back.
                if (!s_Update.dllMissing && ImGui::Button(ICON_MD_REFRESH " Try again") &&
                    m_UpdateDebounce.Accept(ImGui::GetTime())) {
                    Log("updates: install {} retried in the overlay", s_Newest);
                    StartUpdateWork(true);
                }

                break;

            case fr::UpdateSection::JustUpdated:
                CalloutHeading(s_Color, ICON_MD_CHECK_CIRCLE, fmt::format("Updated to {}", s_Current), p_Width);

                if (const size_t s_New = NewSettingsShown(); s_New > 0)
                    WrappedText(fmt::format("{}: see the New tab.", fr::NewSettingsCount(s_New)), p_Width);

                if (ImGui::TextLink(fmt::format("What's new in {}", s_Current).c_str()) &&
                    m_UpdateDebounce.Accept(ImGui::GetTime()))
                    OpenUrl("updates", fmt::format("the release notes of {}", s_Current), ReleaseUrl(m_Version));

                break;

            case fr::UpdateSection::GoBackChecking:
                CalloutHeading(s_Color, ICON_MD_SYSTEM_UPDATE, "Going back to Stable", p_Width);
                WrappedText("Checking for the newest stable release...", p_Width);
                break;

            case fr::UpdateSection::GoBackWaiting:
                CalloutHeading(s_Color, ICON_MD_ERROR_OUTLINE, "Couldn't check for the stable version", p_Width);
                WrappedText(fmt::format("You still have {} {}. Check your connection and try again, or the mod tries "
                                        "again at the next game start.",
                                        s_Name, fr::VersionText(m_CheckVersion)),
                            p_Width);

                if (ImGui::Button(ICON_MD_REFRESH " Try again") && m_UpdateDebounce.Accept(ImGui::GetTime())) {
                    Log("updates: the check of the stable channel retried in the overlay");
                    StartUpdateWork(false);
                }

                break;

            case fr::UpdateSection::Hidden: break;
        }
    });
    ImGui::PopID();
    ImGui::Separator();
}
