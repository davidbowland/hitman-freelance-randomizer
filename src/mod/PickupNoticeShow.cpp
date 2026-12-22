// The pickup notice's display (see PickupNoticeShow.h).

#include "PickupNoticeShow.h"

#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"

#include <imgui.h>

#include <string_view>
#include <utility>

namespace {

constexpr std::string_view kTag = "pickup notice";

// One line of ASCII text at the cursor with p_Spacing pixels between its letters (ImGui has no letter spacing): each
// character drawn on its own with the current font and size, then a Dummy of the whole line's size for the layout.
void LetterSpacedText(std::string_view p_Text, float p_Spacing, ImU32 p_Color) {
    ImDrawList* s_List = ImGui::GetWindowDrawList();
    ImFont* s_Font = ImGui::GetFont();
    const float s_Size = ImGui::GetFontSize();
    const ImVec2 s_Start = ImGui::GetCursorScreenPos();
    float s_X = s_Start.x;

    for (size_t i = 0; i < p_Text.size(); ++i) {
        const char* s_Char = p_Text.data() + i;
        s_List->AddText(s_Font, s_Size, ImVec2(s_X, s_Start.y), p_Color, s_Char, s_Char + 1);
        s_X += ImGui::CalcTextSize(s_Char, s_Char + 1).x;

        if (i + 1 < p_Text.size())
            s_X += p_Spacing;
    }

    ImGui::Dummy(ImVec2(s_X - s_Start.x, ImGui::GetTextLineHeight()));
}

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
    ++m_BannerSerial;
}

void PickupNoticeShow::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        m_Gate.NewMission();
        {
            std::lock_guard s_Lock(m_QueueMutex);
            m_Queue.clear();
        }
        SetBanner({});
    });
}

void PickupNoticeShow::Tick(double p_Seconds) noexcept {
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
                LogTo(fr::LogTopic::Loadout,
                      "pickup notice: {}: shown as \"{}\" for {:.0f} s at the screen's left edge; not again for this "
                      "item for {:.0f} s",
                      s_Pickup.what, fr::PickupNoticeLogText(s_Pickup.lines), fr::kPickupNoticeSeconds,
                      fr::kPickupNoticeCooldownSeconds);
                SetBanner(std::move(s_Pickup.lines));
            }
            else {
                LogTo(fr::LogTopic::Loadout, "pickup notice: {}: \"{}\" not shown, {} ({:.0f} s left for this item)",
                      s_Pickup.what, fr::PickupNoticeLogText(s_Pickup.lines), fr::PickupGateVerdictName(s_Verdict),
                      m_Gate.CooldownLeft(s_Pickup.id));
            }
        }
    });
}

void PickupNoticeShow::Draw() {
    const double s_Now = ImGui::GetTime();
    {
        std::lock_guard s_Lock(m_BannerMutex);

        if (m_BannerSerial != m_BannerSeen) {
            m_BannerSeen = m_BannerSerial;
            m_BannerShown = m_BannerLines;
            m_BannerUntil = m_BannerShown.Empty() ? 0.0 : s_Now + fr::kPickupNoticeSeconds;
        }
    }

    if (s_Now >= m_BannerUntil || m_BannerShown.Empty())
        return;

    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
    // The layout's pixels (PickupNotice.h) are at scale 1: the Deck and 1080p; larger screens scale them up.
    const float s_Scale = fr::PickupNoticeFontScale(s_Viewport->Size.x, s_Viewport->Size.y);
    const float s_HeadingScale = s_Scale * fr::kPickupNoticeHeadingScale;
    const float s_NameScale = s_HeadingScale * fr::kPickupNoticeNameScale;

    // The box's left edge, its middle at the screen's middle height (pivot: the left edge's middle).
    ImGui::SetNextWindowPos(ImVec2(s_Viewport->Pos.x + fr::kPickupNoticeLeftPixels * s_Scale,
                                   s_Viewport->Pos.y + s_Viewport->Size.y * fr::kPickupNoticeMiddleFraction),
                            ImGuiCond_Always, ImVec2(0.0f, 0.5f));
    ImGui::SetNextWindowBgAlpha(fr::kPickupNoticeBgAlpha);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    // The SDK dims the global alpha to 0.3 while its menu isn't focused, which is all of play.
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ImVec2(fr::kPickupNoticePadX * s_Scale, fr::kPickupNoticePadY * s_Scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, fr::kPickupNoticeLineGap * s_Scale));
    constexpr ImGuiWindowFlags s_Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                                         ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize |
                                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings |
                                         ImGuiWindowFlags_NoMove;

    if (ImGui::Begin("##fr_pickup_notice", nullptr, s_Flags)) {
        // The bar down the box's left edge, inside the box. The window clips its draw list short of the padding,
        // so the bar sets its own clip rectangle: the whole box.
        ImDrawList* s_List = ImGui::GetWindowDrawList();
        const ImVec2 s_Pos = ImGui::GetWindowPos();
        const ImVec2 s_Size = ImGui::GetWindowSize();
        s_List->PushClipRect(s_Pos, ImVec2(s_Pos.x + s_Size.x, s_Pos.y + s_Size.y), false);
        s_List->AddRectFilled(s_Pos, ImVec2(s_Pos.x + fr::kPickupNoticeBarPixels * s_Scale, s_Pos.y + s_Size.y),
                              ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, fr::kPickupNoticeBarAlpha)));
        s_List->PopClipRect();

        // The heading, small and dimmed; then the name, larger (ImGui's font has no bold).
        ImGui::SetWindowFontScale(s_HeadingScale);
        LetterSpacedText(m_BannerShown.heading, fr::kPickupNoticeHeadingSpacing * s_Scale,
                         ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, fr::kPickupNoticeHeadingAlpha)));
        ImGui::SetWindowFontScale(s_NameScale);
        ImGui::TextUnformatted(m_BannerShown.name.data(), m_BannerShown.name.data() + m_BannerShown.name.size());
    }

    ImGui::End();
    ImGui::PopStyleVar(5);
    ImGui::PopStyleColor(2);
}
