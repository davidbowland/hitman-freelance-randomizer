// The effective-value check (probe C, see EffectiveValues.h). Every engine
// call and raw read follows the guard pattern in Guard.h.

#include "EffectiveValues.h"

#include "EntityReads.h" // SpawnEntity
#include "EntityWalk.h"  // IsTypeRegistered
#include "Guard.h"
#include "ModLog.h"
#include "ParamNames.h"

#include <Globals.h>

#include <Glacier/CompileReflection.h> // ResId, ZHMTypeName
#include <Glacier/EntityFactory.h>
#include <Glacier/Enums.h>
#include <Glacier/Hash.h>
#include <Glacier/SExternalReferences.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZResource.h>

#include <bit>
#include <cstring>
#include <iterator>

namespace {

constexpr const char* kTag = "effective value probe";
constexpr uint32_t kPinFloatValue = Hash::Crc32("FloatValue");
constexpr uint32_t kPinGetFloat = Hash::Crc32("GetFloat");
constexpr const char* kMomentNames[] = {"scene playing", "5 s of play", "30 s of play"};
constexpr double kMomentAt[] = {0.0, 5.0, 30.0}; // s of play
constexpr double kReportDelaySeconds = 2.0;      // s of play after GetFloat before a missing output is reported

// The parameters read: attention gain (no longer a dial: Freelancer reads a
// built-in 0.5, so it is a control the mod never writes), two footstep ranges
// (only the footsteps feature writes these), and a gunshot's hearing range
// (the round 1.3 set, with the walk added).
constexpr std::array<int32_t, 4> kParams {
    static_cast<int32_t>(EDifficultyParameter::EDP_AIAttentionGainMultiplier),
    static_cast<int32_t>(EDifficultyParameter::EDP_HearRangeFootstepRun),
    static_cast<int32_t>(EDifficultyParameter::EDP_HearRangeFootstepWalk),
    static_cast<int32_t>(EDifficultyParameter::EDP_HearRangeGunShot),
};

// Raw-pointer and engine-call steps follow the guard pattern in Guard.h.

struct FloatOut {
    bool isFloat;
    uint32_t bits;
};

__declspec(noinline) void FloatOf(const ZObjectRef* p_Object, FloatOut* p_Out) {
    *p_Out = {false, 0};

    if (const float* s_Float = p_Object->As<float>()) {
        p_Out->isFloat = true;
        std::memcpy(&p_Out->bits, s_Float, sizeof(p_Out->bits));
    }
}

__declspec(noinline) DWORD SafeFloat(const ZObjectRef* p_Object, FloatOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        FloatOf(p_Object, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

struct SetParamArgs {
    ZEntityType** entity;
    int32_t param;
    bool ok;
};

__declspec(noinline) void SetParamOf(SetParamArgs* p_Args) {
    ZEntityRef s_Entity(p_Args->entity);
    p_Args->ok = s_Entity.SetProperty(
        "m_eParameter", ZObjectRef::From<EDifficultyParameter>(static_cast<EDifficultyParameter>(p_Args->param)));
}

__declspec(noinline) DWORD SafeSetParam(SetParamArgs* p_Args) {
    DWORD s_Code = 0;

    __try {
        SetParamOf(p_Args);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

__declspec(noinline) void SignalGetFloatOf(ZEntityType** p_Entity) {
    ZEntityRef(p_Entity).SignalInputPin(kPinGetFloat);
}

__declspec(noinline) DWORD SafeSignalGetFloat(ZEntityType** p_Entity) {
    DWORD s_Code = 0;

    __try {
        SignalGetFloatOf(p_Entity);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

} // namespace

void EffectiveValues::OnScenePlaying(ZEntitySceneContext* p_Context, bool p_IsMission) noexcept {
    if (!m_On)
        return;

    Contained(kTag, "scene playing", [&] {
        Reset();

        if (!p_IsMission || m_Disabled)
            return;

        m_Armed = true;
        LogIf(m_On,
              "{}: reading effective difficulty values through reader entities now and after 5 s and 30 s of "
              "play",
              kTag);
        Spawn(0, p_Context);
    });
}

void EffectiveValues::OnFrame(double p_GameSeconds) noexcept {
    if (!m_On || (!m_Armed && m_ReportMoment < 0))
        return;

    Contained(kTag, "frame", [&] {
        m_Elapsed += p_GameSeconds;

        if (m_ReportMoment >= 0 && m_Elapsed >= m_ReportAt) {
            const int s_Moment = m_ReportMoment;
            m_ReportMoment = -1;
            Report(s_Moment, true);
        }

        for (int i = 1; m_Armed && i < kMoments; ++i) {
            if (!m_MomentDone[i] && m_Elapsed >= kMomentAt[i])
                Spawn(i, CurrentSceneContext());
        }

        if (m_MomentDone[kMoments - 1])
            m_Armed = false;
    });
}

void EffectiveValues::Reset() noexcept {
    m_Watching.store(false, std::memory_order_relaxed);

    for (Slot& s_Slot : m_Slots) {
        s_Slot.entity.store(nullptr, std::memory_order_release);
        s_Slot.got.store(false, std::memory_order_relaxed);
        s_Slot.bits.store(0, std::memory_order_relaxed);
        s_Slot.ref = {};
        s_Slot.reported = false;
    }

    m_Armed = false;
    m_Elapsed = 0.0;
    m_MomentDone = {};
    m_ReportMoment = -1;
    m_ReportAt = 0.0;
}

bool EffectiveValues::OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) noexcept {
    if (p_PinId != kPinFloatValue || !p_Entity.m_pObj)
        return false;

    for (Slot& s_Slot : m_Slots) {
        if (s_Slot.entity.load(std::memory_order_acquire) != p_Entity.m_pObj)
            continue;

        FloatOut s_Out {};

        if (const DWORD s_Code = SafeFloat(&p_Data, &s_Out)) {
            if (!m_DataFaultLogged.exchange(true))
                LogIf(m_On, "{}: reading FloatValue faulted (exception 0x{:08X}); logged once per session", kTag,
                      static_cast<uint32_t>(s_Code));

            return false;
        }

        if (!s_Out.isFloat) {
            LogIf(m_On, "{}: {} reader's FloatValue output is not a float32", kTag, fr::ParamLabel(s_Slot.param));
            return false;
        }

        s_Slot.bits.store(s_Out.bits, std::memory_order_relaxed);
        s_Slot.got.store(true, std::memory_order_release);
        return false;
    }

    return false;
}

// One moment: one new reader per parameter under the scene, then GetFloat.
// Fresh readers each moment, so no reading depends on an earlier reader's state.
void EffectiveValues::Spawn(int p_Moment, ZEntitySceneContext* p_Context) {
    static_assert(std::size(kMomentNames) == kMoments && std::size(kMomentAt) == kMoments);
    static_assert(kParams.size() == kParamCount);

    if (p_Moment < 0 || p_Moment >= kMoments || m_MomentDone[p_Moment])
        return;

    m_MomentDone[p_Moment] = true; // one attempt per moment and mission
    const char* const s_Label = kMomentNames[p_Moment];

    if (m_Disabled)
        return;

    if (!p_Context || !p_Context->m_pScene) {
        LogIf(m_On, "{} at {}: scene not loaded; skipped", kTag, s_Label);
        return;
    }

    if (!IsTypeRegistered(ZHMTypeName<EDifficultyParameter>)) {
        LogIf(m_On, "{}: {} not in the type registry; skipped", kTag, ZHMTypeName<EDifficultyParameter>);
        return;
    }

    // An earlier moment's report still pending is given now.
    if (m_ReportMoment >= 0) {
        const int s_Pending = m_ReportMoment;
        m_ReportMoment = -1;
        Report(s_Pending, true);
    }

    TResourcePtr<ZTemplateEntityFactory> s_Resource;
    Globals::ResourceManager->GetResourcePtr(
        s_Resource, ResId<"[modules:/zdifficultyparameterreaderentity.class].pc_entitytype">, 0);

    if (!s_Resource) {
        LogIf(m_On, "{} at {}: [modules:/zdifficultyparameterreaderentity.class].pc_entitytype not loaded; skipped",
              kTag, s_Label);
        return;
    }

    for (int i = 0; i < kParamCount; ++i) {
        Slot& s_Slot = m_Slots[p_Moment * kParamCount + i];
        s_Slot.param = kParams[i];
        const std::string s_Name = fr::ParamLabel(s_Slot.param);
        ZEntityRef s_Entity;

        if (const uint32_t s_Code = SpawnEntity(s_Resource.GetResource(), p_Context->m_pScene.m_entityRef, &s_Entity)) {
            LogIf(m_On, "{} at {}: creating the {} reader faulted (exception 0x{:08X})", kTag, s_Label, s_Name, s_Code);
            Disable();
            break;
        }

        if (!s_Entity) {
            LogIf(m_On, "{} at {}: creating the {} reader failed", kTag, s_Label, s_Name);
            continue;
        }

        SetParamArgs s_Args {s_Entity.m_pObj, s_Slot.param, false};

        if (const DWORD s_Code = SafeSetParam(&s_Args)) {
            LogIf(m_On, "{} at {}: setting m_eParameter on the {} reader faulted (exception 0x{:08X})", kTag, s_Label,
                  s_Name, static_cast<uint32_t>(s_Code));
            Disable();
            break;
        }

        if (!s_Args.ok) {
            LogIf(m_On, "{} at {}: setting m_eParameter on the {} reader failed", kTag, s_Label, s_Name);
            continue;
        }

        s_Slot.ref = s_Entity;
        s_Slot.entity.store(s_Entity.m_pObj, std::memory_order_release);
        m_Watching.store(true, std::memory_order_relaxed);

        if (const DWORD s_Code = SafeSignalGetFloat(s_Entity.m_pObj)) {
            LogIf(m_On, "{} at {}: signaling GetFloat on the {} reader faulted (exception 0x{:08X})", kTag, s_Label,
                  s_Name, static_cast<uint32_t>(s_Code));
            Disable();
            break;
        }
    }

    // Outputs seen so far now; the rest after kReportDelaySeconds of play.
    Report(p_Moment, false);
    m_ReportMoment = p_Moment;
    m_ReportAt = m_Elapsed + kReportDelaySeconds;
}

// After the first fault in a spawn, property write or signal, not run again this session.
void EffectiveValues::Disable() {
    if (m_Disabled)
        return;

    m_Disabled = true;
    m_Armed = false;
    LogIf(m_On, "{}: disabled for the rest of this session after a fault", kTag);
}

// Logs each of one moment's readers once its value arrived; with p_Final, also
// the readers that never answered.
void EffectiveValues::Report(int p_Moment, bool p_Final) {
    if (p_Moment < 0 || p_Moment >= kMoments)
        return;

    const char* const s_Label = kMomentNames[p_Moment];

    for (int i = 0; i < kParamCount; ++i) {
        Slot& s_Slot = m_Slots[p_Moment * kParamCount + i];

        if (s_Slot.reported || !s_Slot.entity.load(std::memory_order_acquire))
            continue;

        const std::string s_Written = m_WrittenText ? m_WrittenText(s_Slot.param) : std::string("not known");

        if (s_Slot.got.load(std::memory_order_acquire)) {
            s_Slot.reported = true;
            LogIf(m_On, "effective value at {}: {} = {:.9g} ({})", s_Label, fr::ParamLabel(s_Slot.param),
                  std::bit_cast<float>(s_Slot.bits.load(std::memory_order_relaxed)), s_Written);
        }
        else if (p_Final) {
            s_Slot.reported = true;
            LogIf(m_On, "effective value at {}: {}: no FloatValue output by {:.0f} s of play after GetFloat ({})",
                  s_Label, fr::ParamLabel(s_Slot.param), kReportDelaySeconds, s_Written);
        }
    }
}
