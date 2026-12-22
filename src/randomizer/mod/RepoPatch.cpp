// The AI difficulty dials: writing pro.repo before the scene loads (every entry whose "Parameter"
// names a parameter the mode changes; the footsteps' entries are FootstepRepo's),
// checking the entities built from it at scene start, and restoring pro.repo and (fallback) entity values.

#include "RandomizerParts.h"

#include "DialRows.h"
#include "Footsteps.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "ParamNames.h"
#include "RepoWrite.h"

#include <chrono>
#include <cstdint>
#include <map>
#include <set>
#include <unordered_map>

namespace {

using fr::ParamLabel;

double MsSince(std::chrono::steady_clock::time_point p_Start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - p_Start).count();
}

fr::PatchKey EntityKey(const ZEntityRef& p_Entity) {
    return {reinterpret_cast<uintptr_t>(p_Entity.GetEntity()), 0};
}

// "19.3 / 24.1": one more value of a list for the log.
void AppendValue(std::string& p_List, double p_Value) {
    p_List += fmt::format("{}{:.9g}", p_List.empty() ? "" : " / ", p_Value);
}

std::vector<uint64_t> LoadedBrickIds(const TArray<SBrickAllocationInfo>& p_Bricks) {
    std::vector<uint64_t> s_Ids;
    s_Ids.reserve(p_Bricks.size());

    for (size_t i = 0; i < p_Bricks.size(); ++i)
        s_Ids.push_back(p_Bricks[i].m_RuntimeResourceID.GetID());

    return s_Ids;
}

} // namespace

void RandomizerParts::RestorePatches(const TArray<SBrickAllocationInfo>* p_Bricks, const char* p_When) {
    LogTo(fr::LogTopic::AiDifficulty, "restoring values patched in {} ({}): {} entity values, {} pro.repo values",
          m_PatchedScene, p_When, m_EntityPatches.Size(), m_RepoPatches.Size());
    RestoreEntityPatches(p_Bricks);
    RestoreRepoPatches();
}

// Writes back the originals of entities found again by a walk of the
// remembered bricks (a stale pointer is never written through).
void RandomizerParts::RestoreEntityPatches(const TArray<SBrickAllocationInfo>* p_Bricks) {
    if (m_EntityPatches.Empty())
        return;

    std::vector<FoundParam> s_Found;

    if (p_Bricks) {
        const std::vector<uint64_t> s_Remembered = m_ParamBricks.LoadedRemembered(LoadedBrickIds(*p_Bricks));

        if (!s_Remembered.empty())
            FindDifficultyParams(*p_Bricks, s_Found, &s_Remembered,
                                 m_ParamBricks.VisitedEstimate(fr::WalkKind::Remembered));
    }

    std::unordered_map<uint64_t, const FoundParam*> s_ByEntity;

    for (const auto& s_Param : s_Found)
        s_ByEntity.emplace(EntityKey(s_Param.entity).a, &s_Param);

    size_t s_Restored = 0, s_Already = 0, s_Elsewhere = 0, s_Failed = 0, s_Missing = 0;

    for (const auto& [s_Key, s_Patch] : m_EntityPatches.Entries()) {
        const auto s_It = s_ByEntity.find(s_Key.a);
        const FoundParam* s_Param = s_It == s_ByEntity.end() ? nullptr : s_It->second;

        if (!s_Param || !s_Param->param || *s_Param->param != s_Patch.tag || !s_Param->value) {
            ++s_Missing;
            continue;
        }

        switch (fr::DecideRestore(*s_Param->value, s_Patch)) {
            case fr::RestoreDecision::Restore: {
                ZEntityRef s_Entity = s_Param->entity;

                if (s_Entity.SetProperty("m_fValue", ZObjectRef::From<float>(static_cast<float>(s_Patch.original)))) {
                    ++s_Restored;
                }
                else {
                    ++s_Failed;
                    Log("restore: {} {:.9g} -> {:.9g}: write failed", fr::ParamLabel(s_Patch.tag), *s_Param->value,
                        s_Patch.original);
                }
                break;
            }
            case fr::RestoreDecision::AlreadyOriginal: ++s_Already; break;
            case fr::RestoreDecision::ChangedElsewhere:
                ++s_Elsewhere;
                LogTo(fr::LogTopic::AiDifficulty,
                      "restore: {} is {:.9g} (wrote {:.9g}, original {:.9g}): changed elsewhere, left alone",
                      fr::ParamLabel(s_Patch.tag), *s_Param->value, s_Patch.written, s_Patch.original);
                break;
        }
    }

    LogTo(fr::LogTopic::AiDifficulty,
          "restore entities: {} restored, {} already original, {} changed elsewhere, {} write failed, {} not found "
          "again (brick not loaded or entity gone; left alone)",
          s_Restored, s_Already, s_Elsewhere, s_Failed, s_Missing);
    m_EntityPatches.Clear();
}

// Writes back the originals in pro.repo. Kept for a retry when pro.repo is
// not available or the pass faulted.
void RandomizerParts::RestoreRepoPatches() {
    if (m_RepoPatches.Empty())
        return;

    std::string s_Why;

    if (!m_Repo.Ready(s_Why)) {
        Log("restore pro.repo: {}; {} values stay patched (retried before the next scene is patched)", s_Why,
            m_RepoPatches.Size());
        return;
    }

    const auto s_Entries = m_RepoPatches.Entries();
    std::vector<fr::Guid> s_Keys;
    s_Keys.reserve(s_Entries.size());

    for (const auto& [s_Key, s_Patch] : s_Entries)
        s_Keys.push_back(fr::Guid::FromHalves(s_Key.a, s_Key.b));

    std::vector<RepoLookup> s_Lookups;

    if (const uint32_t s_Code = m_Repo.Lookup(s_Keys, s_Lookups)) {
        Log("restore pro.repo: lookup faulted (exception 0x{:08X}); {} values stay patched", s_Code,
            m_RepoPatches.Size());
        return;
    }

    size_t s_Restored = 0, s_Already = 0, s_Elsewhere = 0, s_Failed = 0, s_Missing = 0;

    for (size_t i = 0; i < s_Entries.size(); ++i) {
        const fr::Patch& s_Patch = s_Entries[i].second;
        const RepoLookup& s_Lookup = s_Lookups[i];
        const std::string s_Reason = RepoUnwritableReason(s_Lookup);

        if (!s_Reason.empty()) {
            ++s_Missing;
            LogTo(fr::LogTopic::AiDifficulty, "restore pro.repo {} ({}): {}; forgotten", fr::FormatGuid(s_Keys[i]),
                  fr::ParamLabel(s_Patch.tag), s_Reason);
            continue;
        }

        switch (fr::DecideRestore(s_Lookup.value, s_Patch)) {
            case fr::RestoreDecision::Restore:
                if (const uint32_t s_Code = m_Repo.Write(s_Lookup, s_Patch.original)) {
                    ++s_Failed;
                    Log("restore pro.repo {} ({}): write fault (exception 0x{:08X})", fr::FormatGuid(s_Keys[i]),
                        fr::ParamLabel(s_Patch.tag), s_Code);
                }
                else {
                    ++s_Restored;
                }
                break;
            case fr::RestoreDecision::AlreadyOriginal: ++s_Already; break;
            case fr::RestoreDecision::ChangedElsewhere:
                ++s_Elsewhere;
                LogTo(fr::LogTopic::AiDifficulty,
                      "restore pro.repo {} ({}) is {:.17g} (wrote {:.17g}, original {:.17g}): changed elsewhere, left "
                      "alone",
                      fr::FormatGuid(s_Keys[i]), fr::ParamLabel(s_Patch.tag), s_Lookup.value, s_Patch.written,
                      s_Patch.original);
                break;
        }
    }

    LogTo(fr::LogTopic::AiDifficulty,
          "restore pro.repo: {} restored, {} already original, {} changed elsewhere, {} write faulted, {} no longer "
          "writable",
          s_Restored, s_Already, s_Elsewhere, s_Failed, s_Missing);

    m_RepoPatches.Clear();
}

// In a Freelancer mission's LoadScene detour (before the original runs), or at eLoading_AssetsLoaded of a load without LoadScene (a restart):
// resolves the seed (the live seed entity does not exist yet) and writes
// pro.repo, which the globaldata difficulty entities are built from later in
// this load. Nothing is written again at scene start.
void RandomizerParts::EarlyApply(const char* p_When) {
    m_Mode = fr::ChooseMode(m_RandomizerConfig, true);

    const fr::SeedResolution s_Seed = ResolveSceneSeed(std::nullopt, "not read (before the scene loads)");

    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
        p_Snapshot.mode = fr::ModeName(m_Mode);
        p_Snapshot.seed = s_Seed;
    });

    if (!fr::ModeWrites(m_Mode)) {
        m_RepoApplied = true; // nothing to write; no fallback at scene start either
        m_AppliedAt = p_When;
        UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) { p_Snapshot.appliedAt = m_AppliedAt; });
        LogTo(fr::LogTopic::AiDifficulty, "{}: {}: no AI values changed", p_When, fr::ModeName(m_Mode));
        return;
    }

    if (m_Mode == fr::Mode::Dials && s_Seed.source == fr::SeedSource::Fallback)
        LogTo(fr::LogTopic::AiDifficulty,
              "no seed known yet: rolling dials with the fallback seed 0 so the mission still varies");

    m_RepoApplied = ApplyRepo(m_Mode, s_Seed.seed, p_When);

    if (!m_RepoApplied) {
        LogTo(fr::LogTopic::AiDifficulty, "{}: pro.repo not written; values are applied at scene start instead",
              p_When);
        return;
    }

    m_AppliedAt = p_When;
    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) { p_Snapshot.appliedAt = m_AppliedAt; });
    PublishRows();
}

// Writes every pro.repo entry whose Parameter names a parameter the mode
// changes: all difficulty entries (casual, professional, master), each with
// the parameter's multiplier on its own base (fr::ModeFactor; dials depend
// only on seed, scene and parameter). The original is recorded in the
// repository PatchBook by GUID; a value still holding what was written is
// rolled from its original (no stacking); an entry already patched for a
// different parameter is skipped. Returns false when pro.repo is unavailable
// or its scan faulted before anything was written. The footsteps' entries (the
// gaits, always emit) are left to FootstepRepo: fr::ModeFactor has none for them.
bool RandomizerParts::ApplyRepo(fr::Mode p_Mode, int32_t p_Seed, const char* p_When) {
    std::string s_Why;

    if (!m_Repo.Ready(s_Why)) {
        LogTo(fr::LogTopic::AiDifficulty, "{}: pro.repo: {}; not written", p_When, s_Why);
        return false;
    }

    const auto s_Start = std::chrono::steady_clock::now();
    std::vector<RepoParamEntry> s_Entries;
    size_t s_Overflow = 0;
    size_t s_Scanned = 0;
    const uint32_t s_ScanCode = m_Repo.ScanParameters(s_Entries, &s_Overflow, &s_Scanned);

    LogTo(fr::LogTopic::AiDifficulty, "{}: pro.repo: {} entries, {} with a Parameter ({} scanned{}){}, {:.1f} ms",
          p_When, m_Repo.EntryCount(), s_Entries.size(), s_Scanned,
          s_Overflow ? fmt::format(", {} more over the {} limit", s_Overflow, ProRepository::kMaxParamEntries)
                     : std::string(),
          s_ScanCode ? fmt::format("; the scan faulted (exception 0x{:08X}), so only entries before the fault are "
                                   "written",
                                   s_ScanCode)
                     : std::string(),
          MsSince(s_Start));

    struct Counts {
        size_t written = 0;
        size_t notFloat = 0;
        size_t otherParam = 0;
        size_t failed = 0;
        std::map<std::string, size_t> tiers; // written entries by difficulty tier label
        double factor = 0.0;
    };

    std::map<int32_t, Counts> s_Counts;
    m_PatchedScene = m_Mod.Scene();

    for (const RepoParamEntry& s_Entry : s_Entries) {
        const std::optional<int32_t> s_Param = RepoParameterOf(s_Entry);

        if (!s_Param)
            continue;

        const fr::PatchKey s_Key = RepoKey(s_Entry.guid);

        if (!s_Entry.hasValue || !IsWritableRepoKind(s_Entry.kind)) {
            if (fr::ModeFactor(p_Mode, m_RandomizerConfig, p_Seed, m_Mod.Scene(), *s_Param, 1.0)) {
                ++s_Counts[*s_Param].notFloat;
                LogTo(fr::LogTopic::AiDifficulty, "{} pro.repo {}: {}; skipped", ParamLabel(s_Param),
                      fr::FormatGuid(s_Entry.guid),
                      s_Entry.hasValue ? fmt::format("Value is {}, not float32/float64",
                                                     s_Entry.valueType[0] ? s_Entry.valueType : "<unknown type>")
                                       : std::string("no Value key"));
            }

            continue;
        }

        const double s_Current = s_Entry.value;
        const double s_Base = m_RepoPatches.BaseFor(s_Key, *s_Param, s_Current);
        const std::optional<double> s_Factor =
            fr::ModeFactor(p_Mode, m_RandomizerConfig, p_Seed, m_Mod.Scene(), *s_Param, s_Base);

        if (!s_Factor)
            continue;

        Counts& s_Count = s_Counts[*s_Param];
        s_Count.factor = *s_Factor;

        if (const fr::Patch* s_Previous = m_RepoPatches.Find(s_Key); s_Previous && s_Previous->tag != *s_Param) {
            ++s_Count.otherParam;
            LogTo(fr::LogTopic::AiDifficulty, "{} pro.repo {}: entry already patched for {}; skipped",
                  ParamLabel(s_Param), fr::FormatGuid(s_Entry.guid), ParamLabel(static_cast<int32_t>(s_Previous->tag)));
            continue;
        }

        const double s_Value = fr::ScaleRepoValue(s_Base, *s_Factor, s_Entry.kind == RepoValueKind::Float32);

        if (const uint32_t s_Code = m_Repo.Write(s_Entry, s_Value)) {
            ++s_Count.failed;
            Log("{} pro.repo {}: write fault (exception 0x{:08X})", ParamLabel(s_Param), fr::FormatGuid(s_Entry.guid),
                s_Code);
            continue;
        }

        if (s_Base != s_Current) {
            LogTo(fr::LogTopic::AiDifficulty,
                  "{} pro.repo {}: base restored (was written previously): now {:.17g}, base {:.17g}",
                  ParamLabel(s_Param), fr::FormatGuid(s_Entry.guid), s_Current, s_Base);
        }

        m_RepoPatches.Record(s_Key, *s_Param, s_Base, s_Value);
        m_RepoWrites.push_back({s_Entry.guid, *s_Param, s_Entry.kind, s_Base, *s_Factor, s_Value, "written"});
        ++s_Count.written;
        const std::optional<fr::RepoEntryInfo> s_Known = fr::FindRepoEntry(s_Entry.guid);
        ++s_Count.tiers[s_Known ? fr::RepoTierLabel(s_Known->tiers) : "tier unknown"];
    }

    // What Freelancer gets per parameter, as the overlay shows it, plus the unit ("(?)" after a guessed one).
    std::map<int32_t, std::string> s_Freelancer;

    for (const fr::DialSummary& s_Summary : fr::SummarizeDials(DialEntries()))
        s_Freelancer[s_Summary.param] = fr::FreelancerValueText(s_Summary, true);

    Counts s_Total;
    size_t s_Params = 0;

    for (const auto& [s_Param, s_Count] : s_Counts) {
        s_Total.written += s_Count.written;
        s_Total.notFloat += s_Count.notFloat;
        s_Total.otherParam += s_Count.otherParam;
        s_Total.failed += s_Count.failed;
        s_Params += s_Count.written > 0 ? 1 : 0;

        const auto s_Value = s_Freelancer.find(s_Param);
        std::string s_Tiers;

        for (const auto& [s_Tier, s_TierCount] : s_Count.tiers)
            s_Tiers += fmt::format("{}{} {}", s_Tiers.empty() ? "" : ", ", s_Tier, s_TierCount);

        LogTo(fr::LogTopic::AiDifficulty, "pro.repo write: {} ({}) x{:.4f}: Freelancer {}; {} entries{}{}{}{}",
              ParamLabel(s_Param), fr::DialDisplayName(s_Param), s_Count.factor,
              s_Value == s_Freelancer.end() ? std::string("not written") : s_Value->second, s_Count.written,
              s_Tiers.empty() ? std::string() : " (" + s_Tiers + ")",
              s_Count.notFloat ? fmt::format("; {} without a float Value", s_Count.notFloat) : std::string(),
              s_Count.otherParam ? fmt::format("; {} patched for another parameter", s_Count.otherParam)
                                 : std::string(),
              s_Count.failed ? fmt::format("; {} write faults", s_Count.failed) : std::string());
    }

    LogTo(fr::LogTopic::AiDifficulty,
          "{}: pro.repo: {} entries of {} parameters written ({}); {} skipped without a float Value, {} skipped as "
          "patched for another parameter, {} write faults{}",
          p_When, s_Total.written, s_Params, fr::ModeName(p_Mode), s_Total.notFloat, s_Total.otherParam, s_Total.failed,
          s_ScanCode ? " (Parameter scan incomplete)" : "");

    PublishRepoSummary();

    return s_ScanCode == 0 || s_Total.written > 0;
}

void RandomizerParts::PublishRepoSummary() {
    const std::vector<const RepoWrite*> s_Writes = RepoWrites();
    std::set<int32_t> s_Params;

    for (const RepoWrite* s_Write : s_Writes)
        s_Params.insert(s_Write->param);

    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
        p_Snapshot.repoSummary = fmt::format("Difficulty table entries changed: {} ({} values, every difficulty)",
                                             s_Writes.size(), s_Params.size());
    });
}

void RandomizerParts::ApplyFootsteps(const char* p_When) {
    if (m_FootstepsApplied || !m_Mod.IsMission() || !m_SceneSeed)
        return;

    m_FootstepsApplied = m_Footsteps.Apply(m_RandomizerConfig.footsteps, m_RandomizerConfig.off, m_SceneSeed->seed,
                                           m_Mod.Scene(), p_When);
    Contained("footsteps", "showing the rows", [&] {
        PublishRows();

        // Nothing written: the dials' own summary, or none with them off.
        if (!m_Footsteps.Writes().empty())
            PublishRepoSummary();
    });
}

// At scene start after an early apply: the globaldata entities were just
// built from pro.repo, so each entity of a changed parameter should hold its
// linked entry's written value (m_RepositoryId). The footsteps' check runs here
// too, so the Status tab's line counts both. Logs the counts; nothing is written.
void RandomizerParts::CheckEntities(const std::vector<FoundParam>& p_Found) {
    constexpr size_t kMaxDetailLines = 60;

    size_t s_Changed = 0, s_Match = 0, s_Original = 0, s_Other = 0, s_NotPatched = 0, s_OtherParam = 0,
           s_Unreadable = 0, s_Details = 0;
    const int32_t s_Seed = m_SceneSeed ? m_SceneSeed->seed : 0;
    m_EntityValues.clear();

    const auto s_Detail = [&](const std::string& p_Line) {
        if (++s_Details <= kMaxDetailLines)
            LogTo(fr::LogTopic::AiDifficulty, "  scene start check: {}", p_Line);
        else if (s_Details == kMaxDetailLines + 1)
            LogTo(fr::LogTopic::AiDifficulty, "  scene start check: further lines not logged");
    };

    for (const auto& s_Param : p_Found) {
        // A footstep gait: its values for the lines below, its check is the footsteps' (FootstepRepo::CheckEntities).
        if (s_Param.param && s_Param.value && fr::FootstepGaitIndex(*s_Param.param) >= 0) {
            AppendValue(m_EntityValues[*s_Param.param], *s_Param.value);
            continue;
        }

        if (!s_Param.param || !fr::ModeFactor(m_Mode, m_RandomizerConfig, s_Seed, m_Mod.Scene(), *s_Param.param, 1.0))
            continue;

        ++s_Changed;

        if (!s_Param.value || !s_Param.repoId || s_Param.repoId->IsEmpty()) {
            ++s_Unreadable;
            s_Detail(fmt::format("{}: value or m_RepositoryId unreadable or empty", ParamLabel(s_Param.param)));
            continue;
        }

        AppendValue(m_EntityValues[*s_Param.param], *s_Param.value);

        const fr::Patch* s_Patch = m_RepoPatches.Find(RepoKey(*s_Param.repoId));

        // Not written, or written for another parameter: counted in the summary below.
        if (!s_Patch) {
            ++s_NotPatched;
            continue;
        }

        if (s_Patch->tag != *s_Param.param) {
            ++s_OtherParam;
            s_Detail(fmt::format("{} = {:.9g}: linked pro.repo {} was written for {}", ParamLabel(s_Param.param),
                                 *s_Param.value, fr::FormatGuid(*s_Param.repoId),
                                 ParamLabel(static_cast<int32_t>(s_Patch->tag))));
        }

        if (fr::EntityMatchesRepo(*s_Param.value, s_Patch->written)) {
            ++s_Match;
        }
        else if (fr::EntityMatchesRepo(*s_Param.value, s_Patch->original)) {
            ++s_Original;
            s_Detail(fmt::format("{} = {:.9g}: still the original (pro.repo {} written {:.9g}, original {:.9g})",
                                 ParamLabel(s_Param.param), *s_Param.value, fr::FormatGuid(*s_Param.repoId),
                                 s_Patch->written, s_Patch->original));
        }
        else {
            ++s_Other;
            s_Detail(fmt::format("{} = {:.9g}: neither written nor original (pro.repo {} written {:.9g}, original "
                                 "{:.9g})",
                                 ParamLabel(s_Param.param), *s_Param.value, fr::FormatGuid(*s_Param.repoId),
                                 s_Patch->written, s_Patch->original));
        }
    }

    LogTo(fr::LogTopic::AiDifficulty,
          "scene start check: {} difficulty entities of changed parameters: {} hold their pro.repo entry's written "
          "value, {} still hold the original, {} hold another value, {} are linked to an entry that was not written, "
          "{} unreadable{}",
          s_Changed, s_Match, s_Original, s_Other, s_NotPatched, s_Unreadable,
          s_OtherParam ? fmt::format(" ({} linked to an entry written for another parameter)", s_OtherParam)
                       : std::string());

    const std::vector<const RepoWrite*> s_Writes = RepoWrites();

    for (const int32_t s_Param : fr::CheckedParams(m_Mode)) {
        std::string s_Repo;

        for (const RepoWrite* s_Write : s_Writes) {
            if (s_Write->param == s_Param)
                AppendValue(s_Repo, s_Write->written);
        }

        const auto s_It = m_EntityValues.find(s_Param);
        LogTo(fr::LogTopic::AiDifficulty, "scene start check: {}: entities [{}], pro.repo written [{}]",
              ParamLabel(s_Param), s_It == m_EntityValues.end() ? std::string("none found") : s_It->second,
              s_Repo.empty() ? std::string("none") : s_Repo);
    }

    const FootstepCheck s_Steps = m_Footsteps.CheckEntities(p_Found);

    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
        p_Snapshot.entityCheck =
            fmt::format("Level copies at the start: {} of {} have the new value ({} still the game's, {} other).",
                        s_Match + s_Steps.held, s_Changed + s_Steps.entities, s_Original + s_Steps.original,
                        s_Other + s_NotPatched + s_Unreadable + s_Steps.entities - s_Steps.held - s_Steps.original);
    });
}
