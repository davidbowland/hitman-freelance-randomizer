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

    fr::keywords::HolderTally& s_Tally = p_Out->tally;
    const bool s_Whole = WalkNodes(s_Manager->m_KeywordToHolderMap.m_info, [&s_Tally](const auto& p_Pair) {
        const int s_Keyword = s_Tally.KeywordIndex(p_Pair.first);

        if (s_Keyword < 0)
            return true;

        // Every holder is walked; only the tally's node cap stops it.
        return WalkNodes(p_Pair.second.m_info, [&s_Tally, s_Keyword](const ZEntityRef& p_Holder) {
            return s_Tally.Visit(static_cast<size_t>(s_Keyword), p_Holder.m_pObj);
        });
    });

    if (!s_Whole)
        s_Tally.MarkCapped();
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
