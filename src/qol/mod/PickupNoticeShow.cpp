// The pickup notice's display (see PickupNoticeShow.h).

#include "PickupNoticeShow.h"

#include "Guard.h"
#include "HudNotice.h"
#include "HudNoticeDraw.h"
#include "ModLog.h"
#include "QolLogTopics.h"

#include <IModSDK.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::string_view kTag = "pickup notice";

// In the notice's font size (HudNotice.h).
constexpr float kHeadingScale = 1.1f, kHeadingPadX = 0.5f, kHeadingPadY = 0.25f;
constexpr float kNameScale = 1.3f, kNamePad = 0.5f;
constexpr size_t kNameMaxLines = 2;

constexpr ImVec4 kTagColor(242.0f / 255.0f, 242.0f / 255.0f, 242.0f / 255.0f, 1.0f);
constexpr ImVec4 kHeadingColor(14.0f / 255.0f, 15.0f / 255.0f, 18.0f / 255.0f, 1.0f);
constexpr ImVec4 kPanelColor(14.0f / 255.0f, 15.0f / 255.0f, 18.0f / 255.0f, 0.92f);
constexpr ImVec4 kNameColor(1.0f, 1.0f, 1.0f, 1.0f);

} // namespace

void PickupNoticeShow::Post(const fr::Guid& p_Id, fr::PickupNoticeLines p_Lines, std::string p_What) {
    if (!On() || p_Lines.Empty())
        return;

    std::lock_guard s_Lock(m_QueueMutex);
    m_Queue.push_back({p_Id, std::move(p_Lines), std::move(p_What)});
}

void PickupNoticeShow::SetBanner(fr::PickupNoticeLines p_Lines) {
    std::lock_guard s_Lock(m_BannerMutex);
    m_BannerLines = std::move(p_Lines);
    m_Banner.Post();
}

void PickupNoticeShow::OnSceneClear(const SceneClear&) noexcept {
    Contained(kTag, "scene clear", [&] {
        m_Gate.NewMission();
        {
            std::lock_guard s_Lock(m_QueueMutex);
            m_Queue.clear();
        }
        SetBanner({});
    });
}

void PickupNoticeShow::OnFrame(double p_Seconds) noexcept {
    Contained(kTag, "tick", [&] {
        m_Gate.Advance(p_Seconds);
        std::deque<Pending> s_Posted;
        {
            std::lock_guard s_Lock(m_QueueMutex);
            s_Posted.swap(m_Queue);
        }

        for (Pending& s_Pickup : s_Posted) {
            const fr::PickupGateVerdict s_Verdict = m_Gate.Offer(s_Pickup.id);

            if (s_Verdict == fr::PickupGateVerdict::Show) {
                // Replaces whatever notice is on screen (no queue).
                LogTo(fr::topics::Loadout,
                      "pickup notice: {}: shown as \"{}\" for {:.0f} s above the held item; not again for this "
                      "item for {:.0f} s",
                      s_Pickup.what, fr::PickupNoticeLogText(s_Pickup.lines), fr::kPickupNoticeSeconds,
                      fr::kPickupNoticeCooldownSeconds);
                SetBanner(std::move(s_Pickup.lines));
            }
            else {
                LogTo(fr::topics::Loadout, "pickup notice: {}: \"{}\" not shown, {} ({:.0f} s left for this item)",
                      s_Pickup.what, fr::PickupNoticeLogText(s_Pickup.lines), fr::PickupGateVerdictName(s_Verdict),
                      m_Gate.CooldownLeft(s_Pickup.id));
            }
        }
    });
}

void PickupNoticeShow::Draw() {
    const double s_Now = ImGui::GetTime();
    fr::PickupNoticeLines s_Lines;
    float s_Alpha = 0.0f;
    {
        std::lock_guard s_Lock(m_BannerMutex);

        // Hidden, not just skipped, so the next notice fades in rather than replacing one nobody sees.
        if (m_BannerLines.Empty())
            m_Banner.Hide();

        if (!m_Banner.Visible(s_Now))
            return;

        s_Lines = m_BannerLines;
        s_Alpha = fr::HudNoticeAlpha(m_Banner.Elapsed(s_Now), fr::kPickupNoticeSeconds, !m_Banner.Replaced());
    }

    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
    const ImVec2 s_View = s_Viewport->Size;

    if (s_View.x <= 0.0f || s_View.y <= 0.0f)
        return;

    ImFont* s_NameFont = ImGui::GetFont();
    ImFont* s_HeadingFont = SDK()->GetImGuiBlackFont();

    if (!s_HeadingFont)
        s_HeadingFont = s_NameFont;

    const float s_Size = ImGui::GetFontSize() * fr::HudNoticeFontScale(s_View.x, s_View.y);
    const float s_HeadingSize = std::round(s_Size * kHeadingScale);
    const float s_NameSize = std::round(s_Size * kNameScale);
    const float s_TagPadX = std::round(s_Size * kHeadingPadX);
    const float s_TagPadY = std::round(s_Size * kHeadingPadY);
    const float s_NamePad = std::round(s_Size * kNamePad);

    // The name wraps to the capped width; the heading never does.
    const auto s_Measure = [&](std::string_view p_Text) { return TextWidth(s_NameFont, s_NameSize, p_Text); };
    const float s_NameRoom = std::max(fr::HudNoticeMaxWidth(s_View.x, s_View.y, s_Size) - 2.0f * s_NamePad, 1.0f);
    const std::vector<std::string> s_Name = fr::WrapCapped(s_Lines.name, s_NameRoom, kNameMaxLines, s_Measure);
    float s_NameWidth = 0.0f;

    for (const std::string& s_Line : s_Name)
        s_NameWidth = std::max(s_NameWidth, s_Measure(s_Line));

    const float s_TagWidth = std::ceil(TextWidth(s_HeadingFont, s_HeadingSize, s_Lines.heading) + 2.0f * s_TagPadX);
    const float s_TagHeight = s_HeadingSize + 2.0f * s_TagPadY;
    const float s_PanelWidth = std::ceil(s_NameWidth + 2.0f * s_NamePad);
    const float s_PanelHeight = static_cast<float>(s_Name.size()) * s_NameSize + 2.0f * s_NamePad;

    const fr::HudBox s_Box = fr::PickupNoticeBox(s_Viewport->Pos.x, s_Viewport->Pos.y, s_View.x, s_View.y,
                                                 std::max(s_TagWidth, s_PanelWidth), s_TagHeight + s_PanelHeight);
    const float s_Right = s_Box.x + s_Box.width;
    const float s_PanelTop = s_Box.y + s_TagHeight;
    ImDrawList* s_List = ImGui::GetBackgroundDrawList();

    s_List->AddRectFilled(ImVec2(s_Right - s_TagWidth, s_Box.y), ImVec2(s_Right, s_PanelTop),
                          FadedColor(kTagColor, s_Alpha));
    s_List->AddText(s_HeadingFont, s_HeadingSize, ImVec2(s_Right - s_TagWidth + s_TagPadX, s_Box.y + s_TagPadY),
                    FadedColor(kHeadingColor, s_Alpha), s_Lines.heading.data(),
                    s_Lines.heading.data() + s_Lines.heading.size());

    s_List->AddRectFilled(ImVec2(s_Right - s_PanelWidth, s_PanelTop), ImVec2(s_Right, s_PanelTop + s_PanelHeight),
                          FadedColor(kPanelColor, s_Alpha));
    float s_Y = s_PanelTop + s_NamePad;

    for (const std::string& s_Line : s_Name) {
        const float s_X = std::round(s_Right - s_NamePad - s_Measure(s_Line));
        s_List->AddText(s_NameFont, s_NameSize, ImVec2(s_X, s_Y), FadedColor(kNameColor, s_Alpha), s_Line.data(),
                        s_Line.data() + s_Line.size());
        s_Y += s_NameSize;
    }
}
