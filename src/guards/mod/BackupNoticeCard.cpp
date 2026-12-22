#include "BackupNoticeCard.h"

#include "InvestigationFeatures.h"
#include "NoticeCardDraw.h"
#include "OverlayStyle.h"

#include <IconsMaterialDesign.h>

#include <imgui.h>

void BackupNoticeCard::Draw(const InvestigationFeatures& p_Investigations) {
    const uint32_t s_Serial = p_Investigations.NoticeSerial();
    const double s_Now = ImGui::GetTime();

    if (s_Serial != m_Seen) {
        m_Seen = s_Serial;
        m_Text = p_Investigations.NoticeText();
        m_Until = s_Now + fr::kBackupNoticeSeconds;
    }

    // A clock that went back (a new ImGui context) ends the notice.
    if (m_Until - s_Now > fr::kBackupNoticeSeconds)
        m_Until = 0.0;

    if (s_Now >= m_Until || m_Text.empty())
        return;

    DrawNoticeCard(ImGui::ColorConvertFloat4ToU32(kNotableColor), ICON_MD_WARNING, m_Text);
}
