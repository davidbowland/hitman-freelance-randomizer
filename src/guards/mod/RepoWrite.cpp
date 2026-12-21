#include "RepoWrite.h"

#include "LogTopics.h"
#include "ModLog.h"
#include "ParamNames.h"

#include <string_view>
#include <vector>

std::optional<int32_t> RepoParameterOf(const RepoParamEntry& p_Entry) {
    if (p_Entry.parameterCut)
        return std::nullopt;

    return fr::ParamFromRepoName(std::string_view(p_Entry.parameter));
}

bool IsWritableRepoKind(RepoValueKind p_Kind) {
    return p_Kind == RepoValueKind::Float32 || p_Kind == RepoValueKind::Float64;
}

fr::PatchKey RepoKey(const fr::Guid& p_Guid) {
    return {p_Guid.High(), p_Guid.Low()};
}

RepoReadBack ReadBackWrites(ProRepository& p_Repo, std::span<RepoWrite> p_Writes, const char* p_Label) {
    std::vector<fr::Guid> s_Keys;
    s_Keys.reserve(p_Writes.size());

    for (const RepoWrite& s_Write : p_Writes)
        s_Keys.push_back(s_Write.guid);

    std::vector<RepoLookup> s_Lookups;
    std::string s_Why;
    const bool s_Ready = !s_Keys.empty() && p_Repo.Ready(s_Why);

    if (s_Ready) {
        if (const uint32_t s_Code = p_Repo.Lookup(s_Keys, s_Lookups))
            s_Why = fmt::format("lookup faulted (exception 0x{:08X})", s_Code);
    }

    RepoReadBack s_Result;

    for (size_t i = 0; i < p_Writes.size(); ++i) {
        RepoWrite& s_Write = p_Writes[i];
        const RepoLookup* s_Now = s_Ready && i < s_Lookups.size() ? &s_Lookups[i] : nullptr;

        if (!s_Now || !RepoUnwritableReason(*s_Now).empty()) {
            ++s_Result.unreadable;
            s_Write.status = fmt::format("unreadable: {} ({})", s_Now ? RepoUnwritableReason(*s_Now) : s_Why, p_Label);
        }
        else if (s_Now->value == s_Write.written) {
            ++s_Result.held;
            s_Write.status = fmt::format("held ({})", p_Label);
            continue;
        }
        else {
            ++s_Result.changed;
            s_Write.status = fmt::format("changed (now {:.9g}) ({})", s_Now->value, p_Label);
        }

        LogTo(fr::LogTopic::AiDifficulty, "read-back {}: {} pro.repo {} wrote {:.9g}: {}", p_Label,
              fr::ParamLabel(s_Write.param), fr::FormatGuid(s_Write.guid), s_Write.written, s_Write.status);
    }

    return s_Result;
}
