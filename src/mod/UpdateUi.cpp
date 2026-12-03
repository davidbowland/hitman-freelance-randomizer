// The updater's drawing: the notice card on the first safehouse visit, and the update box at the top of the mod's
// window (UpdateGlue.cpp does the work).
#include "FreelancerRandomizer.h"

#include "ModLog.h"
#include "NoticeCardDraw.h"
#include "OverlayStyle.h"
#include "WrappedText.h"

#include <IconsMaterialDesign.h>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace {

constexpr ImVec4 kGoodColor(0.36f, 0.84f, 0.48f, 1.00f); // green, #5cd67a: installed, updated

// The window's update box (Callout): a colored bar on the left and a faint tint of the same color.
constexpr float kCalloutBar = 3.0f;
constexpr float kCalloutTint = 0.07f;

constexpr const char* kSdkReleases = "https://github.com/OrfeasZ/ZHMModSDK/releases";

// A box with a p_Color bar down its left edge and a faint tint of it, around what p_Draw draws. p_Draw gets the
// width its text wraps to. Drawn in two channels, not a child window, which would break TouchScroll's drag.
template <class F>
void Callout(const ImVec4& p_Color, F&& p_Draw) {
    const ImGuiStyle& s_Style = ImGui::GetStyle();
    ImDrawList* s_DrawList = ImGui::GetWindowDrawList();
    const ImVec2 s_Start = ImGui::GetCursorScreenPos();
    const float s_Width = ImGui::GetContentRegionAvail().x;
    const float s_PadX = s_Style.FramePadding.x + kCalloutBar;
    const float s_PadY = s_Style.FramePadding.y;

    // The content first (channel 1), then the box behind it (channel 0) once its height is known.
    s_DrawList->ChannelsSplit(2);
    s_DrawList->ChannelsSetCurrent(1);
    ImGui::Dummy(ImVec2(0.0f, s_PadY));
    ImGui::Indent(s_PadX);
    ImGui::BeginGroup();
    p_Draw(std::max(s_Width - 2.0f * s_PadX, 1.0f));
    ImGui::EndGroup();
    ImGui::Unindent(s_PadX);
    const float s_Bottom = ImGui::GetItemRectMax().y + s_PadY;
    ImGui::Dummy(ImVec2(0.0f, s_PadY));

    s_DrawList->ChannelsSetCurrent(0);
    const ImVec2 s_End(s_Start.x + s_Width, s_Bottom);
    ImVec4 s_Tint = p_Color;
    s_Tint.w = kCalloutTint;
    s_DrawList->AddRectFilled(s_Start, s_End, ImGui::GetColorU32(s_Tint));
    s_DrawList->AddRectFilled(s_Start, ImVec2(s_Start.x + kCalloutBar, s_End.y), ImGui::GetColorU32(p_Color));
    s_DrawList->ChannelsMerge();
}

// An icon and a heading in p_Color, wrapped to p_Width.
void CalloutHeading(const ImVec4& p_Color, const char* p_Icon, std::string_view p_Text, float p_Width) {
    ImGui::TextColored(p_Color, "%s", p_Icon);
    const float s_Used = ImGui::GetItemRectSize().x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine();
    WrappedText(p_Text, std::max(p_Width - s_Used, 1.0f), &p_Color);
}

std::string Megabytes(uint64_t p_Bytes) {
    return fmt::format("{:.1f} MB", static_cast<double>(p_Bytes) / (1024.0 * 1024.0));
}

} // namespace

// The notice for the first safehouse visit of the session, picked once the updater has settled. A check still
// running when the player leaves the safehouse waits for the next visit.
void FreelancerRandomizer::CheckUpdateNotice() {
    if (m_UpdateNoticePicked || !m_SafehousePlaying.load())
        return;

    const UpdateShared s_Update = ReadUpdate();
    const std::optional<fr::UpdateNotice> s_Notice =
        fr::PickUpdateNotice(s_Update.status, m_AutoUpdate.load(), m_JustUpdated);

    if (!s_Notice)
        return;

    m_UpdateNoticePicked = true;
    m_UpdateNoticeKind = *s_Notice;
    m_UpdateNoticeVersion = fr::VersionText(
        *s_Notice == fr::UpdateNotice::Updated || !s_Update.release ? m_Version : s_Update.release->version);

    if (*s_Notice == fr::UpdateNotice::None)
        return;

    m_UpdateNotice.Post();

    // Announced once: the next session announces nothing for this version.
    if (*s_Notice == fr::UpdateNotice::Updated)
        Contained("updates", "saving the announced version",
                  [&] { SetSetting(kUpdates, kLastVersionKey, fr::VersionText(m_Version)); });

    constexpr std::array<const char*, 5> kNames {"none", "update available", "installed, restart to use it", "updated",
                                                 "needs attention"};
    Log("updates: safehouse notice: {} ({})", kNames[static_cast<size_t>(*s_Notice)], m_UpdateNoticeVersion);
}

void FreelancerRandomizer::DrawUpdateNotice() {
    if (!m_UpdateNotice.Visible(ImGui::GetTime()))
        return;

    const ImU32 s_Amber = ImGui::ColorConvertFloat4ToU32(kNotableColor);
    const ImU32 s_Green = ImGui::ColorConvertFloat4ToU32(kGoodColor);
    const std::string& s_Version = m_UpdateNoticeVersion;

    switch (m_UpdateNoticeKind) {
        case fr::UpdateNotice::Available:
            DrawNoticeCard(s_Amber, ICON_MD_SYSTEM_UPDATE,
                           fmt::format("Freelancer Randomizer {} is available", s_Version),
                           "Press ~ and open Freelancer Randomizer to update.");
            break;
        case fr::UpdateNotice::Installed:
            DrawNoticeCard(s_Green, ICON_MD_RESTART_ALT,
                           fmt::format("Freelancer Randomizer {} has been installed", s_Version),
                           "Restart the game to start using it.");
            break;
        case fr::UpdateNotice::Updated:
            DrawNoticeCard(s_Green, ICON_MD_CHECK_CIRCLE, fmt::format("Freelancer Randomizer updated to {}", s_Version),
                           "Press ~ and open Freelancer Randomizer to see what's new.");
            break;
        case fr::UpdateNotice::Attention:
            DrawNoticeCard(s_Amber, ICON_MD_WARNING, "Freelancer Randomizer update needs your attention",
                           "Press ~ and open Freelancer Randomizer.");
            break;
        case fr::UpdateNotice::None: break;
    }
}

// The box at the top of the window, above the tabs, while there is an update to offer, under way, done or failed,
// or this is the first session on a new version. Nothing otherwise.
void FreelancerRandomizer::DrawUpdateSection() {
    const UpdateShared s_Update = ReadUpdate();
    const fr::UpdateSection s_Section = fr::PickUpdateSection(s_Update.status, m_JustUpdated);

    if (s_Section == fr::UpdateSection::Hidden)
        return;

    const std::string s_Newest = s_Update.release ? fr::VersionText(s_Update.release->version) : std::string();
    const std::string s_Current = fr::VersionText(m_Version);
    const ImVec4 s_Disabled = ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];
    const bool s_Good = s_Section == fr::UpdateSection::Installed || s_Section == fr::UpdateSection::JustUpdated;
    const ImVec4& s_Color = s_Good ? kGoodColor : kNotableColor;

    ImGui::PushID("fr-update");
    Callout(s_Color, [&](float p_Width) {
        switch (s_Section) {
            case fr::UpdateSection::Available:
                CalloutHeading(s_Color, ICON_MD_SYSTEM_UPDATE, "Update available", p_Width);
                WrappedText(fmt::format("Freelancer Randomizer {} is out. You have {}.", s_Newest,
                                        fr::VersionText(m_CheckVersion)),
                            p_Width);

                if (ImGui::Button(fmt::format(ICON_MD_DOWNLOAD " Update to {}", s_Newest).c_str()) &&
                    m_UpdateDebounce.Accept(ImGui::GetTime())) {
                    Log("updates: install {} chosen in the overlay", s_Newest);
                    StartUpdateWork(true);
                }

                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();

                if (ImGui::TextLink("What's new") && s_Update.release && m_UpdateDebounce.Accept(ImGui::GetTime()))
                    OpenUrl(ReleaseUrl(s_Update.release->version));

                WrappedText("The game keeps running. The new version starts the next time you open the game.", p_Width,
                            &s_Disabled);
                break;

            case fr::UpdateSection::Downloading: {
                const uint64_t s_Received = m_UpdateReceived.load();
                const uint64_t s_Total = std::max<uint64_t>(m_UpdateTotal.load(), 1);
                CalloutHeading(s_Color, ICON_MD_SYSTEM_UPDATE, "Updating", p_Width);
                WrappedText(fmt::format("Downloading Freelancer Randomizer {}...", s_Newest), p_Width);
                ImGui::ProgressBar(static_cast<float>(std::min(s_Received, s_Total)) / static_cast<float>(s_Total),
                                   ImVec2(p_Width, 0.0f),
                                   fmt::format("{} of {}", Megabytes(s_Received), Megabytes(s_Total)).c_str());
                break;
            }

            case fr::UpdateSection::Installed:
                CalloutHeading(s_Color, ICON_MD_CHECK_CIRCLE, "Update installed", p_Width);
                WrappedText(fmt::format("Freelancer Randomizer {} has been installed. Restart the game to start "
                                        "using it.",
                                        s_Newest),
                            p_Width);
                break;

            case fr::UpdateSection::NeedsSdk:
                CalloutHeading(s_Color, ICON_MD_WARNING, "Update ZHMModSDK first", p_Width);
                WrappedText(fmt::format("Freelancer Randomizer {} needs ZHMModSDK {} or newer. You have {}.", s_Newest,
                                        s_Update.release ? fr::VersionText(s_Update.release->minSdk) : "a newer one",
                                        m_SdkVersion ? fr::VersionText(*m_SdkVersion) : "an unknown version"),
                            p_Width);

                if (ImGui::Button(ICON_MD_OPEN_IN_NEW " ZHMModSDK releases") &&
                    m_UpdateDebounce.Accept(ImGui::GetTime()))
                    OpenUrl(kSdkReleases);

                WrappedText("github.com/OrfeasZ/ZHMModSDK/releases. After updating ZHMModSDK, restart the game and "
                            "come back here.",
                            p_Width, &s_Disabled);
                break;

            case fr::UpdateSection::Failed:
                CalloutHeading(s_Color, ICON_MD_ERROR_OUTLINE, "Update failed", p_Width);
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

                if (ImGui::TextLink(fmt::format("What's new in {}", s_Current).c_str()) &&
                    m_UpdateDebounce.Accept(ImGui::GetTime()))
                    OpenUrl(ReleaseUrl(m_Version));

                break;

            case fr::UpdateSection::Hidden: break;
        }
    });
    ImGui::PopID();
    ImGui::Separator();
}
