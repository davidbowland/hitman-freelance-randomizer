// The keyword names and holders reads (see KeywordReads.h); the guard pattern is in Guard.h.

#include "KeywordReads.h"

#include <Globals.h>

namespace {

__declspec(noinline) void KeywordNamesOf(KeywordNamesOut* p_Out) {
    const ZGameKeywordManager* s_Manager = Globals::GameKeywordManager;

    if (!s_Manager) {
        p_Out->noManager = true;
        return;
    }

    p_Out->counter = static_cast<uint32_t>(s_Manager->m_nKeywordIDCounter);
    p_Out->size = s_Manager->m_KeywordIDtoStringMap.m_nSize;
    p_Out->capped = !WalkNodes(s_Manager->m_KeywordIDtoStringMap.m_info, [p_Out](const auto& p_Pair) {
        if (p_Out->count >= kMaxKeywordNames) {
            p_Out->capped = true;
            return;
        }

        KeywordNamesOut::Entry& s_Entry = p_Out->entries[p_Out->count++];
        s_Entry.id = p_Pair.first;
        s_Entry.text[0] = '\0';
        CopyZStringText(p_Pair.second, s_Entry.text, sizeof(s_Entry.text));
    }) || p_Out->capped;
}

__declspec(noinline) void KeywordHoldersOf(KeywordHoldersOut* p_Out) {
    const ZGameKeywordManager* s_Manager = Globals::GameKeywordManager;

    if (!s_Manager) {
        p_Out->noManager = true;
        return;
    }

    const size_t s_Ids = std::min(p_Out->idCount, kMaxHolderKeywords);
    p_Out->capped = !WalkNodes(s_Manager->m_KeywordToHolderMap.m_info, [p_Out, s_Ids](const auto& p_Pair) {
        for (size_t i = 0; i < s_Ids; ++i) {
            if (p_Out->ids[i] != p_Pair.first)
                continue;

            const bool s_Whole = WalkNodes(p_Pair.second.m_info, [p_Out, i](const ZEntityRef& p_Holder) {
                if (p_Out->counts[i] < kMaxHoldersPerKeyword)
                    p_Out->holders[i][p_Out->counts[i]] = p_Holder.m_pObj;

                ++p_Out->counts[i];
            });

            // A holder set cut short (implausible buckets, too many nodes) cuts the read short too.
            if (!s_Whole)
                p_Out->capped = true;
        }
    }) || p_Out->capped;
}

} // namespace

DWORD SafeKeywordNames(KeywordNamesOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        KeywordNamesOf(p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

DWORD SafeKeywordHolders(KeywordHoldersOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        KeywordHoldersOf(p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}
