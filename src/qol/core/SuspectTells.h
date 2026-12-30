#pragma once

// Suspect tell checks (setting suspect_look_marks; src/qol/mod/SuspectTells.h): the pure part. In a showdown the camera
// lists the leader's agenda and two tells left of the reticle; a row gets a check once the player has seen the suspect
// in the reticle do it through the camera; with several suspects there, once each of them was seen doing it. Here: a
// suspect's target number, the camera's rows, which acts each suspect was seen doing, and which rows get a check.

#include "SuspectLooks.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace fr::tells {

using fr::looks::Look;

// What a suspect can be seen doing: the seven tells in the game's order, then the three agendas in the game's order.
enum class Act : uint8_t {
    Smoker,
    Allergic,
    SweetTooth,
    Bookworm,
    Nervous,
    Thirsty,
    Hungry,
    Handover,
    Business,
    Secret,
};

inline constexpr size_t kActCount = 10;

// A set of acts; each act at most once.
class ActSet {
public:
    void Add(Act p_Act) { m_Bits = static_cast<uint16_t>(m_Bits | Bit(p_Act)); }
    bool Has(Act p_Act) const { return (m_Bits & Bit(p_Act)) != 0; }
    bool operator==(const ActSet&) const = default;

private:
    static constexpr uint16_t Bit(Act p_Act) { return static_cast<uint16_t>(1u << static_cast<unsigned>(p_Act)); }

    uint16_t m_Bits = 0;
};

// Target numbers run from 1 to this.
inline constexpr int kTargetCount = 12;

// The target number a keyword names: EVERGREEN_TARGET_01 to EVERGREEN_TARGET_12, in any case. Any other names none.
std::optional<int> TargetNumber(std::string_view p_Keyword);

// The camera's three left rows, top to bottom: agenda, tell A, tell B. None: a row not revealed yet, or no meeting.
struct Rows {
    std::array<std::optional<Act>, 3> acts;
};

// The rows from the game's bytes: agenda, tell A, tell B, then four looks; -1 is unknown.
// - agenda: 0 Handover, 1 Business, 2 Secret, 3 no meeting;
// - tell: 0 Smoker, 1 Allergic, 2 SweetTooth, 3 Bookworm, 4 Nervous, 5 Thirsty, 6 Hungry;
// - look: the fr::looks::Look value.
// None when the bytes are not to be trusted (a game update may move them): the looks are not exactly p_Clues in order,
// an agenda or tell is out of range, or both tells are known and equal.
std::optional<Rows> ParseRows(const std::array<int8_t, 7>& p_Bytes, std::span<const Look> p_Clues);

// Which acts each suspect was seen doing this showdown, by target number.
class Notes {
public:
    // Whether the act is new for the target. A number outside 1 to kTargetCount is ignored.
    bool Add(int p_Target, Act p_Act);

    // Empty for a number outside 1 to kTargetCount.
    ActSet Of(int p_Target) const;

private:
    std::array<ActSet, kTargetCount> m_Acts {};
};

// What the earning rule needs to know of a suspect in confirmed plain view (fr::looks::PickResult::confirmed).
struct Viewing {
    bool alive;                // neither dead nor knocked out
    std::optional<int> target; // its target number
};

// Notes the acts the suspect is performing, listed by the camera or not, when it is alive and has a target
// number; else none. Returns the new ones.
ActSet Earn(Notes& p_Notes, const Viewing& p_Viewing, const ActSet& p_Performing);

// One suspect's checks: the rows that hold an act in p_Seen.
std::array<bool, 3> RowChecks(const Rows& p_Rows, const ActSet& p_Seen);

// Which rows' checks are drawn for what the reticle shows; p_Checks[i]: RowChecks of the pick's suspect i. With one
// suspect picked, its own. With two or more, only those true for every one that may be seen, as the player may mean any
// of them. Else none.
std::array<bool, 3> ShownChecks(const fr::looks::PickResult& p_Pick, std::span<const std::array<bool, 3>> p_Checks);

// For the log, in the camera's words: Hungry is "Foodie", Thirsty is "Dehydrated".
std::string_view ActName(Act p_Act);

} // namespace fr::tells
