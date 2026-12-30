#include "SuspectTells.h"

#include "TextNoCase.h"

namespace fr::tells {

namespace {

constexpr std::string_view kTargetPrefix = "EVERGREEN_TARGET_";

// The game's numbering of its bytes.
constexpr int8_t kUnknown = -1;
constexpr int8_t kNoMeeting = 3;
constexpr std::array<Act, 3> kAgendas {Act::Handover, Act::Business, Act::Secret};
constexpr std::array<Act, 7> kTells {Act::Smoker,  Act::Allergic, Act::SweetTooth, Act::Bookworm,
                                     Act::Nervous, Act::Thirsty,  Act::Hungry};

constexpr size_t kFirstLook = 3; // the looks' place in the bytes

static_assert(kFirstLook + fr::looks::kClueRows == 7, "ParseRows takes three acts, then a look per clue row");

bool ValidTarget(int p_Target) {
    return p_Target >= 1 && p_Target <= kTargetCount;
}

bool InRange(int8_t p_Byte, int8_t p_Last) {
    return p_Byte >= kUnknown && p_Byte <= p_Last;
}

} // namespace

std::optional<int> TargetNumber(std::string_view p_Keyword) {
    if (p_Keyword.size() != kTargetPrefix.size() + 2 || !StartsWithNoCase(p_Keyword, kTargetPrefix))
        return std::nullopt;

    const char s_Tens = p_Keyword[kTargetPrefix.size()];
    const char s_Ones = p_Keyword[kTargetPrefix.size() + 1];

    if (s_Tens < '0' || s_Tens > '9' || s_Ones < '0' || s_Ones > '9')
        return std::nullopt;

    const int s_Number = (s_Tens - '0') * 10 + (s_Ones - '0');
    return ValidTarget(s_Number) ? std::optional(s_Number) : std::nullopt;
}

std::optional<Rows> ParseRows(const std::array<int8_t, 7>& p_Bytes, std::span<const Look> p_Clues) {
    if (p_Clues.size() != fr::looks::kClueRows)
        return std::nullopt;

    for (size_t i = 0; i < p_Clues.size(); ++i) {
        if (p_Bytes[kFirstLook + i] != static_cast<int8_t>(p_Clues[i]))
            return std::nullopt;
    }

    const int8_t s_Agenda = p_Bytes[0];
    const int8_t s_TellA = p_Bytes[1];
    const int8_t s_TellB = p_Bytes[2];
    constexpr int8_t kLastTell = static_cast<int8_t>(kTells.size() - 1);

    if (!InRange(s_Agenda, kNoMeeting) || !InRange(s_TellA, kLastTell) || !InRange(s_TellB, kLastTell))
        return std::nullopt;

    if (s_TellA != kUnknown && s_TellA == s_TellB)
        return std::nullopt;

    Rows s_Rows {};

    if (s_Agenda != kUnknown && s_Agenda != kNoMeeting)
        s_Rows.acts[0] = kAgendas[static_cast<size_t>(s_Agenda)];

    if (s_TellA != kUnknown)
        s_Rows.acts[1] = kTells[static_cast<size_t>(s_TellA)];

    if (s_TellB != kUnknown)
        s_Rows.acts[2] = kTells[static_cast<size_t>(s_TellB)];

    return s_Rows;
}

bool Notes::Add(int p_Target, Act p_Act) {
    if (!ValidTarget(p_Target))
        return false;

    ActSet& s_Acts = m_Acts[static_cast<size_t>(p_Target - 1)];

    if (s_Acts.Has(p_Act))
        return false;

    s_Acts.Add(p_Act);
    return true;
}

ActSet Notes::Of(int p_Target) const {
    return ValidTarget(p_Target) ? m_Acts[static_cast<size_t>(p_Target - 1)] : ActSet {};
}

ActSet Earn(Notes& p_Notes, const Viewing& p_Viewing, const ActSet& p_Performing) {
    ActSet s_New;

    if (!p_Viewing.alive || !p_Viewing.target)
        return s_New;

    for (size_t i = 0; i < kActCount; ++i) {
        const Act s_Act = static_cast<Act>(i);

        if (p_Performing.Has(s_Act) && p_Notes.Add(*p_Viewing.target, s_Act))
            s_New.Add(s_Act);
    }

    return s_New;
}

std::array<bool, 3> RowChecks(const Rows& p_Rows, const ActSet& p_Seen) {
    std::array<bool, 3> s_Checks {};

    for (size_t i = 0; i < s_Checks.size(); ++i)
        s_Checks[i] = p_Rows.acts[i] && p_Seen.Has(*p_Rows.acts[i]);

    return s_Checks;
}

std::array<bool, 3> ShownChecks(const fr::looks::PickResult& p_Pick, std::span<const std::array<bool, 3>> p_Checks) {
    if (p_Pick.pick == fr::looks::Pick::Sole && p_Pick.index && *p_Pick.index < p_Checks.size())
        return p_Checks[*p_Pick.index];

    if (p_Pick.pick != fr::looks::Pick::TwoOrMore)
        return {};

    std::array<bool, 3> s_Shared {true, true, true};

    for (size_t i = 0; i < p_Checks.size() && i < p_Pick.maybeSeen.size(); ++i) {
        for (size_t r = 0; p_Pick.maybeSeen[i] && r < s_Shared.size(); ++r)
            s_Shared[r] = s_Shared[r] && p_Checks[i][r];
    }

    return s_Shared;
}

std::string_view ActName(Act p_Act) {
    switch (p_Act) {
        case Act::Smoker: return "Smoker";
        case Act::Allergic: return "Allergic";
        case Act::SweetTooth: return "Sweet Tooth";
        case Act::Bookworm: return "Bookworm";
        case Act::Nervous: return "Nervous";
        case Act::Thirsty: return "Dehydrated";
        case Act::Hungry: return "Foodie";
        case Act::Handover: return "Handover";
        case Act::Business: return "Business Meeting";
        case Act::Secret: return "Secret Meeting";
    }

    return "?";
}

} // namespace fr::tells
