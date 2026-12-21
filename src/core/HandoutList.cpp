#include "HandoutList.h"

#include <algorithm>

namespace fr {

void HandoutList::ModCreate(const Guid& id) {
    if (!m_Done)
        m_ModPending.push_back(id);
}

void HandoutList::ModRetract(const Guid& id) {
    const auto it = std::find(m_ModPending.begin(), m_ModPending.end(), id);

    if (it != m_ModPending.end())
        m_ModPending.erase(it);
}

HandoutCopy HandoutList::HandedOut(const Guid& id) {
    if (m_Done)
        return HandoutCopy::AfterEnd;

    ++m_Count;
    const auto mod = std::find(m_ModPending.begin(), m_ModPending.end(), id);

    if (mod != m_ModPending.end()) {
        m_ModPending.erase(mod);
        return HandoutCopy::ModOwn;
    }

    m_Saved.push_back(id);
    return HandoutCopy::Saved;
}

bool HandoutList::End(bool onDone) {
    if (m_Done || (!onDone && m_Count > 0))
        return false;

    m_Done = true;
    m_ModPending.clear();
    return true;
}

std::string HandoutHealBlock(bool done, size_t unreadable, bool foundLate, bool gameWrote) {
    if (gameWrote)
        return "the game wrote InventoryItems itself in this scene; its value stands";
    if (foundLate)
        return "\"Inventory items\" was found after the hand-out may have begun (ids may have been missed)";
    if (!done)
        return "the hand-out did not finish (no OnDone)";
    if (unreadable > 0)
        return std::to_string(unreadable) + " handed-out id(s) could not be read";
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
