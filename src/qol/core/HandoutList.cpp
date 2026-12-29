#include "HandoutList.h"

#include <algorithm>

namespace fr {

void HandoutList::ModCreate(const Guid& id, ListPush push) {
    if (!m_Ended && push == ListPush::Possible)
        m_ModPending.push_back(id);
}

void HandoutList::ModRetract(const Guid& id, ListPush push) {
    if (push == ListPush::Blocked)
        return;

    const auto it = std::find(m_ModPending.begin(), m_ModPending.end(), id);

    if (it != m_ModPending.end())
        m_ModPending.erase(it);
}

HandoutCopy HandoutList::HandedOut(const Guid& id) {
    if (m_Ended)
        return HandoutCopy::AfterEnd;

    ++m_Count;
    m_Empty = false;
    const auto mod = std::find(m_ModPending.begin(), m_ModPending.end(), id);

    if (mod != m_ModPending.end()) {
        m_ModPending.erase(mod);
        return HandoutCopy::ModOwn;
    }

    m_Saved.push_back(id);
    return HandoutCopy::Saved;
}

void HandoutList::Unreadable() {
    if (m_Ended)
        return;

    ++m_Count;
    ++m_Unreadable;
    m_Empty = false;
}

bool HandoutList::End(bool onDone) {
    if (m_Ended)
        return false;

    if (!onDone) {
        m_Empty = m_Count == 0;
        return false;
    }

    m_Ended = true;
    m_ModPending.clear();
    return true;
}

std::string HandoutHealBlock(const HandoutList& list, bool foundLate, bool gameWrote) {
    if (!list.ended())
        return "the hand-out did not finish (no OnDone)";
    if (gameWrote)
        return "the game wrote InventoryItems itself in this scene; its value stands";
    if (foundLate)
        return "\"Inventory items\" was found after the hand-out may have begun (ids may have been missed)";
    if (list.unreadable() > 0)
        return std::to_string(list.unreadable()) + " handed-out id(s) could not be read";
    return {};
}

std::string CompactIds(std::span<const Guid> ids) {
    std::string out;

    for (const Guid& id : ids) {
        if (!out.empty())
            out += ", ";
        out += FormatGuid(id).substr(0, 8);
    }

    return out.empty() ? std::string("none") : out;
}

} // namespace fr
