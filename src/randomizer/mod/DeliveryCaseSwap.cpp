// The delivery container's key swap (DeliveryCaseSwap.h).

#include "DeliveryCaseSwap.h"

#include "EngineText.h"
#include "EntityReads.h" // ReadEntityRefProperty
#include "ItemKeys.h"
#include "LogTopics.h"
#include "ModLog.h"

#include <Globals.h>

#include <optional>
#include <set>

namespace {

constexpr std::string_view kKeyRef = "m_rMainItemKey"; // ZItemSpawner's key

std::string CaseText(const fr::DeliveryCaseInfo& p_Info) {
    return fmt::format("{} ({})", p_Info.name, p_Info.id);
}

// The containers whose key did not go back to the ICA Briefcase: their resources are never released this session (no
// Forget drops them), since a key naming a released model crashed the reload's eLoading_ScenePrecaching.
std::set<uint64_t>& KeptRuntimes() {
    static std::set<uint64_t> s_Kept;
    return s_Kept;
}

void KeepForSession(const fr::DeliveryCaseInfo& p_Case, std::string_view p_Spawner) {
    if (KeptRuntimes().insert(p_Case.runtime).second)
        LogTo(fr::LogTopic::Loadout,
              "loadout case: {}'s key may still name the {}: its resource is kept for the rest of the session",
              p_Spawner, CaseText(p_Case));
}

} // namespace

void DeliveryCaseSwap::Hold(const fr::DeliveryCaseInfo& p_Case) {
    if (m_Held && m_Held->runtime == p_Case.runtime)
        return;

    // A key still swapped to the container held so far goes back before that container is dropped.
    if (m_Key)
        Restore("another container held");

    Forget();

    if (!Globals::ResourceManager || !Globals::ResourceContainer) {
        LogTo(fr::LogTopic::Loadout, "loadout case: {}: resource not requested: no resource manager", CaseText(p_Case));
        return;
    }

    const DWORD s_Code = SafeAcquire(p_Case.runtime, &m_Index);
    m_Held = &p_Case;
    LogTo(fr::LogTopic::Loadout, "loadout case: {}: GetResourcePtr(Runtime {:016X}){}: {}", CaseText(p_Case),
          p_Case.runtime, s_Code ? " " + FaultText(s_Code) : std::string(), ResourceText(m_Index));
}

bool DeliveryCaseSwap::Ready(const fr::DeliveryCaseInfo& p_Case, std::string* p_Why) const {
    if (!m_Held || m_Held->runtime != p_Case.runtime) {
        *p_Why = "its resource was never requested";
        return false;
    }

    *p_Why = ResourceText(m_Index);
    return ResourceLoaded(m_Index, p_Case.runtime);
}

bool DeliveryCaseSwap::Swap(ZEntityType** p_Spawner, const fr::DeliveryCaseInfo& p_Case, std::string* p_Why) {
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

    const std::optional<fr::Guid> s_Case = fr::ParseGuid(p_Case.id);
    std::string s_How;

    if (!s_Case || !WriteKeyItem(s_Key.entity, *s_Case, &s_How)) {
        *p_Why = "the key write failed: " + s_How;
        // A raw write that did not read back may have changed it after all.
        std::string s_Back;
        if (KeyItem(s_Key.entity) != s_Original && !WriteKeyItem(s_Key.entity, *s_Original, &s_Back))
            KeepForSession(p_Case, m_Spawner);
        return false;
    }

    m_Key = s_Key.entity;
    m_Original = *s_Original;
    m_Swapped = &p_Case;
    *p_Why = fmt::format("key {} now names {} ({})", fmt::ptr(m_Key), CaseText(p_Case), s_How);
    return true;
}

void DeliveryCaseSwap::Restore(const char* p_When) {
    if (!m_Key)
        return;

    std::string s_How;
    const bool s_Ok = WriteKeyItem(m_Key, m_Original, &s_How);
    LogTo(fr::LogTopic::Loadout, "loadout case: {}: {}'s key back to {} from {}: {} ({})", p_When, m_Spawner,
          fr::FormatGuid(m_Original), m_Swapped ? CaseText(*m_Swapped) : std::string("?"), s_Ok ? "done" : "FAILED",
          s_How);

    if (!s_Ok && m_Swapped)
        KeepForSession(*m_Swapped, m_Spawner);

    m_Key = nullptr;
}

void DeliveryCaseSwap::Forget() {
    m_Key = nullptr;

    // A container whose key may still name it keeps its reference, deliberately (KeepForSession).
    if (m_Index >= 0 && m_Held && !KeptRuntimes().contains(m_Held->runtime)) {
        ResourceState s_State {};

        if (!SafeResourceState(m_Index, &s_State) && s_State.rid == m_Held->runtime)
            SafeRelease(m_Index);
        else
            LogTo(fr::LogTopic::Loadout, "loadout case: resource of {} not released (index {} holds another)",
                  CaseText(*m_Held), m_Index);
    }

    m_Index = -1;
    m_Held = nullptr;
}
