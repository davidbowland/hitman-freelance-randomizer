#include "PausingMod.h"

#include "Edition.h"
#include "FreelancerMod.h"
#include "ModLog.h"
#include "OverlayCallout.h"
#include "OverlayStyle.h"
#include "PathText.h"
#include "WrappedText.h"

#include <IconsMaterialDesign.h>

#include <string>
#include <string_view>
#include <utility>

namespace {

std::string_view BuiltName() {
    return fr::EditionOf(fr::BuiltEdition()).displayName;
}

} // namespace

PausingMod::PausingMod(FreelancerMod& p_Core, const char* p_LogName) : m_Core(p_Core), m_LogName(p_LogName) {}

ActiveState PausingMod::CheckActive(fr::PeerCheck p_Check, ActiveState p_Now) {
    if (p_Check == fr::PeerCheck::EngineInitializedAgain)
        Log("{}: OnEngineInitialized: a scene load came first and already checked for Freelancer Randomizer; checking "
            "again as a later scene load does",
            m_LogName);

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

void PausingMod::OnActiveChecked(fr::PeerCheck p_Check, ActiveState p_Now) {
    const std::string_view s_Name = BuiltName();
    const std::string s_Path = fr::LogPathText(m_Peer.path);
    std::string s_Found = "not loaded";

    if (m_Peer.loaded && !m_Peer.randomizerActive)
        s_Found = fmt::format("loaded ({}), a release from before Freelancer Essentials", s_Path);
    else if (m_Peer.loaded)
        s_Found = fmt::format("loaded ({}), {}", s_Path, *m_Peer.randomizerActive ? "active" : "off this session");

    if (p_Check == fr::PeerCheck::EngineInitialized) {
        Log("{}: OnEngineInitialized: Freelancer Randomizer {}; {} {}", m_LogName, s_Found, s_Name,
            p_Now.paused ? "is paused" : (p_Now.active ? "runs" : "is off"));
        return;
    }

    switch (m_Plan.action) {
        case fr::PeerAction::Pause:
            Log("{}: paused (LoadScene: Freelancer Randomizer {}): every {} change is put back, and it changes nothing "
                "until Freelancer Randomizer is gone",
                m_LogName, s_Found, s_Name);
            break;
        case fr::PeerAction::Resume:
            Log("{}: running again (LoadScene: Freelancer Randomizer {}): {} acts from this scene load on", m_LogName,
                s_Found, s_Name);
            break;
        case fr::PeerAction::Start:
            Log("{}: runs (LoadScene: Freelancer Randomizer {}): {} acts from this scene load on", m_LogName, s_Found,
                s_Name);
            break;
        case fr::PeerAction::None: break;
    }

    if (p_Now.paused && p_Check == fr::PeerCheck::FirstLoadScene)
        Log("{}: Freelancer Randomizer is loaded and active; {} is paused and changes nothing (Freelancer Randomizer "
            "has all of its features)",
            m_LogName, s_Name);
}

void PausingMod::OnActiveCheckFailed(const char* p_What, ActiveState p_Now) {
    // The state stays as the last check left it (before any check: the mod doesn't run).
    LogError("{}: the check for Freelancer Randomizer failed: {}; {} {}", m_LogName, p_What, BuiltName(),
             !m_Checked     ? "doesn't run until a check succeeds"
             : p_Now.paused ? "is paused"
             : p_Now.active ? "runs"
                            : "is off");
}

void PausingMod::DrawPausedNote() {
    ImGui::PushID("fr-paused");
    Callout(kNotableColor, [&](float p_Width) {
        const fr::PausedCalloutCopy s_Copy = PausedCallout(m_PeerOutdated.load());
        CalloutHeading(kNotableColor, ICON_MD_PAUSE_CIRCLE_OUTLINE, s_Copy.title, p_Width);
        WrappedText(s_Copy.body, p_Width);
        ImGui::Spacing();
        WrappedText(s_Copy.uninstall, p_Width);
    });
    ImGui::PopID();
}
