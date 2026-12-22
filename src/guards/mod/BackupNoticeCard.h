#pragma once

// backup_guard_notice's card: "Backup has been called" (the backup set off), then "Backup is on the way" (a guard
// answered it; "Someone is coming to investigate" for a civilian) for a few seconds each, menu open or not. A newer
// notice replaces the one on screen and restarts its time. Drawn as a title-only notice card (DrawNoticeCard: a
// warning triangle and the text in amber), on the right of the screen, where the updater's card goes.

#include <cstdint>
#include <string_view>

class InvestigationFeatures;

class BackupNoticeCard {
public:
    // Render thread, every frame: the latest notice of p_Investigations, which counts them on the game thread.
    void Draw(const InvestigationFeatures& p_Investigations);

private:
    uint32_t m_Seen = 0;     // the last notice shown (InvestigationFeatures::NoticeSerial)
    double m_Until = 0.0;    // ImGui time the notice goes away
    std::string_view m_Text; // its text (a static string of fr::BackupNoticeText)
};
