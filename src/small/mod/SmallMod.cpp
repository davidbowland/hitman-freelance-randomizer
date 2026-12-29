#include "SmallMod.h"

#include "Edition.h"
#include "EditionPeers.h"
#include "FreelancerMod.h"
#include "GuardConfig.h"
#include "ModLog.h"
#include "OverlayCallout.h"
#include "OverlayStyle.h"
#include "PlaceSettings.h"
#include "SceneOf.h"

#include <IconsMaterialDesign.h>

#include <cstdint>
#include <random>
#include <string>
#include <utility>

namespace {

const char* VerdictText(fr::PlaceVerdict p_Verdict) {
    switch (p_Verdict) {
        case fr::PlaceVerdict::Run: return "runs";
        case fr::PlaceVerdict::NotAPlace: break;
        case fr::PlaceVerdict::SwitchedOff: return "switched off under Where it works";
        case fr::PlaceVerdict::RandomizerHandles: return "Freelancer Randomizer handles Freelancer";
    }

    return "not a mission type this mod runs in";
}

// Never 0, which means no seed.
int32_t DrawSeed() {
    std::random_device s_Device;
    int32_t s_Seed = 0;

    while (s_Seed == 0)
        s_Seed = static_cast<int32_t>(s_Device());

    return s_Seed;
}

} // namespace

SmallMod::SmallMod(FreelancerMod& p_Core, const fr::InvestigationConfig& p_Start, std::string_view p_InputPinFor)
    : m_Core(p_Core), m_Start(p_Start), m_InputPinFor(p_InputPinFor) {
    m_Lists.stage = {
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
            if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded)
                Contained("places", "entering the scene", [&] { EnterScene(); });
            else if (p_Stage == ESceneLoadingStage::eLoading_SceneStarted && p_Context)
                Contained("places", "the scene start", [&] { SceneStarted(p_Context); });
        }),
        // After the verdict and the seed it needs.
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
            m_Investigations.OnLoadingStage(p_Stage, p_Context, Runs(), m_Seed);
        }),
    };
    m_Lists.clear = {&m_Investigations};
    m_Lists.frame = {m_Steps.OnFrame([this](double p_Dt) {
        if (Runs())
            m_Investigations.OnFrame(p_Dt);
    })};
    // Only watched: it blocks no pin.
    m_Lists.outputPins = {&m_Investigations};
    m_Lists.inputPins = {&m_Investigations};
    m_Lists.events = {&m_Investigations};
}

void SmallMod::OnEngineInitialized() {
    Contained("places", "the check for Freelancer Randomizer", [&] { CheckRandomizer(); });
}

void SmallMod::CheckRandomizer() {
    const PeerModule s_Peer = FindPeer(fr::Edition::Randomizer);
    m_RandomizerActive.store(fr::PeerRandomizerActive(s_Peer.loaded, s_Peer.randomizerActive));
}

void SmallMod::LoadConfig() {
    m_Places = LoadPlaces(m_Core);

    fr::InvestigationConfig s_Investigations = m_Start;
    LoadInvestigationConfig(m_Core, s_Investigations);
    m_Investigations.Configure(s_Investigations);

    LoadOwnConfig();
    m_Core.LoadLogSwitches();
}

void SmallMod::EnsureDetours() {
    if (m_Investigations.Wanted())
        m_Core.EnsureInputPin(m_InputPinFor);
}

// Normally left at the last scene clear already.
void SmallMod::BeforeLoad() {
    LeaveScene("LoadScene");
}

void SmallMod::BeforeClear() {
    // A clear during a pending load (the engine normally clears the old scene first) keeps the load's verdict and seed,
    // and what the mod wrote for it: LoadScene left the old scene already.
    if (m_Core.LoadPending()) {
        if (Runs())
            Log("places: a scene clear during the load of {}: it still runs there", m_Core.Scene());

        return;
    }

    LeaveScene("scene clear");
}

void SmallMod::LeaveScene(const char* p_When) {
    OnPlaceLeft(p_When);
    m_Verdict = fr::PlaceVerdict::NotAPlace;
    m_Seed.reset();
}

void SmallMod::EnterScene() {
    // A throw below leaves the scene alone.
    LeaveScene("entering a scene");
    CheckRandomizer();

    const std::string& s_Scene = m_Core.Scene();
    const fr::PlaceVerdict s_Verdict =
        fr::DecidePlace(fr::MissionKindOf(m_Core.Type(), s_Scene), m_Places, m_RandomizerActive.load());
    // Always written, with the game's own type name: a mission type that never runs is told from a missing one here.
    Log("places: {} (type \"{}\"): {}", s_Scene, m_Core.Type(), VerdictText(s_Verdict));

    if (s_Verdict != fr::PlaceVerdict::Run)
        return;

    m_Seed = fr::SeedResolution {fr::SeedSource::Drawn, DrawSeed()};
    m_Verdict = s_Verdict;
    OnPlaceEntered();
}

void SmallMod::SceneStarted(ZEntitySceneContext* p_Context) {
    std::string s_Scene = SceneOf(p_Context);
    std::string s_Type(p_Context->m_SceneInitParameters.m_Type.ToStringView());

    // Another scene or mission type than the one recorded (an elusive target shares its map with a campaign mission):
    // a load that bypassed LoadScene. Judged again.
    if (!s_Scene.empty() && (s_Scene != m_Core.Scene() || s_Type != m_Core.Type())) {
        m_Core.SetScene(std::move(s_Scene), std::move(s_Type));
        m_Core.UpdateSnapshot([&](FreelancerMod::OverlaySnapshot& p_Snapshot) {
            p_Snapshot.scene = m_Core.Scene();
            p_Snapshot.type = m_Core.Type();
            p_Snapshot.isMission = m_Core.IsMission();
        });
        EnterScene();
    }

    if (Runs())
        OnPlaceStarted(p_Context);
}

void SmallMod::DrawSettingsNotes() {
    const fr::PlaceNotice s_Notice =
        fr::PlaceNoticeFor(m_Core.Config().enabled, MenuPlaces(m_Core), m_RandomizerActive.load());

    if (s_Notice == fr::PlaceNotice::None)
        return;

    const char* const s_Icon =
        s_Notice == fr::PlaceNotice::PausedFreelancerOnly ? ICON_MD_PAUSE_CIRCLE_OUTLINE : ICON_MD_WARNING;
    ImGui::PushID("fr-places");
    Callout(kNotableColor,
            [&](float p_Width) { CalloutHeading(kNotableColor, s_Icon, fr::PlaceNoticeText(s_Notice), p_Width); });
    ImGui::PopID();
    ImGui::Spacing();
}

std::optional<std::string_view> SmallMod::RowLock(const fr::SettingInfo& p_Info) const {
    if (p_Info.key != "where_freelancer" || !m_RandomizerActive.load())
        return std::nullopt;

    return "Freelancer Randomizer is on, so its own setting decides this in Freelancer.";
}
