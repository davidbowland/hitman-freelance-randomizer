#include "SmallParts.h"

#include "Edition.h"
#include "EditionPeers.h"
#include "EntityWalk.h"
#include "FreelancerMod.h"
#include "GuardConfig.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "OverlayCallout.h"
#include "OverlayStyle.h"
#include "SceneOf.h"
#include "SettingsTable.h"

#include <IconsMaterialDesign.h>

#include <algorithm>
#include <chrono>
#include <random>
#include <set>
#include <string>
#include <utility>

namespace {

bool IsFootsteps() {
    return fr::BuiltEdition() == fr::Edition::Footsteps;
}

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

SmallParts::SmallParts(FreelancerMod& p_Mod) : m_Mod(p_Mod), m_Footsteps(p_Mod.Repo()) {
    m_FootstepConfig.on = false;
}

void SmallParts::OnEngineInitialized() {
    Contained("places", "the check for Freelancer Randomizer", [&] { CheckRandomizer(); });
}

void SmallParts::CheckRandomizer() {
    const PeerModule s_Peer = FindPeer(fr::Edition::Randomizer);
    m_RandomizerActive.store(fr::PeerRandomizerActive(s_Peer.loaded, s_Peer.randomizerActive));
}

void SmallParts::LoadConfig() {
    m_Places = m_Mod.LoadPlaces();

    // The edition's own feature is on (Mod enabled is its switch) and the other's is off; the ini has neither switch.
    fr::InvestigationConfig s_Investigations;
    s_Investigations.backupGuard = !IsFootsteps();
    s_Investigations.footstepsInvestigate = IsFootsteps();
    LoadInvestigationConfig(m_Mod, s_Investigations);
    m_Investigations.Configure(s_Investigations);

    if (IsFootsteps()) {
        fr::FootstepConfig s_Footsteps = fr::DefaultFootstepConfig();
        s_Footsteps.on = true;
        s_Footsteps.vary = false;
        LoadFootstepConfig(m_Mod, s_Footsteps);
        m_FootstepConfig = s_Footsteps;
        m_CheckFootsteps = m_Mod.ReadIniOnlyDouble("check_footsteps", 0.0) != 0.0;
    }

    m_Mod.LoadLogSwitches();
}

void SmallParts::EnsureDetours() {
    if (m_Investigations.Wanted())
        m_Mod.EnsureInputPin(IsFootsteps() ? "footsteps_investigate" : "backup investigations");
}

void SmallParts::OnLoadScene(ZEntitySceneContext*, SSceneInitParameters&, LoadStep p_Step) {
    // Before any mod writes the next scene's footsteps. Normally restored at the last scene clear already.
    if (p_Step == LoadStep::Start)
        LeaveScene("LoadScene");
}

void SmallParts::OnClearScene(ZEntitySceneContext*, ClearStep p_Step) {
    if (p_Step == ClearStep::AfterFishing) {
        m_Investigations.OnSceneClear();
        return;
    }

    if (p_Step != ClearStep::Start)
        return;

    // A clear during a pending load (the engine normally clears the old scene first) keeps the load's verdict, seed
    // and footsteps, as the Randomizer keeps its own: LoadScene restored the old scene's footsteps already.
    if (m_Mod.LoadPending()) {
        if (Runs())
            Log("places: a scene clear during the load of {}: it still runs there", m_Mod.Scene());

        return;
    }

    LeaveScene("scene clear");
}

void SmallParts::LeaveScene(const char* p_When) {
    m_Footsteps.Restore(p_When);
    m_FootstepsApplied = false;
    m_Verdict = fr::PlaceVerdict::NotAPlace;
    m_Seed.reset();
}

void SmallParts::OnLoadingStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage, StageStep p_Step) {
    if (p_Step != StageStep::AfterBlock)
        return;

    if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded)
        Contained("places", "entering the scene", [&] { EnterScene(); });
    else if (p_Stage == ESceneLoadingStage::eLoading_SceneStarted && p_Context)
        Contained("places", "the scene start", [&] { SceneStarted(p_Context); });

    m_Investigations.OnLoadingStage(p_Stage, p_Context, Runs(), m_Seed);
}

void SmallParts::EnterScene() {
    // A throw below leaves the scene alone.
    LeaveScene("entering a scene");
    CheckRandomizer();

    const std::string& s_Scene = m_Mod.Scene();
    const fr::PlaceVerdict s_Verdict =
        fr::DecidePlace(fr::MissionKindOf(m_Mod.Type(), s_Scene), m_Places, m_RandomizerActive.load());
    // Always written, with the game's own type name: a mission type that never runs is told from a missing one here.
    Log("places: {} (type \"{}\"): {}", s_Scene, m_Mod.Type(), VerdictText(s_Verdict));

    if (s_Verdict != fr::PlaceVerdict::Run)
        return;

    m_Seed = fr::SeedResolution {fr::SeedSource::Drawn, DrawSeed()};
    m_Verdict = s_Verdict;
    ApplyFootsteps("eLoading_AssetsLoaded");
}

void SmallParts::SceneStarted(ZEntitySceneContext* p_Context) {
    std::string s_Scene = SceneOf(p_Context);
    std::string s_Type(p_Context->m_SceneInitParameters.m_Type.ToStringView());

    // Another scene or mission type than the one recorded (an elusive target shares its map with a campaign mission):
    // a load that bypassed LoadScene. Judged again.
    if (!s_Scene.empty() && (s_Scene != m_Mod.Scene() || s_Type != m_Mod.Type())) {
        m_Mod.SetScene(std::move(s_Scene), std::move(s_Type));
        m_Mod.UpdateSnapshot([&](FreelancerMod::OverlaySnapshot& p_Snapshot) {
            p_Snapshot.scene = m_Mod.Scene();
            p_Snapshot.type = m_Mod.Type();
            p_Snapshot.isMission = m_Mod.IsMission();
        });
        EnterScene();
    }

    if (!Runs())
        return;

    // Only when pro.repo could not be written before the entities were built: likely too late for them.
    ApplyFootsteps("scene start (fallback)");
    ReadBackFootsteps();

    if (m_CheckFootsteps)
        CheckFootsteps(p_Context);
}

void SmallParts::ApplyFootsteps(const char* p_When) {
    if (m_FootstepsApplied || !m_FootstepConfig.on || !m_Seed)
        return;

    // The configured ranges, never rolled (vary is false): no parameter needs leaving out.
    m_FootstepsApplied = m_Footsteps.Apply(m_FootstepConfig, std::set<int32_t> {}, m_Seed->seed, m_Mod.Scene(), p_When);
}

void SmallParts::ReadBackFootsteps() {
    const size_t s_Written = m_Footsteps.Writes().size();

    if (s_Written == 0 || !fr::LogTopicOn(fr::LogTopic::AiDifficulty))
        return;

    const RepoReadBack s_Now = m_Footsteps.ReadBack("scene start");
    LogTo(fr::LogTopic::AiDifficulty,
          "footsteps read-back: {} of {} pro.repo entries hold the configured distance ({} changed, {} unreadable)",
          s_Now.held, s_Written, s_Now.changed, s_Now.unreadable);
}

void SmallParts::CheckFootsteps(const ZEntitySceneContext* p_Context) {
    if (m_Footsteps.Empty() || !fr::LogTopicOn(fr::LogTopic::AiDifficulty))
        return;

    const bool s_Full = !m_FullWalkTried;

    if (!s_Full && m_ParamBricks.empty()) {
        LogTo(fr::LogTopic::AiDifficulty,
              "footsteps check: skipped: this session's one full walk found no difficulty entities");
        return;
    }

    // Before the walk: one that throws isn't tried again either.
    m_FullWalkTried = true;

    std::vector<FoundParam> s_Found;
    const size_t s_Cap = s_Full ? kWideWalkEntityCap : kWalkEntityCap;
    const auto s_Start = std::chrono::steady_clock::now();
    const WalkStats s_Stats =
        FindDifficultyParams(p_Context->m_aLoadedBricks, s_Found, s_Full ? nullptr : &m_ParamBricks, 0, s_Cap);
    const double s_Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count();
    LogTo(fr::LogTopic::AiDifficulty,
          "footsteps check: entity walk ({}): {} bricks walked, {} entities visited, {} difficulty parameters, {} "
          "faults{}, {:.1f} ms",
          s_Full ? "all loaded bricks" : "remembered bricks only", s_Stats.bricks.size(), s_Stats.visited,
          s_Found.size(), s_Stats.faults,
          s_Stats.capped ? fmt::format(", stopped at the {}-entity cap", s_Cap) : std::string(), s_Ms);

    if (s_Full) {
        for (const FoundParam& s_Param : s_Found) {
            if (std::find(m_ParamBricks.begin(), m_ParamBricks.end(), s_Param.brickRid) == m_ParamBricks.end())
                m_ParamBricks.push_back(s_Param.brickRid);
        }
    }

    const bool s_AnyFootstep = std::any_of(s_Found.begin(), s_Found.end(), [](const FoundParam& p_Param) {
        return p_Param.param && fr::FootstepGaitIndex(*p_Param.param) >= 0;
    });

    // An unfinished walk that met none doesn't show there are none.
    if (!s_AnyFootstep && (s_Stats.capped || s_Stats.faults > 0)) {
        LogTo(fr::LogTopic::AiDifficulty,
              "footsteps check: no result: the walk did not finish ({}) and met no footstep entity before it stopped",
              s_Stats.capped ? "entity cap reached" : "read faults");
        return;
    }

    m_Footsteps.CheckEntities(s_Found);
}

bool SmallParts::OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data, PinStep p_Step) {
    if (p_Step == PinStep::OutAfterFishing && m_Investigations.PinsOn())
        m_Investigations.OnPin(p_Entity, p_PinId, p_Data, false);

    return false;
}

bool SmallParts::OnInputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data, PinStep p_Step) {
    if (p_Step == PinStep::InAfterFishing && m_Investigations.PinsOn())
        m_Investigations.OnPin(p_Entity, p_PinId, p_Data, true);

    return false;
}

void SmallParts::OnEvent(uint32_t p_EventIndex, const EventText& p_Event) {
    if (m_Investigations.EventsWanted())
        m_Investigations.OnEventSent(p_EventIndex, p_Event);
}

void SmallParts::OnFrame(double p_Dt, FrameStep p_Step) {
    if (p_Step == FrameStep::AfterFishing && Runs())
        m_Investigations.Tick(p_Dt);
}

void SmallParts::DrawSettingsNotes() {
    const fr::PlaceNotice s_Notice =
        fr::PlaceNoticeFor(m_Mod.Config().enabled, m_Mod.MenuPlaces(), m_RandomizerActive.load());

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

void SmallParts::DrawNotices() {
    m_BackupNotice.Draw(m_Investigations);
}

void SmallParts::Restore(const char* p_When) {
    m_Footsteps.Restore(p_When);
}

std::optional<std::string_view> SmallParts::RowLock(const fr::SettingInfo& p_Info) const {
    if (p_Info.key != "where_freelancer" || !m_RandomizerActive.load())
        return std::nullopt;

    return "Freelancer Randomizer is on, so its own setting decides this in Freelancer.";
}
