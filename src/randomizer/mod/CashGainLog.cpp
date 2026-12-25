// Merces gains (see CashGainLog.h). Engine reads only through the guarded helpers of EntityWalk.h.

#include "CashGainLog.h"

#include "EngineText.h"
#include "EntityWalk.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "Scene.h"
#include "SceneOf.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kTag = "merces gain";

// "ValueInt_CashInHand" in the evergreen_setup brick: its m_nValue is what 47 has.
constexpr uint64_t kCashInHandId = 0x6c08'd524'1b8f'3c65ull;

} // namespace

void CashGainLog::Forget() noexcept {
    m_Address = 0;
    m_Playing = false;
    m_Watching = false;
    m_Gains = fr::CashGainTracker(kMaxGains);
}

void CashGainLog::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    switch (p_Stage) {
        case ESceneLoadingStage::eLoading_SceneStarted:
            Forget();

            if (p_Context)
                Contained(kTag, "scene start", [&] { Find(p_Context); });

            return;
        case ESceneLoadingStage::eLoading_ScenePrecaching:
        case ESceneLoadingStage::eLoading_SceneActivated: return;
        case ESceneLoadingStage::eLoading_ScenePlaying: m_Playing = true; return;
        // The stages before the scene start: a new load, which may come without a scene clear.
        default: Forget(); return;
    }
}

void CashGainLog::Find(ZEntitySceneContext* p_Context) {
    if (!fr::LogTopicOn(fr::LogTopic::Money) ||
        !fr::IsFreelancerMission(p_Context->m_SceneInitParameters.m_Type.ToStringView(), SceneOf(p_Context)))
        return;

    constexpr std::array<uint64_t, 1> s_Ids {kCashInHandId};
    std::vector<ZEntityType**> s_Found;
    std::string s_Why = FindSetupBrickEntities(p_Context->m_aLoadedBricks, s_Ids, s_Found);

    if (s_Why.empty() && !s_Found.front())
        s_Why = "not found in the evergreen_setup brick";

    if (s_Why.empty())
        m_Address = Raw4Address(s_Found.front(), "m_nValue", "int32", &s_Why);

    if (!m_Address)
        LogTo(fr::LogTopic::Money, "merces gain: not logged this mission: 47's merces {}: {}", IdText(kCashInHandId),
              s_Why);
}

void CashGainLog::Tick() noexcept {
    if (!m_Address || !m_Playing)
        return;

    // A failure is logged once: nothing is read for the rest of the mission.
    if (!Contained(kTag, "read", [&] { Read(); }))
        m_Address = 0;
}

void CashGainLog::Read() {
    int32_t s_Cash = 0;

    if (const uint32_t s_Code = ReadEngineBytes(m_Address, &s_Cash, sizeof(s_Cash))) {
        m_Address = 0;
        LogTo(fr::LogTopic::Money, "merces gain: reading 47's merces: {}; later gains are not logged",
              FaultText(s_Code));
        return;
    }

    const std::optional<fr::CashGain> s_Gain = m_Gains.Update(s_Cash);

    if (!m_Watching) {
        m_Watching = true;
        LogTo(fr::LogTopic::Money, "merces gain: watching; {} in hand", s_Cash);
    }

    if (!s_Gain)
        return;

    if (s_Gain->last)
        m_Address = 0;

    LogTo(fr::LogTopic::Money, "merces gain: +{} ({} -> {}){}", int64_t {s_Gain->after} - s_Gain->before,
          s_Gain->before, s_Gain->after, s_Gain->last ? "; later gains are not logged" : "");
}
