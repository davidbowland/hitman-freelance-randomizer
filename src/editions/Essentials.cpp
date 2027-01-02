// The Freelancer Essentials DLL's edition: the one per-edition source file it builds. It sees only the shared folders
// and src/qol, so it names nothing from src/randomizer.
//
// The mod is the quality-of-life features alone (QolFeatures.h). Beside an active Freelancer Randomizer, which has them
// all, it is paused: it puts back what it changed and changes nothing.

#include "Edition.h"
#include "EditionPeers.h"
#include "EssentialsPause.h"
#include "FreelancerMod.h"
#include "Mod.h"
#include "ModLog.h"
#include "OverlayCallout.h"
#include "OverlayStyle.h"
#include "PathText.h"
#include "QolFeatures.h"
#include "QolSettings.h"
#include "WrappedText.h"

#include <IconsMaterialDesign.h>

#include <atomic>
#include <memory>
#include <string>
#include <utility>

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Essentials;
}

const fr::ModSettings& fr::BuiltSettings() {
    return fr::EssentialsSettings();
}

namespace {

class EssentialsMod final : public Mod {
public:
    explicit EssentialsMod(FreelancerMod& p_Core);

    const FeatureLists& Lists() const override { return m_Lists; }

    // The features wait for the first check (the first LoadScene or OnEngineInitialized, whichever comes first).
    ActiveState StartState() const override { return {.active = false, .paused = false}; }
    void MarkStoredStateStale() override { m_Qol.m_Ownership.MarkFileCaseStale(); }
    void LoadConfig() override;
    void Wire() override;
    void EnsureDetours() override;

    // Finds the Randomizer (FindPeer) and asks fr::PlanPeerCheck what that changes.
    ActiveState CheckActive(fr::PeerCheck p_Check, ActiveState p_Now) override;
    // Puts back everything patched (the holsters, the long melee briefcases, the legal sniper rifles, the supplier
    // zone, the coin route, the fishing weights, 47's collision with NPCs, the legal keys), stops holding the gear
    // slots and watching for the showdown, and forgets the scene.
    void OnPaused() override;
    void OnActiveChecked(fr::PeerCheck p_Check, ActiveState p_Now) override;
    void OnActiveCheckFailed(const char* p_What, ActiveState p_Now) override;

    const char* Icon() const override { return ICON_MD_BUILD; }
    void DrawPausedNote() override;

private:
    // Every feature's scene clear, without the clear list's restores.
    void ForgetScene();

    FreelancerMod& m_Core;
    QolFeatures m_Qol;
    FeatureLists m_Lists; // filled by the constructor

    // Game thread: the last check that succeeded (false: none yet, and until one does the mod doesn't run).
    bool m_Checked = false;
    PeerModule m_Peer;
    fr::PeerCheckPlan m_Plan;
    // The Randomizer found is a release from before Essentials (no FrRandomizerActive export), so it doesn't copy the
    // settings yet (the paused callout says to update it). Any thread.
    std::atomic<bool> m_PeerOutdated = false;
};

EssentialsMod::EssentialsMod(FreelancerMod& p_Core) : m_Core(p_Core), m_Qol(p_Core) {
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
        &m_Qol.m_ShowdownSelect,  &m_Qol.m_MissionDetails,
        &m_Qol.m_Meeting,         &m_Qol.m_DeathPenalty,
        &m_Qol.m_SuspectMarks,    &m_Qol.m_NpcPass,
        &m_Qol.m_KeyLegal,
    };
    m_Lists.clear = {
        &m_Qol.m_SickSpots,    &m_Qol.m_LegalSniper,    &m_Qol.m_MeleeBriefcase, &m_Qol.m_SupplierSites,
        &m_Qol.m_Ownership,    &m_Qol.m_GearReturn,     &m_Qol.m_FreeItems,      &m_Qol.m_PickupNotice,
        &m_Qol.m_BackAttach,   &m_Qol.m_NpcLabels,      &m_Qol.m_GearSlots,      &m_Qol.m_Coin,
        &m_Qol.m_Fishing,      &m_Qol.m_ShowdownSelect, &m_Qol.m_Meeting,        &m_Qol.m_DeathPenalty,
        &m_Qol.m_SuspectMarks, &m_Qol.m_NpcPass,        &m_Qol.m_KeyLegal,
    };
    m_Lists.frame = {
        &m_Qol.m_LegalSniper, &m_Qol.m_MeleeBriefcase, &m_Qol.m_SupplierSites, &m_Qol.m_FreeItems,
        &m_Qol.m_Ownership,   &m_Qol.m_GearReturn,     m_Qol.m_GearSlotsFrame, &m_Qol.m_Coin,
        &m_Qol.m_Fishing,     m_Qol.m_ShowdownFrame,   &m_Qol.m_Meeting,       &m_Qol.m_PickupNotice,
        &m_Qol.m_BackAttach,  &m_Qol.m_NpcLabels,      &m_Qol.m_SuspectMarks,  &m_Qol.m_NpcPass,
        &m_Qol.m_KeyLegal,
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
    m_Lists.activations = {&m_Qol.m_KeyLegal};
    // The item ownership before the gear return and the free items: the CpdSet is merged and the item ledger has the
    // item event when they read them.
    m_Lists.events = {
        &m_Qol.m_SupplierSites, &m_Qol.m_Ownership, &m_Qol.m_GearReturn,
        &m_Qol.m_Meeting,       &m_Qol.m_FreeItems, &m_Qol.m_KeyLegal,
    };
    m_Lists.draw = {&m_Qol.m_NpcLabels, &m_Qol.m_SuspectMarks, &m_Qol.m_PickupNotice};
    m_Lists.restore = {
        m_Qol.m_HolstersRestore, &m_Qol.m_LegalSniper, &m_Qol.m_MeleeBriefcase, &m_Qol.m_SupplierSites,
        &m_Qol.m_GearSlots,      &m_Qol.m_Coin,        &m_Qol.m_Fishing,        &m_Qol.m_ShowdownSelect,
        &m_Qol.m_NpcPass,        &m_Qol.m_KeyLegal,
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

    if (m_Qol.WantsActivateEntity())
        m_Core.EnsureActivateEntity("key_legality");
}

ActiveState EssentialsMod::CheckActive(fr::PeerCheck p_Check, ActiveState p_Now) {
    if (p_Check == fr::PeerCheck::EngineInitializedAgain)
        Log("essentials: OnEngineInitialized: a scene load came first and already checked for Freelancer Randomizer; "
            "checking again as a later scene load does");

    PeerModule s_Peer = FindPeer(fr::Edition::Randomizer);
    const fr::PeerCheckPlan s_Plan =
        fr::PlanPeerCheck(p_Check, m_Core.Config().enabled, p_Now.active, p_Now.paused,
                          fr::PeerRandomizerActive(s_Peer.loaded, s_Peer.randomizerActive));

    // Running again: the scene clears the skipped detours missed, before the features act.
    if (s_Plan.action == fr::PeerAction::Resume || s_Plan.action == fr::PeerAction::Start)
        ForgetScene();

    m_PeerOutdated.store(s_Peer.loaded && !s_Peer.randomizerActive);
    m_Peer = std::move(s_Peer);
    m_Plan = s_Plan;
    m_Checked = true;
    return {.active = s_Plan.active, .paused = s_Plan.paused};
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
    m_Qol.m_NpcPass.Restore(kWhy);
    m_Qol.m_KeyLegal.Restore(kWhy);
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
    m_Qol.m_NpcPass.OnSceneClear(s_Clear);
    m_Qol.m_KeyLegal.OnSceneClear(s_Clear);
}

void EssentialsMod::OnActiveChecked(fr::PeerCheck p_Check, ActiveState p_Now) {
    // At every check that finds it paused: one that starts paused has nothing to put back, so no OnPaused.
    if (p_Now.paused)
        m_Qol.m_Ownership.MarkCaseStale("Freelancer Essentials is paused");

    const std::string s_Path = fr::LogPathText(m_Peer.path);
    std::string s_Found = "not loaded";

    if (m_Peer.loaded && !m_Peer.randomizerActive)
        s_Found = fmt::format("loaded ({}), a release from before Freelancer Essentials", s_Path);
    else if (m_Peer.loaded)
        s_Found = fmt::format("loaded ({}), {}", s_Path, *m_Peer.randomizerActive ? "active" : "off this session");

    if (p_Check == fr::PeerCheck::EngineInitialized) {
        Log("essentials: OnEngineInitialized: Freelancer Randomizer {}; Freelancer Essentials {}", s_Found,
            p_Now.paused ? "is paused" : (p_Now.active ? "runs" : "is off"));
        return;
    }

    switch (m_Plan.action) {
        case fr::PeerAction::Pause:
            Log("essentials: paused (LoadScene: Freelancer Randomizer {}): every Freelancer Essentials change "
                "is put back, and it changes nothing until Freelancer Randomizer is gone",
                s_Found);
            break;
        case fr::PeerAction::Resume:
            Log("essentials: running again (LoadScene: Freelancer Randomizer {}): Freelancer Essentials acts "
                "from this scene load on",
                s_Found);
            break;
        case fr::PeerAction::Start:
            Log("essentials: runs (LoadScene: Freelancer Randomizer {}): Freelancer Essentials acts from this "
                "scene load on",
                s_Found);
            break;
        case fr::PeerAction::None: break;
    }

    if (p_Now.paused && p_Check == fr::PeerCheck::FirstLoadScene)
        Log("essentials: Freelancer Randomizer is loaded and active; Freelancer Essentials is paused and "
            "changes nothing (Freelancer Randomizer has all of its features)");
}

void EssentialsMod::OnActiveCheckFailed(const char* p_What, ActiveState p_Now) {
    // The state stays as the last check left it (before any check: the mod doesn't run).
    LogError("essentials: the check for Freelancer Randomizer failed: {}; Freelancer Essentials {}", p_What,
             !m_Checked     ? "doesn't run until a check succeeds"
             : p_Now.paused ? "is paused"
             : p_Now.active ? "runs"
                            : "is off");
}

void EssentialsMod::DrawPausedNote() {
    ImGui::PushID("fr-paused");
    Callout(kNotableColor, [&](float p_Width) {
        const fr::PausedCalloutCopy s_Copy = fr::PausedCalloutText(m_PeerOutdated.load());
        CalloutHeading(kNotableColor, ICON_MD_PAUSE_CIRCLE_OUTLINE, s_Copy.title, p_Width);
        WrappedText(s_Copy.body, p_Width);
        ImGui::Spacing();
        WrappedText(s_Copy.uninstall, p_Width);
    });
    ImGui::PopID();
}

} // namespace

std::unique_ptr<Mod> MakeMod(FreelancerMod& p_Core) {
    return std::make_unique<EssentialsMod>(p_Core);
}
