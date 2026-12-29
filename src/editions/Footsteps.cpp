// The Loud Footsteps DLL's edition (guards hear 47's footsteps and come to check): the one per-edition source file it
// builds. The investigations are the engine's (src/guards), run by SmallMod; the mod adds the footsteps' ranges in
// pro.repo (src/footsteps). The Randomizer shares both.
//
// The ranges are written at eLoading_AssetsLoaded (tried once more at the scene start) and restored at every scene
// clear but one during the pending load, at LoadScene and at the unload (FootstepRepo.h).

#include "Edition.h"
#include "EntityWalk.h"
#include "FootstepConfigLoad.h"
#include "FootstepRepo.h"
#include "Footsteps.h"
#include "FootstepsSettings.h"
#include "FreelancerMod.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "SmallMod.h"

#include <IconsMaterialDesign.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

fr::Edition fr::BuiltEdition() {
    return fr::Edition::Footsteps;
}

const fr::ModSettings& fr::BuiltSettings() {
    return fr::FootstepsSettings();
}

namespace {

fr::InvestigationConfig FootstepsOnly() {
    fr::InvestigationConfig s_Config;
    s_Config.backupGuard = false;
    s_Config.footstepsInvestigate = true;
    return s_Config;
}

class FootstepsMod final : public SmallMod {
public:
    explicit FootstepsMod(FreelancerMod& p_Core);

    const char* Icon() const override { return ICON_MD_DIRECTIONS_WALK; }

private:
    void LoadOwnConfig() override;
    void OnPlaceEntered() override { Apply("eLoading_AssetsLoaded"); }
    void OnPlaceStarted(ZEntitySceneContext* p_Context) override;
    void OnPlaceLeft(const char* p_When) override;

    void Apply(const char* p_When);
    // How many pro.repo entries hold the configured distance, logged (log_ai_difficulty).
    void ReadBack();
    // check_footsteps: whether the footsteps written reached the scene's difficulty entities, logged
    // (log_ai_difficulty). It walks every loaded brick, at most once a session, then only the bricks that walk found
    // the entities in.
    void Check(const ZEntitySceneContext* p_Context);

    fr::FootstepConfig m_FootstepConfig;
    FootstepRepo m_Footsteps;
    bool m_Applied = false; // in this scene

    // check_footsteps, a number set by hand in the ini (0, off, when it isn't there) and never written.
    bool m_CheckFootsteps = false;
    bool m_FullWalkTried = false;        // this session, whatever it found
    std::vector<uint64_t> m_ParamBricks; // where the full walk found the difficulty entities
};

FootstepsMod::FootstepsMod(FreelancerMod& p_Core)
    : SmallMod(p_Core, FootstepsOnly(), "footsteps_investigate"), m_Footsteps(p_Core.Repo()) {
    m_FootstepConfig.on = false; // until LoadOwnConfig
    m_Lists.restore = {&m_Footsteps};
}

void FootstepsMod::LoadOwnConfig() {
    // Always on (Mod enabled is the switch) and never rolled; the ini has neither setting.
    fr::FootstepConfig s_Footsteps = fr::DefaultFootstepConfig();
    s_Footsteps.on = true;
    s_Footsteps.vary = false;
    LoadFootstepConfig(m_Core, s_Footsteps);
    m_FootstepConfig = s_Footsteps;
    m_CheckFootsteps = m_Core.ReadIniOnlyDouble("check_footsteps", 0.0) != 0.0;
}

void FootstepsMod::OnPlaceStarted(ZEntitySceneContext* p_Context) {
    // Only when pro.repo could not be written before the entities were built: likely too late for them.
    Apply("scene start (fallback)");
    ReadBack();

    if (m_CheckFootsteps)
        Check(p_Context);
}

void FootstepsMod::OnPlaceLeft(const char* p_When) {
    m_Footsteps.Restore(p_When);
    m_Applied = false;
}

void FootstepsMod::Apply(const char* p_When) {
    if (m_Applied || !m_FootstepConfig.on || !m_Seed)
        return;

    // The configured ranges, never rolled (vary is false): no parameter needs leaving out.
    m_Applied = m_Footsteps.Apply(m_FootstepConfig, std::set<int32_t> {}, m_Seed->seed, m_Core.Scene(), p_When);
}

void FootstepsMod::ReadBack() {
    const size_t s_Written = m_Footsteps.Writes().size();

    if (s_Written == 0 || !fr::topics::AiDifficulty.On())
        return;

    const RepoReadBack s_Now = m_Footsteps.ReadBack("scene start");
    LogTo(fr::topics::AiDifficulty,
          "footsteps read-back: {} of {} pro.repo entries hold the configured distance ({} changed, {} unreadable)",
          s_Now.held, s_Written, s_Now.changed, s_Now.unreadable);
}

void FootstepsMod::Check(const ZEntitySceneContext* p_Context) {
    if (m_Footsteps.Empty() || !fr::topics::AiDifficulty.On())
        return;

    const bool s_Full = !m_FullWalkTried;

    if (!s_Full && m_ParamBricks.empty()) {
        LogTo(fr::topics::AiDifficulty,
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
    LogTo(fr::topics::AiDifficulty,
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
        LogTo(fr::topics::AiDifficulty,
              "footsteps check: no result: the walk did not finish ({}) and met no footstep entity before it stopped",
              s_Stats.capped ? "entity cap reached" : "read faults");
        return;
    }

    m_Footsteps.CheckEntities(s_Found);
}

} // namespace

std::unique_ptr<Mod> MakeMod(FreelancerMod& p_Core) {
    return std::make_unique<FootstepsMod>(p_Core);
}
