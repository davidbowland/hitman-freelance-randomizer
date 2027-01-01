// The Freelancer Essentials DLL's edition: the one per-edition source file it builds. It sees only the shared folders
// and src/qol, so it names nothing from src/randomizer.
//
// The mod is the quality-of-life features alone (QolFeatures.h). Beside an active Freelancer Randomizer, which has them
// all, it is paused: it puts back what it changed and changes nothing.

#include "Edition.h"
#include "EssentialsPause.h"
#include "FreelancerMod.h"
#include "ModLog.h"
#include "PausingMod.h"
#include "QolFeatures.h"
#include "QolSettings.h"

#include <IconsMaterialDesign.h>

#include <memory>

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Essentials;
}

const fr::ModSettings& fr::BuiltSettings() {
    return fr::EssentialsSettings();
}

namespace {

constexpr PausingLogWords kLogWords {.prefix = "essentials",
                                     .onPause = "every Freelancer Essentials change is put back",
                                     .why = "Freelancer Randomizer has all of its features"};

class EssentialsMod final : public PausingMod {
public:
    explicit EssentialsMod(FreelancerMod& p_Core);

    const FeatureLists& Lists() const override { return m_Lists; }

    void MarkStoredStateStale() override { m_Qol.m_Ownership.MarkFileCaseStale(); }
    void LoadConfig() override;
    void Wire() override;
    void EnsureDetours() override;

    // Puts back everything patched (the holsters, the long melee briefcases, the legal sniper rifles, the supplier
    // zone, the coin route, the fishing weights), stops holding the gear slots and watching for the showdown, and
    // forgets the scene.
    void OnPaused() override;
    void OnActiveChecked(fr::PeerCheck p_Check, ActiveState p_Now) override;

    const char* Icon() const override { return ICON_MD_BUILD; }

private:
    void ForgetScene() override;
    fr::PausedCalloutCopy PausedCallout(bool p_OlderRandomizer) const override {
        return fr::EssentialsPausedCalloutText(p_OlderRandomizer);
    }

    QolFeatures m_Qol;
    FeatureLists m_Lists; // filled by the constructor
};

EssentialsMod::EssentialsMod(FreelancerMod& p_Core) : PausingMod(p_Core, kLogWords), m_Qol(p_Core) {
    // The item ownership first: the free items' censuses and the judge read what it set up.
    m_Lists.load = {
        &m_Qol.m_Ownership, &m_Qol.m_GearReturn, m_Qol.m_HolstersOnLoad, &m_Qol.m_FreeItems, m_Qol.m_PickupJudgeOnLoad,
    };
    m_Lists.restart = m_Lists.load;
    m_Lists.stage = {
        m_Qol.m_LegalSniperStage, m_Qol.m_MeleeBriefcaseStage,
        &m_Qol.m_SickSpots,       m_Qol.m_ToiletSwitchFix,
        &m_Qol.m_SupplierSites,   &m_Qol.m_Ownership,
        &m_Qol.m_GearReturn,      &m_Qol.m_FreeItems,
        &m_Qol.m_GearSlots,       &m_Qol.m_Coin,
        &m_Qol.m_CrateCoin,       &m_Qol.m_Fishing,
        &m_Qol.m_ShowdownSelect,  &m_Qol.m_Meeting,
        &m_Qol.m_DeathPenalty,    &m_Qol.m_SuspectMarks,
    };
    m_Lists.clear = {
        &m_Qol.m_SickSpots,    &m_Qol.m_LegalSniper,    &m_Qol.m_MeleeBriefcase, &m_Qol.m_SupplierSites,
        &m_Qol.m_Ownership,    &m_Qol.m_GearReturn,     &m_Qol.m_FreeItems,      &m_Qol.m_PickupNotice,
        &m_Qol.m_BackAttach,   &m_Qol.m_NpcLabels,      &m_Qol.m_GearSlots,      &m_Qol.m_Coin,
        &m_Qol.m_Fishing,      &m_Qol.m_ShowdownSelect, &m_Qol.m_Meeting,        &m_Qol.m_DeathPenalty,
        &m_Qol.m_SuspectMarks,
    };
    m_Lists.frame = {
        &m_Qol.m_LegalSniper, &m_Qol.m_MeleeBriefcase, &m_Qol.m_SupplierSites, &m_Qol.m_FreeItems,
        &m_Qol.m_Ownership,   &m_Qol.m_GearReturn,     m_Qol.m_GearSlotsFrame, &m_Qol.m_Coin,
        &m_Qol.m_Fishing,     m_Qol.m_ShowdownFrame,   &m_Qol.m_Meeting,       &m_Qol.m_PickupNotice,
        &m_Qol.m_BackAttach,  &m_Qol.m_NpcLabels,      &m_Qol.m_SuspectMarks,
    };
    // The Arrange Meeting fix and the back attach points first: they see a signal even when a later one blocks it.
    m_Lists.outputPins = {
        &m_Qol.m_Meeting,      &m_Qol.m_BackAttach,
        &m_Qol.m_Coin,         // may block
        &m_Qol.m_DeathPenalty, // may block
        &m_Qol.m_Fishing,      &m_Qol.m_Ownership,  m_Qol.m_HandoutPins, &m_Qol.m_SickSpots, &m_Qol.m_SuspectMarks,
    };
    m_Lists.inputPins = {
        &m_Qol.m_Meeting,
        &m_Qol.m_FreeItems, // may block
        &m_Qol.m_Fishing,
    };
    // The item ownership before the gear return and the free items: the CpdSet is merged and the item ledger has the
    // item event when they read them.
    m_Lists.events = {
        &m_Qol.m_SupplierSites, &m_Qol.m_Ownership, &m_Qol.m_GearReturn, &m_Qol.m_Meeting, &m_Qol.m_FreeItems,
    };
    m_Lists.draw = {&m_Qol.m_NpcLabels, &m_Qol.m_SuspectMarks, &m_Qol.m_PickupNotice};
    m_Lists.restore = {
        m_Qol.m_HolstersRestore, &m_Qol.m_LegalSniper, &m_Qol.m_MeleeBriefcase, &m_Qol.m_SupplierSites,
        &m_Qol.m_GearSlots,      &m_Qol.m_Coin,        &m_Qol.m_Fishing,        &m_Qol.m_ShowdownSelect,
    };
}

void EssentialsMod::LoadConfig() {
    m_Qol.LoadConfig();

    const fr::QolConfig& c = m_Qol.m_Config;
    Log("config: concealable_mace {}, supplier_small_zone {}, pickup_notice {}, npc_item_labels {} (keys {}, "
        "range {} m, every item {}), suspect_look_marks {}, arrange_meeting_fix {}",
        c.concealableMace, c.supplierSmallZone, c.pickupNotice, c.npcItemLabels, c.npcItemLabelsKeys,
        c.npcItemLabelsRange, c.probeNpcItemLabelsAll, c.suspectLookMarks, c.arrangeMeetingFix);

    m_Core.LoadLogSwitches();
}

void EssentialsMod::Wire() {
    m_Qol.m_Ownership.LoadState();
    m_Qol.Wire();
}

void EssentialsMod::EnsureDetours() {
    if (m_Qol.WantsInputPin())
        m_Core.EnsureInputPin("fishing_script / log_prestige_cards / arrange_meeting_fix / grant_*");
}

void EssentialsMod::OnPaused() {
    constexpr const char* kWhy = "LoadScene: Freelancer Randomizer is active";
    m_Qol.RestoreHolsters(kWhy);
    m_Qol.m_MeleeBriefcase.Restore(kWhy);
    m_Qol.m_LegalSniper.Restore(kWhy);
    m_Qol.m_SupplierSites.RestoreZones(kWhy, true);
    m_Qol.m_GearSlots.Restore(kWhy);
    m_Qol.m_Coin.Restore(kWhy);
    m_Qol.m_Fishing.Restore(kWhy);
    m_Qol.m_ShowdownSelect.Restore(kWhy);
    // The paused detours skip every scene clear and load from here on: nothing is left armed.
    ForgetScene();
}

void EssentialsMod::ForgetScene() {
    // In the clear list's order; each catches everything itself.
    const SceneClear s_Clear;
    m_Qol.m_SickSpots.OnSceneClear(s_Clear);
    m_Qol.m_SupplierSites.OnSceneClear(s_Clear);
    m_Qol.m_Ownership.OnSceneClear(s_Clear);
    m_Qol.m_GearReturn.OnSceneClear(s_Clear);
    m_Qol.m_FreeItems.OnSceneClear(s_Clear);
    m_Qol.m_PickupNotice.OnSceneClear(s_Clear);
    m_Qol.m_BackAttach.OnSceneClear(s_Clear);
    m_Qol.m_NpcLabels.OnSceneClear(s_Clear);
    m_Qol.m_GearSlots.OnSceneClear(s_Clear);
    m_Qol.m_Coin.OnSceneClear(s_Clear);
    m_Qol.m_Fishing.OnSceneClear(s_Clear);
    m_Qol.m_ShowdownSelect.OnSceneClear(s_Clear);
    m_Qol.m_Meeting.OnSceneClear(s_Clear);
    m_Qol.m_DeathPenalty.OnSceneClear(s_Clear);
    m_Qol.m_SuspectMarks.OnSceneClear(s_Clear);
}

void EssentialsMod::OnActiveChecked(fr::PeerCheck p_Check, ActiveState p_Now) {
    // At every check that finds it paused: one that starts paused has nothing to put back, so no OnPaused.
    if (p_Now.paused)
        m_Qol.m_Ownership.MarkCaseStale("Freelancer Essentials is paused");

    PausingMod::OnActiveChecked(p_Check, p_Now);
}

} // namespace

std::unique_ptr<Mod> MakeMod(FreelancerMod& p_Core) {
    return std::make_unique<EssentialsMod>(p_Core);
}
