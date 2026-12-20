#include "Entitlements.h"

#include <algorithm>
#include <set>

namespace fr {

const char* EntitledName(Entitled entitled) {
    switch (entitled) {
        case Entitled::Yes: return "entitled";
        case Entitled::No: return "not entitled";
        case Entitled::Unknown: return "entitlement unknown";
    }
    return "?";
}

EntitlementBook::Learned EntitlementBook::Learn(std::string_view entitlement, bool entitled) {
    if (entitlement.empty())
        return Learned::Ignored;

    const auto s_Found = m_Known.find(entitlement);

    if (s_Found == m_Known.end()) {
        m_Known.emplace(std::string(entitlement), entitled);
        return Learned::New;
    }

    if (s_Found->second == entitled || s_Found->second)
        return Learned::Same; // the same, or a false over a true (a true wins)

    s_Found->second = true;
    return Learned::Changed;
}

Entitled EntitlementBook::Of(std::string_view entitlement) const {
    if (entitlement.empty())
        return Entitled::Yes;

    const auto s_Found = m_Known.find(entitlement);

    if (s_Found == m_Known.end())
        return Entitled::Unknown;

    return s_Found->second ? Entitled::Yes : Entitled::No;
}

std::string EntitlementBook::Serialize() const {
    std::string s_Out;

    for (const auto& [s_Name, s_Owned] : m_Known) {
        if (!s_Out.empty())
            s_Out += ',';
        s_Out += s_Name;
        s_Out += s_Owned ? "=1" : "=0";
    }

    return s_Out;
}

EntitlementBook EntitlementBook::Parse(std::string_view text) {
    EntitlementBook s_Book;

    while (!text.empty()) {
        const size_t s_Comma = text.find(',');
        std::string_view s_Entry = text.substr(0, s_Comma);
        text = s_Comma == std::string_view::npos ? std::string_view() : text.substr(s_Comma + 1);

        while (!s_Entry.empty() && (s_Entry.front() == ' ' || s_Entry.front() == '\t'))
            s_Entry.remove_prefix(1);
        while (!s_Entry.empty() && (s_Entry.back() == ' ' || s_Entry.back() == '\t' || s_Entry.back() == '\r'))
            s_Entry.remove_suffix(1);

        const size_t s_Equals = s_Entry.rfind('=');

        if (s_Equals == std::string_view::npos || s_Equals == 0 || s_Equals + 2 != s_Entry.size())
            continue;

        const char s_Value = s_Entry[s_Equals + 1];

        if (s_Value != '0' && s_Value != '1')
            continue;

        s_Book.Learn(s_Entry.substr(0, s_Equals), s_Value == '1');
    }

    return s_Book;
}

std::string DescribeEntitlementBook(const EntitlementBook& book) {
    if (book.empty())
        return "none learned";

    std::string s_Owned;
    std::string s_NotOwned;

    for (const auto& [s_Name, s_Is] : book.Known()) {
        std::string& s_To = s_Is ? s_Owned : s_NotOwned;
        s_To += (s_To.empty() ? "" : ", ") + s_Name;
    }

    return "owned: " + (s_Owned.empty() ? std::string("none") : s_Owned) +
           "; not owned: " + (s_NotOwned.empty() ? std::string("none") : s_NotOwned);
}

Entitled JudgeEntitled(std::string_view entitlement, std::optional<bool> ownFlag, const EntitlementBook& book) {
    if (entitlement.empty())
        return Entitled::Yes;

    if (ownFlag)
        return *ownFlag ? Entitled::Yes : Entitled::No;

    return book.Of(entitlement);
}

std::vector<HandoutCheck> CheckHandoutIds(std::span<const Guid> ids, const std::map<Guid, std::string>& entitlementOf,
                                          const EntitlementBook& book, std::span<const Guid> wall) {
    std::vector<HandoutCheck> s_Out;
    std::set<Guid> s_Seen;

    for (const Guid& s_Id : ids) {
        if (s_Id.IsEmpty() || !s_Seen.insert(s_Id).second)
            continue;

        HandoutCheck s_Check;
        s_Check.id = s_Id;

        if (const auto s_Found = entitlementOf.find(s_Id); s_Found != entitlementOf.end())
            s_Check.entitlement = s_Found->second;

        s_Check.entitled = book.Of(s_Check.entitlement);

        if (s_Check.entitled == Entitled::No)
            s_Check.removal = std::find(wall.begin(), wall.end(), s_Id) != wall.end() ? HandoutRemoval::OnWall
                                                                                      : HandoutRemoval::Unentitled;

        s_Out.push_back(std::move(s_Check));
    }

    return s_Out;
}

std::vector<Guid> HandoutRemovals(std::span<const HandoutCheck> checks) {
    std::vector<Guid> s_Out;

    for (const HandoutCheck& s_Check : checks) {
        if (s_Check.removal == HandoutRemoval::Unentitled)
            s_Out.push_back(s_Check.id);
    }

    return s_Out;
}

void HandoutWatch::Reset() {
    *this = HandoutWatch {};
}

void HandoutWatch::Emitted(const Guid& id) {
    m_Ids.push_back(id);
    m_Landed.push_back(false);
    m_SinceLast = 0.0;
}

void HandoutWatch::Landed(const Guid& id) {
    for (size_t i = 0; i < m_Ids.size(); ++i) {
        if (m_Ids[i] == id && !m_Landed[i]) {
            m_Landed[i] = true;
            return;
        }
    }
}

void HandoutWatch::Done() {
    m_Done = true;
}

void HandoutWatch::Advance(double seconds, bool playing) {
    if (playing && !m_Ids.empty() && !m_Done && seconds > 0)
        m_SinceLast += seconds;
}

std::optional<Guid> HandoutWatch::TakeStall() {
    if (m_StallReported || m_Done || m_Ids.empty() || m_SinceLast < kHandoutStallSeconds)
        return std::nullopt;

    m_StallReported = true;
    return m_Ids.back();
}

size_t HandoutWatch::landed() const {
    return static_cast<size_t>(std::count(m_Landed.begin(), m_Landed.end(), true));
}

std::vector<Guid> HandoutWatch::NotLanded() const {
    std::vector<Guid> s_Out;

    for (size_t i = 0; i < m_Ids.size(); ++i) {
        if (!m_Landed[i])
            s_Out.push_back(m_Ids[i]);
    }

    return s_Out;
}

bool StallMeansUnentitled(std::string_view entitlement, bool landed, bool onWall, const EntitlementBook& book) {
    return !entitlement.empty() && !landed && !onWall && book.Of(entitlement) != Entitled::Yes;
}

std::string DescribeHandout(const HandoutWatch& watch) {
    std::string s_Out =
        std::to_string(watch.emitted()) + " handed out, " + std::to_string(watch.landed()) + " landed (ItemPickedUp), ";

    if (watch.done())
        s_Out += "OnDone";
    else if (watch.stalled())
        s_Out += "NO OnDone: stalled on " + FormatGuid(watch.ids().back());
    else
        s_Out += "no OnDone yet";

    return s_Out;
}

} // namespace fr
