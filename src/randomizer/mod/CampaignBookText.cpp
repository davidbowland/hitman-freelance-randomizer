// The campaign books' text (see CampaignBookText.h: not confirmed in the game).
// Every engine read and write is guarded (Guard.h, EntityWalk.h).

#include "CampaignBookText.h"

#include "ClientReqs.h" // fr::CampaignTypeNameForIndex
#include "EngineText.h"
#include "EntityWalk.h" // LocateProperty, ReadEngineBytes
#include "Guard.h"
#include "LogTopics.h"
#include "ModLog.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace {

constexpr std::string_view kTag = "client reqs: books";
constexpr const char* kSectorClass = "ZEvergreenCrimeSectorDefinition";
constexpr std::string_view kBoolName = "m_HasAllBonusRequirements";
// The bool as stored: a byte, since any other value must be seen as such.
constexpr uint8_t kFalse = 0;
constexpr uint8_t kTrue = 1;

} // namespace

void CampaignBookText::Show(std::span<const CampaignBook> p_Books) {
    Restore("before new text");

    // Restore dropped every swap, so each one below has its room: recording it can't throw.
    m_Swaps.reserve(p_Books.size());
    std::string s_Set;

    for (const CampaignBook& s_Book : p_Books) {
        if (s_Book.type == fr::kSickGamesType)
            continue;

        const std::string_view s_Name = fr::CampaignTypeNameForIndex(s_Book.type);
        const size_t s_Before = m_Swaps.size();
        const std::string s_Why = ShowBook(s_Book);

        if (!s_Why.empty())
            LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: {} left as the game has it: {}", s_Name, s_Why);
        else if (m_Swaps.size() > s_Before)
            s_Set += fmt::format("{}{}", s_Set.empty() ? "" : ", ", s_Name);
    }

    if (!s_Set.empty())
        LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: {} set to true: {}", kBoolName, s_Set);
}

std::string CampaignBookText::ShowBook(const CampaignBook& p_Book) {
    const PropertyLocation s_Location = LocateProperty(p_Book.sector, kBoolName);

    switch (s_Location.status) {
        case PropertyLocation::Status::Ok: break;
        case PropertyLocation::Status::Missing: return fmt::format("no {}", kBoolName);
        case PropertyLocation::Status::HasGetter: return fmt::format("{} has a getter", kBoolName);
        case PropertyLocation::Status::Fault: return fmt::format("{} {}", kBoolName, FaultText(s_Location.faultCode));
    }

    uint8_t s_Now = kFalse;

    if (s_Location.isArray || s_Location.typeSize != sizeof(s_Now))
        return fmt::format("{} is not a bool (size {})", kBoolName, s_Location.typeSize);

    if (const uint32_t s_Code = ReadEngineBytes(s_Location.address, &s_Now, sizeof(s_Now)))
        return fmt::format("{} {}", kBoolName, FaultText(s_Code));

    if (s_Now == kTrue)
        return {};

    if (s_Now != kFalse)
        return fmt::format("{} reads {}", kBoolName, s_Now);

    // Recorded before the write, so nothing thrown after it can lose it.
    m_Swaps.push_back({p_Book.type, p_Book.sector, p_Book.sectorId, s_Location.address});

    const uint32_t s_WriteCode = WriteEngineBytes(s_Location.address, &kTrue, sizeof(kTrue));
    const uint32_t s_ReadCode = ReadEngineBytes(s_Location.address, &s_Now, sizeof(s_Now));

    if (!s_WriteCode && !s_ReadCode && s_Now == kTrue)
        return {};

    // Where even this faults, the swap stays recorded for the next Restore.
    const uint32_t s_BackCode = WriteEngineBytes(s_Location.address, &kFalse, sizeof(kFalse));

    if (!s_BackCode)
        m_Swaps.pop_back();

    return fmt::format("writing {} {}{}", kBoolName,
                       s_WriteCode  ? FaultText(s_WriteCode)
                       : s_ReadCode ? "could not be checked: " + FaultText(s_ReadCode)
                                    : std::string("did not take"),
                       s_BackCode ? "; putting the game's back " + FaultText(s_BackCode) : std::string());
}

void CampaignBookText::Restore(const char* p_When) noexcept {
    if (m_Swaps.empty())
        return;

    size_t s_Back = 0;

    for (const Swap& s_Swap : m_Swaps) {
        // Nothing here allocates before the write, so no exception can leave the mod's value in.
        EntityClassCheck s_Check {};
        uint8_t s_Now = kFalse;
        const bool s_Same = !CheckEntityClass(s_Swap.sector, kSectorClass, &s_Check) && s_Check.matches &&
                            s_Check.id == s_Swap.sectorId;
        const uint32_t s_ReadCode = s_Same ? ReadEngineBytes(s_Swap.address, &s_Now, sizeof(s_Now)) : 0;
        const bool s_Restorable = s_Same && !s_ReadCode && s_Now == kTrue;
        const uint32_t s_Code = s_Restorable ? WriteEngineBytes(s_Swap.address, &kFalse, sizeof(kFalse)) : 0;

        if (s_Restorable && !s_Code) {
            ++s_Back;
            continue;
        }

        Contained(kTag, "logging a restore", [&] {
            LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: {}'s {} not put back ({}): {}",
                  fr::CampaignTypeNameForIndex(s_Swap.type), kBoolName, p_When,
                  s_Restorable ? "the write " + FaultText(s_Code)
                  : !s_Same    ? std::string("its crime sector is gone")
                  : s_ReadCode ? "the read " + FaultText(s_ReadCode)
                               : fmt::format("it reads {} now", s_Now));
        });
    }

    m_Swaps.clear();
    Contained(kTag, "logging a restore", [&] {
        LogTo(fr::LogTopic::CommonObjectives, "client reqs: books: {} put back for {} books ({})", kBoolName, s_Back,
              p_When);
    });
}

void CampaignBookText::Forget() noexcept {
    m_Swaps.clear();
}
