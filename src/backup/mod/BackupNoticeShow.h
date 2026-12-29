#pragma once

// backup_guard_notice's display: "Backup has been called" (the backup set off), then "Backup is on the way" (a guard
// answered it; "Someone is coming to investigate" for a civilian) for fr::kBackupNoticeSeconds each, menu open or not.
// A newer notice replaces the one on screen and restarts its time.
//
// It looks like a radio call: a square dark panel above the minimap (bottom left; fr::BackupNoticeBox) with an amber
// icon for the notice's kind (signal waves that pulse, a shield, a running figure) and the text in white. It fades in
// and out, but one that replaces another swaps in at once. Straight onto the foreground, with nothing to click.

#include "BackupNotice.h"
#include "Investigations.h"
#include "ScreenNotice.h"

#include <cstdint>

class InvestigationFeatures;

class BackupNoticeShow {
public:
    // Render thread, every frame: the latest notice of p_Investigations, which counts them on the game thread.
    void Draw(const InvestigationFeatures& p_Investigations);

private:
    uint32_t m_Seen = 0; // the last notice posted to m_Notice (InvestigationFeatures::NoticeSerial)
    fr::BackupNotice m_Kind = fr::BackupNotice::None;
    fr::ScreenNotice m_Notice {fr::kBackupNoticeSeconds};
};
