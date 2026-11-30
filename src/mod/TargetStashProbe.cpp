// The target stash probe (see TargetStashProbe.h): logging only. Every raw
// engine read follows the guard pattern in Guard.h.

#include "TargetStashProbe.h"

#include "ActorReads.h"
#include "EngineText.h"
#include "EntityWalk.h" // ReadEngineBytes
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "ObjectValue.h"
#include "SceneOf.h"

#include <Globals.h>

// EntityFactory.h needs ZEntity.h (and through it ZObject.h) first.
#include <Glacier/ZEntity.h>

#include <Glacier/EntityFactory.h>
#include <Glacier/Hash.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZResource.h>
#include <Glacier/ZResourceID.h>

#include <algorithm>
#include <string_view>

namespace {

constexpr size_t kMaxTemplateSubs = 200'000;
constexpr size_t kMaxTemplateProperties = 4'096;
constexpr size_t kMaxTemplateMatches = 8;

std::string NameOf(const void* p_Actor) {
    NameOut s_Name {};

    if (const DWORD s_Code = SafeActorName(static_cast<const ZActor*>(p_Actor), &s_Name))
        return FaultText(s_Code);

    return fmt::format("\"{}\"", s_Name.text);
}

// --- The template check's guarded steps ---

// GetResourcePtr for the brick; the reference is kept until ReleaseOf (as
// InvestigationFeatures does for its helper template).
__declspec(noinline) void AcquireOf(uint64_t p_Rid, int32_t* p_Index) {
    ZResourcePtr s_Ptr;
    Globals::ResourceManager->GetResourcePtr(s_Ptr, ZRuntimeResourceID(p_Rid), 0);
    *p_Index = s_Ptr.m_nResourceIndex.val;
    s_Ptr.m_nResourceIndex.val = -1;
}

__declspec(noinline) DWORD SafeAcquire(uint64_t p_Rid, int32_t* p_Index) {
    DWORD s_Code = 0;

    __try {
        AcquireOf(p_Rid, p_Index);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

__declspec(noinline) void ReleaseOf(int32_t p_Index) {
    ZResourcePtr s_Ptr;
    s_Ptr.m_nResourceIndex.val = p_Index;
}

__declspec(noinline) DWORD SafeRelease(int32_t p_Index) {
    DWORD s_Code = 0;

    __try {
        ReleaseOf(p_Index);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

struct ResourceState {
    int32_t status;
    void* data;
};

__declspec(noinline) void ResourceStateOf(int32_t p_Index, ResourceState* p_Out) {
    const auto& s_Info = (*Globals::ResourceContainer)->m_resources[p_Index];
    p_Out->status = static_cast<int32_t>(s_Info.status);
    p_Out->data = s_Info.resourceData;
}

__declspec(noinline) DWORD SafeResourceState(int32_t p_Index, ResourceState* p_Out) {
    DWORD s_Code = 0;

    __try {
        ResourceStateOf(p_Index, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

struct TemplateMatch {
    int64_t sub;
    bool postInit;
    uintptr_t value; // the property's ZObjectRef
};

struct TemplateScan {
    bool hasData;
    int64_t subs;
    size_t matches;
    TemplateMatch found[kMaxTemplateMatches];
};

// Every sub-entity's postInitPropertyValues and propertyValues, for p_Property.
__declspec(noinline) void TemplateScanOf(const ZTemplateEntityFactory* p_Factory, uint32_t p_Property,
                                         TemplateScan* p_Out) {
    *p_Out = {};
    const STemplateEntityFactory* s_Data = p_Factory->m_pResourceData;
    p_Out->hasData = s_Data != nullptr;

    if (!s_Data)
        return;

    const size_t s_Subs = s_Data->subEntities.size();
    p_Out->subs = static_cast<int64_t>(s_Subs);

    if (s_Subs > kMaxTemplateSubs)
        return;

    for (size_t i = 0; i < s_Subs; ++i) {
        const STemplateFactorySubEntity& s_Sub = s_Data->subEntities[i];

        for (const bool s_PostInit : {true, false}) {
            const TArray<SEntityTemplateProperty>& s_List =
                s_PostInit ? s_Sub.postInitPropertyValues : s_Sub.propertyValues;
            const size_t s_Count = s_List.size();

            if (s_Count > kMaxTemplateProperties)
                continue;

            for (size_t k = 0; k < s_Count; ++k) {
                if (s_List[k].nPropertyID != p_Property)
                    continue;

                if (p_Out->matches < kMaxTemplateMatches)
                    p_Out->found[p_Out->matches] = {static_cast<int64_t>(i), s_PostInit,
                                                    reinterpret_cast<uintptr_t>(&s_List[k].value)};

                ++p_Out->matches;
            }
        }
    }
}

__declspec(noinline) DWORD SafeTemplateScan(const ZTemplateEntityFactory* p_Factory, uint32_t p_Property,
                                            TemplateScan* p_Out) {
    DWORD s_Code = 0;

    __try {
        TemplateScanOf(p_Factory, p_Property, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// The property value's type and its array's byte length (a TArray's begin and end), read guarded.
std::string TemplateValueText(uintptr_t p_Value) {
    const auto* s_Ref = reinterpret_cast<const ZObjectRef*>(p_Value);
    ObjectValue s_Value {};
    std::string s_Text;

    if (const DWORD s_Code = SafeReadObjectValue(s_Ref, &s_Value))
        s_Text = "type " + FaultText(s_Code);
    else
        s_Text = "type " + FormatObjectValue(s_Value);

    PinPayload s_Payload;

    if (const uint32_t s_Code = ReadPinPayload(*s_Ref, &s_Payload))
        return s_Text + ", data " + FaultText(s_Code);

    if (!s_Payload.data)
        return s_Text + ", no data";

    uintptr_t s_Ends[2] {};

    if (const uint32_t s_Code = ReadEngineBytes(reinterpret_cast<uintptr_t>(s_Payload.data), s_Ends, sizeof(s_Ends)))
        return s_Text + ", array header " + FaultText(s_Code);

    if (s_Ends[1] < s_Ends[0] || s_Ends[1] - s_Ends[0] > (1u << 24))
        return s_Text + fmt::format(", implausible array header (begin 0x{:X}, end 0x{:X})", s_Ends[0], s_Ends[1]);

    const uintptr_t s_Bytes = s_Ends[1] - s_Ends[0];
    return s_Text + fmt::format(", {} bytes: {} elements of 0x20 (SEntityTemplateReference) or {} of 0x10 (TEntityRef)",
                                s_Bytes, s_Bytes / 0x20, s_Bytes / 0x10);
}

} // namespace

bool TargetStashProbe::Wanted() {
    return fr::LogTopicOn(fr::LogTopic::Targets);
}

bool TargetStashProbe::TakeLine() {
    if (++m_Lines == kMaxLines + 1)
        LogTo(fr::LogTopic::Targets, "target stash probe: {} lines logged this load; further ones are not logged",
              kMaxLines);

    return m_Lines <= kMaxLines;
}

void TargetStashProbe::Forget() {
    m_Scene.clear();
    m_Pairs.clear();
    m_Controls.clear();
    m_Pool.clear();
    m_Picked.clear();
    m_Playing = false;
}

void TargetStashProbe::OnAssetsLoaded(ZEntitySceneContext* p_Context) {
    m_Lines = 0;
    m_Playing = false;

    if (!Wanted() || !p_Context)
        return;

    const std::string s_Scene = SceneOf(p_Context);

    // Another scene: the last load's actors are gone (a restart of the same one may keep its pool).
    if (s_Scene != m_Scene)
        Forget();

    const auto s_BrickPath = MissionBrickOf(s_Scene);

    if (!s_BrickPath) {
        LogTo(fr::LogTopic::Targets, "target stash probe: template: {}: no mission brick path", s_Scene);
        return;
    }

    const uint64_t s_Rid = ZRuntimeResourceID::FromString(fmt::format("[{}].pc_entitytype", *s_BrickPath)).GetID();
    int32_t s_Index = -1;

    if (const DWORD s_Code = SafeAcquire(s_Rid, &s_Index)) {
        LogTo(fr::LogTopic::Targets, "target stash probe: template: {} ({}): GetResourcePtr {}", *s_BrickPath,
              IdText(s_Rid), FaultText(s_Code));
        return;
    }

    std::string s_Text;
    ResourceState s_State {};

    if (s_Index < 0) {
        s_Text = "not requested (no resource index)";
    }
    else if (const DWORD s_Code = SafeResourceState(s_Index, &s_State)) {
        s_Text = "resource state " + FaultText(s_Code);
    }
    else if (s_State.status != RESOURCE_STATUS_VALID || !s_State.data) {
        s_Text = fmt::format("resource status {}, data {}", s_State.status, s_State.data ? "present" : "none");
    }
    else {
        TemplateScan s_Scan {};
        const uint32_t s_Property = Hash::Crc32("m_aActors", 9);

        if (const DWORD s_Code =
                SafeTemplateScan(static_cast<const ZTemplateEntityFactory*>(s_State.data), s_Property, &s_Scan)) {
            s_Text = "scan " + FaultText(s_Code);
        }
        else if (!s_Scan.hasData) {
            s_Text = "the factory's STemplateEntityFactory (m_pResourceData) is null";
        }
        else if (s_Scan.subs < 0 || static_cast<size_t>(s_Scan.subs) > kMaxTemplateSubs) {
            s_Text = fmt::format("implausible sub-entity count {}", s_Scan.subs);
        }
        else {
            s_Text = fmt::format("{} sub-entities; m_aActors {} in {} property values", s_Scan.subs,
                                 s_Scan.matches ? "FOUND" : "not found", s_Scan.matches);

            for (size_t i = 0; i < s_Scan.matches && i < kMaxTemplateMatches; ++i)
                s_Text += fmt::format("; sub-entity #{} ({}): {}", s_Scan.found[i].sub,
                                      s_Scan.found[i].postInit ? "postInitPropertyValues" : "propertyValues",
                                      TemplateValueText(s_Scan.found[i].value));
        }
    }

    if (s_Index >= 0)
        SafeRelease(s_Index);

    LogTo(fr::LogTopic::Targets, "target stash probe: template: {} ({}) at eLoading_AssetsLoaded: {}", *s_BrickPath,
          IdText(s_Rid), s_Text);
}

bool TargetStashProbe::Dump(const char* p_When, const char* p_Label, const void* p_Actor, fr::StashProbeBytes* p_Out) {
    if (!p_Actor)
        return false;

    fr::StashProbeBytes s_Bytes {};
    const uint32_t s_Code =
        ReadEngineBytes(reinterpret_cast<uintptr_t>(p_Actor) + fr::kStashProbeBegin, s_Bytes.data(), s_Bytes.size());

    if (TakeLine()) {
        if (s_Code)
            LogTo(fr::LogTopic::Targets, "target stash probe: {}: {} {} actor {}: bytes {}", p_When, p_Label,
                  NameOf(p_Actor), p_Actor, FaultText(s_Code));
        else
            LogTo(fr::LogTopic::Targets, "target stash probe: {}: {} {} actor {}: {}; {}", p_When, p_Label,
                  NameOf(p_Actor), p_Actor, fr::StashProbeNamedBits(s_Bytes), fr::StashProbeHex(s_Bytes));
    }

    if (s_Code)
        return false;

    if (p_Out)
        *p_Out = s_Bytes;

    return true;
}

void TargetStashProbe::BeforeSwap(const std::string& p_Scene, const std::vector<const void*>& p_Pool,
                                  const std::vector<const void*>& p_Others) {
    Forget();

    if (!Wanted())
        return;

    m_Scene = p_Scene;
    const char* s_When = "eLoading_SceneAllocated, before the swap";
    std::vector<fr::StashProbeBytes> s_PoolBytes;
    std::vector<fr::StashProbeBytes> s_ControlBytes;

    for (size_t i = 0; i < p_Pool.size() && i < kMaxPoolDumps; ++i) {
        fr::StashProbeBytes s_Bytes {};

        if (Dump(s_When, fmt::format("pool-original [{}]", i).c_str(), p_Pool[i], &s_Bytes))
            s_PoolBytes.push_back(s_Bytes);
    }

    // Controls spread over the scene's other actors.
    std::vector<const void*> s_Others;

    for (const void* s_Actor : p_Others) {
        if (s_Actor && std::find(p_Pool.begin(), p_Pool.end(), s_Actor) == p_Pool.end())
            s_Others.push_back(s_Actor);
    }

    const size_t s_Step = std::max<size_t>(1, s_Others.size() / kMaxControlDumps);

    for (size_t i = 0; i < s_Others.size() && s_ControlBytes.size() < kMaxControlDumps; i += s_Step) {
        fr::StashProbeBytes s_Bytes {};

        if (Dump(s_When, "control", s_Others[i], &s_Bytes)) {
            s_ControlBytes.push_back(s_Bytes);

            if (m_Controls.size() < kMaxTimedControls)
                m_Controls.push_back(s_Others[i]);
        }
    }

    LogTo(fr::LogTopic::Targets,
          "target stash probe: {}: {}: mark candidates in 0x1170-0x1180 (same within the {} pool-original actors, "
          "same within the {} controls, different between them): {}",
          s_When, p_Scene, s_PoolBytes.size(), s_ControlBytes.size(),
          fr::StashProbeMarkCandidates(s_PoolBytes, s_ControlBytes));
}

void TargetStashProbe::AfterSwap(const std::vector<std::pair<const void*, const void*>>& p_Pairs,
                                 const std::vector<const void*>& p_Pool) {
    if (!Wanted())
        return;

    const char* s_When = "eLoading_SceneAllocated, after the swap";

    for (const auto& [s_Replaced, s_SwappedIn] : p_Pairs) {
        fr::StashProbeBytes s_A {};
        fr::StashProbeBytes s_B {};
        const bool s_ReadA = Dump(s_When, "replaced", s_Replaced, &s_A);
        const bool s_ReadB = Dump(s_When, "swapped-in", s_SwappedIn, &s_B);

        if (s_ReadA && s_ReadB && TakeLine())
            LogTo(fr::LogTopic::Targets, "target stash probe: {}: replaced {} -> swapped-in {}: bytes differing: {}",
                  s_When, NameOf(s_Replaced), NameOf(s_SwappedIn), fr::StashProbeDiffText(s_A, s_B, 24));

        if (m_Pairs.size() < kMaxPairs)
            m_Pairs.emplace_back(s_Replaced, s_SwappedIn);
    }

    m_Pool.clear();

    for (const void* s_Actor : p_Pool) {
        if (s_Actor && m_Pool.size() < kMaxTimedActors)
            m_Pool.push_back(s_Actor);
    }

    m_Picked.assign(m_Pool.size(), false);
}

void TargetStashProbe::OnScenePlaying() {
    if (!Wanted() || (m_Pairs.empty() && m_Controls.empty() && m_Pool.empty()))
        return;

    m_Playing = true;
    m_SecondDone = false;
    m_Seconds = 0.0;
    m_NextPoll = 0.0;
    m_Picked.assign(m_Pool.size(), false);
    Timed("eLoading_ScenePlaying");
}

void TargetStashProbe::Timed(const char* p_When) {
    size_t s_Actors = 0;

    for (const auto& [s_Replaced, s_SwappedIn] : m_Pairs) {
        if (s_Actors + 2 > kMaxTimedActors)
            break;

        Dump(p_When, "replaced", s_Replaced);
        Dump(p_When, "swapped-in", s_SwappedIn);
        s_Actors += 2;
    }

    for (const void* s_Control : m_Controls) {
        if (s_Actors++ >= kMaxTimedActors)
            break;

        Dump(p_When, "control", s_Control);
    }

    if (m_Pairs.empty() && TakeLine())
        LogTo(fr::LogTopic::Targets,
              "target stash probe: {}: {}: no swap pairs this load (no swap, or the pool was not rebuilt since an "
              "earlier one)",
              p_When, m_Scene);
}

void TargetStashProbe::Tick(double p_Dt) {
    if (!m_Playing)
        return;

    m_Seconds += p_Dt;

    if (!m_SecondDone && m_Seconds >= kSecondDumpAt) {
        m_SecondDone = true;
        Timed("10 s into play");
    }

    if (m_Seconds >= m_NextPoll && m_Seconds <= kPollFor) {
        m_NextPoll = m_Seconds + kPollEvery;
        PollPicks();
    }
}

// m_bContractTarget of each pool actor: the first time it is on, the actor was picked.
void TargetStashProbe::PollPicks() {
    for (size_t i = 0; i < m_Pool.size() && i < m_Picked.size(); ++i) {
        if (m_Picked[i])
            continue;

        uint8_t s_Byte = 0;

        if (ReadEngineBytes(reinterpret_cast<uintptr_t>(m_Pool[i]) + fr::kContractTargetByte, &s_Byte, 1) ||
            !(s_Byte & fr::kContractTargetBit))
            continue;

        m_Picked[i] = true;
        const std::string s_When = fmt::format("picked (m_bContractTarget on) by {:.0f} s of play", m_Seconds);
        const bool s_SwappedIn =
            std::any_of(m_Pairs.begin(), m_Pairs.end(), [&](const auto& p_Pair) { return p_Pair.second == m_Pool[i]; });
        Dump(s_When.c_str(), s_SwappedIn ? "picked target (swapped-in)" : "picked target (pool-original)", m_Pool[i]);
    }
}
