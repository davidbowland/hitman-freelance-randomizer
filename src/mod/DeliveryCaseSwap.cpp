// The delivery container's key swap (DeliveryCaseSwap.h).

#include "DeliveryCaseSwap.h"

#include "EngineText.h"
#include "EntityReads.h" // ReadEntityRefProperty
#include "ItemKeys.h"
#include "LogTopics.h"
#include "ModLog.h"

#include <Globals.h>

namespace {

constexpr std::string_view kKeyRef = "m_rMainItemKey"; // ZItemSpawner's key

std::string CaseText(fr::DeliveryCase p_Kind) {
    const fr::DeliveryCaseInfo& s_Info = fr::DeliveryCaseOf(p_Kind);
    return fmt::format("{} ({})", s_Info.name, s_Info.id);
}

} // namespace

void DeliveryCaseSwap::Hold(fr::DeliveryCase p_Kind) {
    if (p_Kind == fr::DeliveryCase::Briefcase || p_Kind == m_Held)
        return;

    Forget();
    const fr::DeliveryCaseInfo& s_Info = fr::DeliveryCaseOf(p_Kind);

    if (!Globals::ResourceManager || !Globals::ResourceContainer) {
        LogTo(fr::LogTopic::Loadout, "loadout case: {}: resource not requested: no resource manager", CaseText(p_Kind));
        return;
    }

    const DWORD s_Code = SafeAcquire(s_Info.runtime, &m_Index);
    m_Held = p_Kind;
    LogTo(fr::LogTopic::Loadout, "loadout case: {}: GetResourcePtr(Runtime {:016X}){}: {}", CaseText(p_Kind),
          s_Info.runtime, s_Code ? " " + FaultText(s_Code) : std::string(), ResourceText(m_Index));
}

bool DeliveryCaseSwap::Ready(fr::DeliveryCase p_Kind, std::string* p_Why) const {
    if (p_Kind != m_Held) {
        *p_Why = "its resource was never requested";
        return false;
    }

    *p_Why = ResourceText(m_Index);
    return ResourceLoaded(m_Index, fr::DeliveryCaseOf(p_Kind).runtime);
}

bool DeliveryCaseSwap::Swap(ZEntityType** p_Spawner, fr::DeliveryCase p_Kind, std::string* p_Why) {
    if (m_Key) {
        *p_Why = "a swap is still in place";
        return false;
    }

    const RefRead s_Key = ReadEntityRefProperty(p_Spawner, kKeyRef);

    if (!s_Key.entity) {
        *p_Why = fmt::format("the spawner's {} is unreadable: {}", kKeyRef, s_Key.why.empty() ? "null" : s_Key.why);
        return false;
    }

    const std::optional<fr::Guid> s_Original = KeyItem(s_Key.entity);
    const std::optional<fr::Guid> s_Briefcase = fr::ParseGuid(fr::kIcaBriefcaseId);

    // Only the key as the game made it: anything else is left alone.
    if (!s_Original || s_Original != s_Briefcase) {
        *p_Why = fmt::format("its key names {}, not the ICA Briefcase; left alone",
                             s_Original ? fr::FormatGuid(*s_Original) : std::string("an unreadable item"));
        return false;
    }

    const std::optional<fr::Guid> s_Case = fr::ParseGuid(fr::DeliveryCaseOf(p_Kind).id);
    std::string s_How;

    if (!s_Case || !WriteKeyItem(s_Key.entity, *s_Case, &s_How)) {
        *p_Why = "the key write failed: " + s_How;
        // A raw write that did not read back may have changed it after all.
        std::string s_Back;
        if (KeyItem(s_Key.entity) != s_Original)
            WriteKeyItem(s_Key.entity, *s_Original, &s_Back);
        return false;
    }

    m_Key = s_Key.entity;
    m_Original = *s_Original;
    m_Swapped = p_Kind;
    *p_Why = fmt::format("key {} now names {} ({})", fmt::ptr(m_Key), CaseText(p_Kind), s_How);
    return true;
}

void DeliveryCaseSwap::Restore(const char* p_When) {
    if (!m_Key)
        return;

    std::string s_How;
    const bool s_Ok = WriteKeyItem(m_Key, m_Original, &s_How);
    LogTo(fr::LogTopic::Loadout, "loadout case: {}: the \"Briefcase\" spawner's key back to {} from {}: {} ({})",
          p_When, fr::FormatGuid(m_Original), CaseText(m_Swapped), s_Ok ? "done" : "FAILED", s_How);
    m_Key = nullptr;
}

void DeliveryCaseSwap::Forget() {
    m_Key = nullptr;

    if (m_Index >= 0) {
        ResourceState s_State {};
        const uint64_t s_Rid = fr::DeliveryCaseOf(m_Held).runtime;

        if (!SafeResourceState(m_Index, &s_State) && s_State.rid == s_Rid)
            SafeRelease(m_Index);
        else
            LogTo(fr::LogTopic::Loadout, "loadout case: resource of {} not released (index {} holds another)",
                  CaseText(m_Held), m_Index);
    }

    m_Index = -1;
    m_Held = fr::DeliveryCase::Briefcase;
}
