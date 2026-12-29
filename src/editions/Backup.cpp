// The Backup Investigations DLL's edition (a guard taken down after radioing in a noise may bring another): the one
// per-edition source file it builds. The feature is the investigation engine's (src/guards), which the Randomizer
// shares, run by SmallMod; the mod adds its notice (src/backup).

#include "BackupNoticeShow.h"
#include "BackupSettings.h"
#include "Edition.h"
#include "SmallMod.h"

#include <IconsMaterialDesign.h>

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Backup;
}

const fr::ModSettings& fr::BuiltSettings() {
    return fr::BackupSettings();
}

namespace {

fr::InvestigationConfig BackupOnly() {
    fr::InvestigationConfig s_Config;
    s_Config.backupGuard = true;
    s_Config.footstepsInvestigate = false;
    return s_Config;
}

class BackupMod final : public SmallMod {
public:
    explicit BackupMod(FreelancerMod& p_Core) : SmallMod(p_Core, BackupOnly(), "backup investigations") {}

    const char* Icon() const override { return ICON_MD_GROUP_ADD; }
    // The backup notice is no session card: the update card doesn't wait for it.
    void DrawNotices() override { m_Notice.Draw(m_Investigations); }

private:
    BackupNoticeShow m_Notice; // render thread
};

} // namespace

std::unique_ptr<Mod> MakeMod(FreelancerMod& p_Core) {
    return std::make_unique<BackupMod>(p_Core);
}
