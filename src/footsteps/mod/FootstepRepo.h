#pragma once

// Footstep hearing in pro.repo (Footsteps.h has the parameters and the decisions): each enabled gait's entries (every
// difficulty) get Toggle true and Value = its range, and the always-emit entry Value 1 and Toggle true, until the
// restore puts the originals back.
//
// The edition applies at eLoading_AssetsLoaded, on normal loads and restarts alike: the globaldata difficulty entities
// are built from pro.repo later in the load. It restores at ClearScene, at LoadScene (first) and at the mod's unload.
// So every restore comes before any write for the next scene, in every DLL that has this feature, and none records
// another's value as the original unless a restore failed.
//
// Game thread (the restore at the unload too).

#include "Feature.h"
#include "Footsteps.h"
#include "PatchBook.h"
#include "RepoWrite.h"
#include "Repository.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct FoundParam;

// FootstepRepo::CheckEntities' counts, for the Status tab.
struct FootstepCheck {
    size_t entities = 0; // the difficulty entities of the gaits written
    size_t held = 0;     // hold the written range, m_bToggle true
    size_t original = 0; // still hold the game's own range
};

class FootstepRepo final : public Feature {
public:
    explicit FootstepRepo(ProRepository& p_Repo) : m_Repo(p_Repo) {}

    // Before the scene's entities are built. p_Off: the parameters never rolled (their configured range is written as
    // is); p_When: for the log. What an earlier restore could not put back is restored first. True when done, also
    // when p_Config has footsteps off and nothing is written; false: pro.repo is unavailable or could not be scanned,
    // no gait written.
    bool Apply(const fr::FootstepConfig& p_Config, const std::set<int32_t>& p_Off, int32_t p_Seed,
               std::string_view p_Scene, const char* p_When) noexcept;

    // Writes back the originals and forgets this mission's writes; nothing when nothing is patched. A value something
    // else changed since is left alone. What could not be put back (pro.repo not ready, a fault) stays recorded for
    // the next restore.
    void Restore(const char* p_When) noexcept override;

    // Nothing is patched.
    bool Empty() const { return m_Values.Empty() && m_Toggles.Empty(); }

    // Scene start: whether the difficulty entities built from the written entries hold the range and m_bToggle true.
    // Logged and counted, nothing written.
    FootstepCheck CheckEntities(const std::vector<FoundParam>& p_Found) const;

    // Re-reads each write and updates its status (ReadBackWrites).
    RepoReadBack ReadBack(const char* p_Label) { return ReadBackWrites(m_Repo, m_Writes, p_Label); }

    // This mission's gait entries written (not the always-emit entry, which vanilla has as written).
    std::span<const RepoWrite> Writes() const { return m_Writes; }

private:
    // One Apply's inputs, and what it did per gait and to the always-emit entry, for LogReport.
    struct Pass {
        const fr::FootstepConfig& config;
        const std::set<int32_t>& off;
        int32_t seed;
        std::string_view scene;
        std::map<int32_t, std::string> gaits;
        std::string alwaysEmit;
    };

    struct RestoreCounts {
        size_t restored = 0;
        size_t already = 0;
        size_t elsewhere = 0;
        size_t failed = 0;
    };

    bool ApplyEntries(Pass& p_Pass, const char* p_When);
    // One entry of a gait: Value and Toggle, each recorded for the restore. A gait that is off stays vanilla.
    void ApplyGaitEntry(const RepoParamEntry& p_Entry, int32_t p_Param, Pass& p_Pass);
    // EDP_AIAudioPerceptionAlwaysEmitFootstepSoundEvents' entry.
    void ApplyAlwaysEmitEntry(const RepoParamEntry& p_Entry, Pass& p_Pass);
    // Turns the entry's Toggle on and records it; what happened, for the log.
    std::string ApplyToggle(const RepoParamEntry& p_Entry, int32_t p_Param);
    static void LogReport(const Pass& p_Pass);
    void RestoreEntries(const char* p_When);
    // One recorded value (p_Current: what the entry holds) put back by p_Write (0, or a fault code) and forgotten;
    // kept when the write faulted.
    template <class F>
    static void RestoreOne(fr::PatchBook& p_Book, const fr::PatchKey& p_Key, const char* p_What, double p_Current,
                           RestoreCounts& p_Counts, F&& p_Write);

    ProRepository& m_Repo;
    // Values and Toggles (1 on, 0 off) this changed and has not restored, by entry GUID (RepoKey).
    fr::PatchBook m_Values;
    fr::PatchBook m_Toggles;
    std::vector<RepoWrite> m_Writes;
};
