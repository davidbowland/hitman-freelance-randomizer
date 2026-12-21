#include "FootstepRepo.h"

#include "EntityWalk.h" // FoundParam
#include "LogTopics.h"
#include "ModLog.h"
#include "ParamNames.h"
#include "RepoEntries.h"

#include <Glacier/Enums.h>

#include <chrono>
#include <cstddef>
#include <optional>

namespace {

constexpr std::string_view kTag = "footsteps";

constexpr int32_t kAlwaysEmitFootsteps =
    static_cast<int32_t>(EDifficultyParameter::EDP_AIAudioPerceptionAlwaysEmitFootstepSoundEvents);

std::string TierText(const fr::Guid& p_Guid) {
    const std::optional<fr::RepoEntryInfo> s_Known = fr::FindRepoEntry(p_Guid);
    return s_Known ? fr::RepoTierLabel(s_Known->tiers) : "tier unknown";
}

void Append(std::string& p_Report, const std::string& p_Text) {
    p_Report += (p_Report.empty() ? "" : "; ") + p_Text;
}

} // namespace

bool FootstepRepo::Apply(const fr::FootstepConfig& p_Config, const std::set<int32_t>& p_Off, int32_t p_Seed,
                         std::string_view p_Scene, const char* p_When) noexcept {
    bool s_Done = false;
    Contained(kTag, "writing pro.repo", [&] {
        // Only after a restore that failed (or a scene start with another scene than the one recorded).
        if (!Empty())
            Restore(p_When);

        m_Writes.clear();

        if (!p_Config.on) {
            LogTo(fr::LogTopic::AiDifficulty,
                  "{}: footsteps: off (footsteps = false): every footstep entry stays vanilla", p_When);
            s_Done = true;
            return;
        }

        Pass s_Pass {p_Config, p_Off, p_Seed, p_Scene, {}, {}};
        s_Done = ApplyEntries(s_Pass, p_When);
    });

    // An exception after some gaits were written: they are recorded, so they count as this mission's.
    return s_Done || !m_Writes.empty();
}

bool FootstepRepo::ApplyEntries(Pass& p_Pass, const char* p_When) {
    std::string s_Why;

    if (!m_Repo.Ready(s_Why)) {
        LogTo(fr::LogTopic::AiDifficulty, "{}: footsteps: pro.repo: {}; not written", p_When, s_Why);
        return false;
    }

    const auto s_Start = std::chrono::steady_clock::now();
    std::vector<RepoParamEntry> s_Entries;
    size_t s_Overflow = 0;
    size_t s_Scanned = 0;
    const uint32_t s_ScanCode = m_Repo.ScanParameters(s_Entries, &s_Overflow, &s_Scanned);

    for (const RepoParamEntry& s_Entry : s_Entries) {
        const std::optional<int32_t> s_Param = RepoParameterOf(s_Entry);

        if (!s_Param)
            continue;

        if (*s_Param == kAlwaysEmitFootsteps)
            ApplyAlwaysEmitEntry(s_Entry, p_Pass);
        else if (fr::FootstepGaitIndex(*s_Param) >= 0)
            ApplyGaitEntry(s_Entry, *s_Param, p_Pass);
    }

    const double s_Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count();
    LogTo(fr::LogTopic::AiDifficulty,
          "{}: footsteps: {} pro.repo entries written for {} (seed {}; {} scanned{}{}), "
          "{:.1f} ms",
          p_When, m_Writes.size(), p_Pass.scene, p_Pass.seed, s_Scanned,
          s_Overflow ? fmt::format(", {} more over the {} limit", s_Overflow, ProRepository::kMaxParamEntries)
                     : std::string(),
          s_ScanCode ? fmt::format("; the scan faulted (exception 0x{:08X}), so only entries before the fault are "
                                   "written",
                                   s_ScanCode)
                     : std::string(),
          s_Ms);
    LogReport(p_Pass);

    return s_ScanCode == 0 || !m_Writes.empty();
}

void FootstepRepo::ApplyGaitEntry(const RepoParamEntry& p_Entry, int32_t p_Param, Pass& p_Pass) {
    const fr::FootstepDecision s_Step =
        fr::DecideFootstep(p_Pass.seed, p_Pass.scene, p_Param, p_Pass.config, p_Pass.off);

    if (s_Step.skip != fr::FootstepSkip::None)
        return;

    const fr::PatchKey s_Key = RepoKey(p_Entry.guid);
    const std::string s_Entry = fmt::format("{} ({})", fr::FormatGuid(p_Entry.guid), TierText(p_Entry.guid));
    std::string& s_Report = p_Pass.gaits[p_Param];

    if (!p_Entry.hasValue || !IsWritableRepoKind(p_Entry.kind)) {
        Append(s_Report, s_Entry + ": no float Value, skipped");
        return;
    }

    // The original from memory when the entry still holds an earlier write (a restore that failed).
    const double s_Original = m_Values.BaseFor(s_Key, p_Param, p_Entry.value);
    const double s_Value = fr::ScaleRepoValue(s_Step.base, s_Step.multiplier, p_Entry.kind == RepoValueKind::Float32);

    if (const uint32_t s_Code = m_Repo.Write(p_Entry, s_Value)) {
        Append(s_Report, fmt::format("{}: Value write fault (exception 0x{:08X})", s_Entry, s_Code));
        return;
    }

    m_Values.Record(s_Key, p_Param, s_Original, s_Value);
    // The overlay's row: "0 -> 19.3", the roll as its multiplier.
    m_Writes.push_back({p_Entry.guid, p_Param, p_Entry.kind, s_Original, s_Step.multiplier, s_Value, "written"});

    // The Toggle: without it the range is most likely ignored (Death Awaits sets both).
    Append(s_Report, fmt::format("{}: Value {:.9g} -> {:.9g}, {}", s_Entry, s_Original, s_Value,
                                 p_Entry.hasToggle ? ApplyToggle(p_Entry, p_Param)
                                                   : std::string("no Toggle key (footsteps may stay off)")));
}

// Footsteps.h: vanilla has Value 1 and Toggle true already; the mod makes sure of both.
void FootstepRepo::ApplyAlwaysEmitEntry(const RepoParamEntry& p_Entry, Pass& p_Pass) {
    const std::string s_Before =
        fmt::format("Value {}, Toggle {}", p_Entry.hasValue ? fmt::format("{:.9g}", p_Entry.value) : "none",
                    p_Entry.hasToggle ? (p_Entry.toggle ? "true" : "false") : "none");
    const fr::AlwaysEmitDecision s_Decision = fr::DecideAlwaysEmit(p_Pass.config);

    if (!s_Decision.write) {
        Append(p_Pass.alwaysEmit,
               fmt::format("{}: {}; left as it is ({})", fr::FormatGuid(p_Entry.guid), s_Before, s_Decision.why));
        return;
    }

    const fr::PatchKey s_Key = RepoKey(p_Entry.guid);
    std::string s_Value = "no float Value";

    if (p_Entry.hasValue && IsWritableRepoKind(p_Entry.kind)) {
        const double s_Original = m_Values.BaseFor(s_Key, kAlwaysEmitFootsteps, p_Entry.value);
        const uint32_t s_Code = p_Entry.value == fr::kAlwaysEmitValue ? 0 : m_Repo.Write(p_Entry, fr::kAlwaysEmitValue);

        if (s_Code) {
            s_Value = fmt::format("Value write fault (exception 0x{:08X})", s_Code);
        }
        else {
            m_Values.Record(s_Key, kAlwaysEmitFootsteps, s_Original, fr::kAlwaysEmitValue);
            s_Value = fmt::format("Value {:.9g} -> {:.9g}", s_Original, fr::kAlwaysEmitValue);
        }
    }

    const std::optional<fr::RepoEntryInfo> s_Known = fr::FindRepoEntry(p_Entry.guid);
    Append(p_Pass.alwaysEmit,
           fmt::format("{} ({}): before {}; {}, {}", fr::FormatGuid(p_Entry.guid),
                       s_Known && s_Known->tiers == 0 ? std::string("in no difficulty collection")
                                                      : TierText(p_Entry.guid),
                       s_Before, s_Value,
                       p_Entry.hasToggle ? ApplyToggle(p_Entry, kAlwaysEmitFootsteps) : std::string("no Toggle key")));
}

std::string FootstepRepo::ApplyToggle(const RepoParamEntry& p_Entry, int32_t p_Param) {
    const fr::PatchKey s_Key = RepoKey(p_Entry.guid);
    const double s_Original = m_Toggles.BaseFor(s_Key, p_Param, p_Entry.toggle ? 1.0 : 0.0);

    if (const uint32_t s_Code = p_Entry.toggle ? 0 : m_Repo.WriteToggle(p_Entry, true))
        return fmt::format("Toggle write fault (exception 0x{:08X}; footsteps stay off)", s_Code);

    m_Toggles.Record(s_Key, p_Param, s_Original, 1.0);
    return fmt::format("Toggle {} -> true", s_Original != 0.0);
}

// One line per gait: on (base, roll, the range written, each entry) or why off.
void FootstepRepo::LogReport(const Pass& p_Pass) {
    const fr::FootstepConfig& s_Cfg = p_Pass.config;
    LogTo(fr::LogTopic::AiDifficulty,
          "footsteps: on; {}; vegetation footsteps are not reachable (no pro.repo entry; the game keeps its built-in "
          "vegetation ranges)",
          s_Cfg.vary ? fmt::format("roll sigma {} lean {} x{}..x{} (footsteps' own)", s_Cfg.roll.sigma, s_Cfg.roll.lean,
                                   s_Cfg.roll.clampMin, s_Cfg.roll.clampMax)
                     : std::string("the configured ranges, not rolled"));
    LogTo(fr::LogTopic::AiDifficulty, "footsteps always emit ({}): {}", fr::ParamLabel(kAlwaysEmitFootsteps),
          p_Pass.alwaysEmit.empty() ? std::string("no pro.repo entry found") : p_Pass.alwaysEmit);

    for (const fr::FootstepGait& s_Gait : fr::FootstepGaits()) {
        const fr::FootstepDecision s_Step =
            fr::DecideFootstep(p_Pass.seed, p_Pass.scene, s_Gait.param, s_Cfg, p_Pass.off);

        if (s_Step.skip != fr::FootstepSkip::None) {
            LogTo(fr::LogTopic::AiDifficulty, "footsteps: {} ({}): {}; vanilla (the game's own value)", s_Gait.key,
                  fr::ParamLabel(s_Gait.param),
                  s_Step.skip == fr::FootstepSkip::GaitOff ? fmt::format("footsteps_{} = false", s_Gait.key)
                                                           : std::string(fr::FootstepSkipName(s_Step.skip)));
            continue;
        }

        const std::string s_Note = fr::RollNote({s_Step.multiplier, s_Step.attempts, s_Step.fellBack});
        const auto s_It = p_Pass.gaits.find(s_Gait.param);
        LogTo(fr::LogTopic::AiDifficulty, "footsteps: {} ({}): base {:.9g} m {} -> {:.4g} m{}; entries: {}", s_Gait.key,
              fr::ParamLabel(s_Gait.param), s_Step.base,
              s_Step.rolled ? fmt::format("x{:.4f}", s_Step.multiplier)
                            : std::string(s_Cfg.vary ? "(in off: not rolled)" : "(not rolled)"),
              s_Step.value, s_Note.empty() ? std::string() : " (" + s_Note + ")",
              s_It == p_Pass.gaits.end() ? std::string("none found in pro.repo") : s_It->second);
    }
}

void FootstepRepo::Restore(const char* p_When) noexcept {
    m_Writes.clear();

    if (!Empty())
        Contained(kTag, "restoring pro.repo", [&] { RestoreEntries(p_When); });
}

template <class F>
void FootstepRepo::RestoreOne(fr::PatchBook& p_Book, const fr::PatchKey& p_Key, const char* p_What, double p_Current,
                              RestoreCounts& p_Counts, F&& p_Write) {
    const fr::Patch* s_Found = p_Book.Find(p_Key);

    if (!s_Found)
        return;

    const fr::Patch s_Patch = *s_Found;
    const auto s_Name = [&] {
        return fmt::format("{} ({}) {}", fr::FormatGuid(fr::Guid::FromHalves(p_Key.a, p_Key.b)),
                           fr::ParamLabel(static_cast<int32_t>(s_Patch.tag)), p_What);
    };

    switch (fr::DecideRestore(p_Current, s_Patch)) {
        case fr::RestoreDecision::Restore:
            if (const uint32_t s_Code = p_Write(s_Patch.original)) {
                ++p_Counts.failed;
                Log("footsteps: restore pro.repo {}: write fault (exception 0x{:08X}); kept for the next restore",
                    s_Name(), s_Code);
                return;
            }

            ++p_Counts.restored;
            break;
        case fr::RestoreDecision::AlreadyOriginal: ++p_Counts.already; break;
        case fr::RestoreDecision::ChangedElsewhere:
            ++p_Counts.elsewhere;
            LogTo(
                fr::LogTopic::AiDifficulty,
                "footsteps: restore pro.repo {} is {:.17g} (wrote {:.17g}, original {:.17g}): changed elsewhere, left "
                "alone",
                s_Name(), p_Current, s_Patch.written, s_Patch.original);
            break;
    }

    p_Book.Forget(p_Key);
}

void FootstepRepo::RestoreEntries(const char* p_When) {
    std::string s_Why;

    if (!m_Repo.Ready(s_Why)) {
        Log("footsteps: restore pro.repo ({}): {}; {} values and {} toggles stay patched until the next restore",
            p_When, s_Why, m_Values.Size(), m_Toggles.Size());
        return;
    }

    std::set<fr::PatchKey> s_Patched;

    for (const auto& s_Entry : m_Values.Entries())
        s_Patched.insert(s_Entry.first);

    for (const auto& s_Entry : m_Toggles.Entries())
        s_Patched.insert(s_Entry.first);

    const std::vector<fr::PatchKey> s_Keys(s_Patched.begin(), s_Patched.end());
    std::vector<fr::Guid> s_Guids;
    s_Guids.reserve(s_Keys.size());

    for (const fr::PatchKey& s_Key : s_Keys)
        s_Guids.push_back(fr::Guid::FromHalves(s_Key.a, s_Key.b));

    std::vector<RepoLookup> s_Lookups;

    if (const uint32_t s_Code = m_Repo.Lookup(s_Guids, s_Lookups)) {
        Log("footsteps: restore pro.repo ({}): lookup faulted (exception 0x{:08X}); {} values and {} toggles stay "
            "patched until the next restore",
            p_When, s_Code, m_Values.Size(), m_Toggles.Size());
        return;
    }

    RestoreCounts s_Values;
    RestoreCounts s_Toggles;
    size_t s_Missing = 0;

    for (size_t i = 0; i < s_Keys.size(); ++i) {
        const RepoLookup& s_Lookup = s_Lookups[i];

        if (s_Lookup.hasToggle)
            RestoreOne(m_Toggles, s_Keys[i], "Toggle", s_Lookup.toggle ? 1.0 : 0.0, s_Toggles,
                       [&](double p_Original) { return m_Repo.WriteToggle(s_Lookup, p_Original != 0.0); });
        else
            m_Toggles.Forget(s_Keys[i]);

        if (const std::string s_Reason = RepoUnwritableReason(s_Lookup); s_Reason.empty()) {
            RestoreOne(m_Values, s_Keys[i], "Value", s_Lookup.value, s_Values,
                       [&](double p_Original) { return m_Repo.Write(s_Lookup, p_Original); });
        }
        else if (m_Values.Find(s_Keys[i])) {
            ++s_Missing;
            LogTo(fr::LogTopic::AiDifficulty, "footsteps: restore pro.repo {}: {}; forgotten",
                  fr::FormatGuid(s_Guids[i]), s_Reason);
            m_Values.Forget(s_Keys[i]);
        }
    }

    LogTo(fr::LogTopic::AiDifficulty,
          "footsteps: restore pro.repo ({}): values: {} restored, {} already original, {} changed elsewhere, {} write "
          "faulted; toggles: {} restored, {} already original, {} changed elsewhere, {} write faulted; {} values no "
          "longer writable",
          p_When, s_Values.restored, s_Values.already, s_Values.elsewhere, s_Values.failed, s_Toggles.restored,
          s_Toggles.already, s_Toggles.elsewhere, s_Toggles.failed, s_Missing);
}

// One line: only the entities that don't hold what was written are named.
FootstepCheck FootstepRepo::CheckEntities(const std::vector<FoundParam>& p_Found) const {
    FootstepCheck s_Check;

    if (Empty())
        return s_Check;

    std::set<int32_t> s_Written; // the gaits this mission wrote

    for (const RepoWrite& s_Write : m_Writes)
        s_Written.insert(s_Write.param);

    size_t s_Entities = 0, s_Held = 0, s_ToggleOn = 0, s_NotWritten = 0;
    std::string s_Wrong;

    for (const FoundParam& s_Param : p_Found) {
        if (!s_Param.param || fr::FootstepGaitIndex(*s_Param.param) < 0 || !s_Param.repoId)
            continue;

        ++s_Entities;
        // Counted for the Status tab only when this mission wrote the gait: a restore that failed leaves patches of others.
        const bool s_Counted = s_Written.contains(*s_Param.param);
        s_Check.entities += s_Counted ? 1 : 0;
        const fr::PatchKey s_Key = RepoKey(*s_Param.repoId);
        const fr::Patch* s_Patch = m_Values.Find(s_Key);

        if (!s_Patch) {
            ++s_NotWritten;
            continue;
        }

        const bool s_RangeHeld = s_Param.value && fr::EntityMatchesRepo(*s_Param.value, s_Patch->written);
        const bool s_On = s_Param.toggle && *s_Param.toggle;
        s_Held += s_RangeHeld ? 1 : 0;
        s_ToggleOn += s_On ? 1 : 0;

        if (s_RangeHeld && s_On) {
            s_Check.held += s_Counted ? 1 : 0;
            continue;
        }

        if (s_Counted && !s_RangeHeld && s_Param.value && fr::EntityMatchesRepo(*s_Param.value, s_Patch->original))
            ++s_Check.original;

        s_Wrong +=
            fmt::format("{}{} entity {} ({}) = {} (wrote {:.9g}), toggle {}{}", s_Wrong.empty() ? "" : "; ",
                        fr::ParamLabel(s_Param.param), fr::FormatGuid(*s_Param.repoId), TierText(*s_Param.repoId),
                        s_Param.value ? fmt::format("{:.9g}", *s_Param.value) : std::string("<unreadable>"),
                        s_Patch->written, s_Param.toggle ? (s_On ? "true" : "false") : "<unreadable>",
                        m_Toggles.Find(s_Key) ? "" : " (entry toggle not written)");
    }

    LogTo(fr::LogTopic::AiDifficulty,
          "footsteps check: {} entities, {} hold the written range, {} toggle on, {} entry not written{}", s_Entities,
          s_Held, s_ToggleOn, s_NotWritten,
          s_Wrong.empty() ? std::string()
                          : "; NOT AS WRITTEN (the entity did not take the range or the Toggle): " + s_Wrong);
    return s_Check;
}
