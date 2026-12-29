#pragma once

// What the AI difficulty dials (the Randomizer's RepoPatch.cpp) and the footsteps (FootstepRepo) share about pro.repo's
// difficulty entries: the known parameter an entry names, its key in a PatchBook, and the record of one write with
// its read-back. Game thread.

#include "Guid.h"
#include "PatchBook.h"
#include "Repository.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

// One pro.repo entry written because its "Parameter" names a parameter the
// mod changes (every such entry, before the scene's entities are built).
struct RepoWrite {
    fr::Guid guid;
    int32_t param;
    RepoValueKind kind;
    double base;
    double multiplier;
    double written;
    std::string status; // "written", then the read-back result
};

// The known parameter a scanned entry names, or empty (also when the scan's copy of
// the text was cut). pro.repo itself cuts names at 63 characters; those match
// the one enumerator that starts with the text (fr::ParamFromRepoName).
std::optional<int32_t> RepoParameterOf(const RepoParamEntry& p_Entry);

// A float32 or float64 Value: the kinds the mod writes.
bool IsWritableRepoKind(RepoValueKind p_Kind);

fr::PatchKey RepoKey(const fr::Guid& p_Guid);

struct RepoReadBack {
    size_t held = 0;
    size_t changed = 0;
    size_t unreadable = 0;
};

// Reads every written entry again, in one lookup pass, and updates its status ("held (5 s)"); an entry that doesn't
// hold what was written is logged. p_Label: when, for the statuses and the log ("5 s").
RepoReadBack ReadBackWrites(ProRepository& p_Repo, std::span<RepoWrite> p_Writes, const char* p_Label);
