// Gear slots (see GearSlotTotal.h). Engine reads and writes only through the guarded helpers of EntityWalk.h,
// EntityReads.h and Guard.h.

#include "GearSlotTotal.h"

#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "GameIds.h" // fr::kSafehouseBrickRid
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "PinIds.h"
#include "Scene.h"
#include "SceneOf.h"

#include <string>
#include <string_view>

namespace {

constexpr std::string_view kTag = "gear slots";

// In the safehouse brick (fr::kSafehouseBrickRid).
constexpr uint64_t kTotalId = 0x5964'e999'5d1b'a101ull; // "Gear capacity total", a ZValueInt_Basic
constexpr uint64_t kHudId = 0x453b'c76a'4a32'c98eull;   // "HUD"

constexpr std::string_view kValueProperty = "m_nValue";

// Writes logged in one visit.
constexpr int kMaxLoggedWrites = 20;

std::string NumberText(const std::optional<int32_t>& p_Number) {
    return p_Number ? std::to_string(*p_Number) : std::string("unknown");
}

// Why a lookup found no entity.
std::string LookupText(const SubEntityLookup& p_Lookup) {
    return p_Lookup.faultStep ? fmt::format("{} {}", p_Lookup.faultStep, FaultText(p_Lookup.faultCode))
                              : std::string("missing");
}

} // namespace

void GearSlotTotal::Reset() {
    m_Total = nullptr;
    m_Address = 0;
    m_Hud = nullptr;
    m_Playing = false;
    m_Held.reset();
    m_Hold = {};
}

void GearSlotTotal::OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) noexcept {
    Contained(kTag, "loading stage", [&] { LoadingStage(p_Stage, p_Context); });
}

void GearSlotTotal::LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context) {
    switch (p_Stage) {
        case ESceneLoadingStage::eLoading_AssetsLoaded: Reset(); return;
        case ESceneLoadingStage::eLoading_SceneStarted: break;
        case ESceneLoadingStage::eLoading_ScenePlaying: m_Playing = true; return;
        default: return;
    }

    if (!m_On || !p_Context)
        return;

    const std::string s_Scene = SceneOf(p_Context);
    const std::string_view s_Type = p_Context->m_SceneInitParameters.m_Type.ToStringView();

    if (fr::IsFreelancerScene(s_Type) && !fr::IsFreelancerMission(s_Type, s_Scene))
        Find(p_Context);
}

void GearSlotTotal::Find(ZEntitySceneContext* p_Context) {
    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    ZEntityType** s_Root = nullptr;

    for (size_t i = 0; i < s_Bricks.size(); ++i) {
        if (s_Bricks[i].m_RuntimeResourceID.GetID() == fr::kSafehouseBrickRid)
            s_Root = s_Bricks[i].m_EntityRef.m_pObj;
    }

    if (!s_Root) {
        LogTo(fr::LogTopic::Safehouse, "gear slots: safehouse brick {:016X} not loaded; the game's number stays",
              fr::kSafehouseBrickRid);
        return;
    }

    const SubEntityLookup s_Total = LookUpSubEntity(s_Root, nullptr, kTotalId);

    if (!s_Total.entity) {
        LogTo(fr::LogTopic::Safehouse, "gear slots: \"Gear capacity total\" {}: {}; the game's number stays",
              IdText(kTotalId), LookupText(s_Total));
        return;
    }

    std::string s_Why;
    const uintptr_t s_Address = Raw4Address(s_Total.entity, kValueProperty, "int32", &s_Why);

    if (!s_Address) {
        LogTo(fr::LogTopic::Safehouse, "gear slots: \"Gear capacity total\" {}: {}; the game's number stays",
              IdText(kTotalId), s_Why);
        return;
    }

    m_Total = s_Total.entity;
    m_Address = s_Address;

    const SubEntityLookup s_Hud = LookUpSubEntity(s_Root, nullptr, kHudId);
    m_Hud = s_Hud.entity;

    if (!m_Hud)
        LogTo(fr::LogTopic::Safehouse,
              "gear slots: \"HUD\" {}: {}; the number is still held, but the display may be stale", IdText(kHudId),
              LookupText(s_Hud));

    if (m_Wanted)
        LogTo(fr::LogTopic::Safehouse, "gear slots: found the total; holding it at {} ({})", *m_Wanted, m_Why);
    else
        LogTo(fr::LogTopic::Safehouse, "gear slots: found the total; no number to hold ({}), so the game's stays",
              m_Why);
}

void GearSlotTotal::Tick() noexcept {
    if (!m_Total || !m_Wanted || m_Hold.Stopped())
        return;

    // A failure is logged once: nothing is held for the rest of the visit.
    if (!Contained(kTag, "tick", [&] { Hold(*m_Wanted); }))
        m_Hold.Stop();
}

void GearSlotTotal::Hold(int32_t p_Wanted) {
    m_Held = p_Wanted;
    int32_t s_Total = 0;

    if (const uint32_t s_Code = ReadEngineBytes(m_Address, &s_Total, sizeof(s_Total))) {
        m_Hold.Stop();
        LogTo(fr::LogTopic::Safehouse, "gear slots: reading the total: {}; no more writes this visit",
              FaultText(s_Code));
        return;
    }

    switch (m_Hold.OnRead(s_Total, p_Wanted)) {
        case fr::GearSlotStep::None: return;
        case fr::GearSlotStep::Write: Write(s_Total, p_Wanted); return;
        case fr::GearSlotStep::GiveUp:
            LogTo(fr::LogTopic::Safehouse,
                  "gear slots: the total is {} again after {} writes; no more writes this visit", s_Total,
                  m_Hold.Writes());

            // The last write's refresh showed the wanted number; this shows the real one.
            if (m_Playing)
                Refresh();

            return;
    }
}

void GearSlotTotal::Write(int32_t p_From, int32_t p_Wanted) {
    bool s_Ok = false;
    const uint32_t s_Code = WriteInt32Property(m_Total, kValueProperty, p_Wanted, &s_Ok);
    int32_t s_Back = 0;
    const uint32_t s_BackCode = ReadEngineBytes(m_Address, &s_Back, sizeof(s_Back));
    const bool s_Took = !s_Code && !s_BackCode && s_Back == p_Wanted;
    m_Hold.OnWritten(p_Wanted, s_Took);

    if (!s_Took) {
        LogTo(fr::LogTopic::Safehouse,
              "gear slots: writing {} over {} ({}): SetProperty {}, reads back {}; no more writes this visit", p_Wanted,
              p_From, m_Why, s_Code ? FaultText(s_Code) : fmt::format("returned {}", s_Ok),
              s_BackCode ? FaultText(s_BackCode) : std::to_string(s_Back));
    }
    else if (m_Hold.Writes() <= kMaxLoggedWrites) {
        LogTo(fr::LogTopic::Safehouse, "gear slots: {} -> {} ({}){}", p_From, p_Wanted, m_Why,
              m_Hold.Writes() == kMaxLoggedWrites ? "; later writes this visit aren't logged" : "");
    }

    if (m_Playing && !s_Code)
        Refresh();
}

void GearSlotTotal::Refresh() {
    if (!m_Hud)
        return;

    if (const uint32_t s_Code = SendInputPin(m_Hud, fr::kPinUpdateBoth)) {
        m_Hud = nullptr; // not signaled again this visit
        LogTo(fr::LogTopic::Safehouse, "gear slots: \"HUD\" UpdateBoth: {}; the display may be stale",
              FaultText(s_Code));
    }
}

void GearSlotTotal::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        if (m_Held)
            LogTo(fr::LogTopic::Safehouse,
                  "gear slots: summary of the visit: the game's own number {}, wanted {}, {} write(s){}",
                  NumberText(m_Hold.GameNumber()), *m_Held, m_Hold.Writes(), m_Hold.Stopped() ? ", stopped early" : "");
    });

    Reset();
}

void GearSlotTotal::Disarm(const char* p_Why) noexcept {
    Contained(kTag, "disarm", [&] {
        if (m_Held)
            LogTo(fr::LogTopic::Safehouse, "gear slots: {}: no longer held at {}", p_Why, *m_Held);
    });

    Reset();
}
