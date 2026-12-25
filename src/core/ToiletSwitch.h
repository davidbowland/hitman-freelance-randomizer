#pragma once

// New York toilet fix (new_york_toilet_fix, on by default): the pure part. The toilet by the second-floor waiting
// lounge has a switch, "Disable sickspot if toilet is occupied by interview applicant", that works the wrong way round:
// poisoned NPCs can use the toilet only while the applicant is in the bathroom. mod/ToiletSwitchFix.h turns it around.
//
// What the game files say (scenario_raccoon.brick):
// - The toilet's m_aValues, which reaches its sick spot's "Enabled", holds one entity: the switch, a
//   ZValueBool_Operation_Signal.
// - The switch's m_aValues holds one entity: a trigger box over the bathroom, whose m_TriggerEntities holds only the
//   applicant. The switch has no m_eEvaluation of its own, so it is ALL: with one input, that input's value. NONE is the
//   opposite.
// - Setting m_eEvaluation makes the engine work the switch's value out again at once and tell its listeners.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace fr {

// scenario_raccoon.brick, and the four entities in it.
inline constexpr uint64_t kWaitingRoomBrickRid = 0x009F'DC60'393C'0DA2ull;
inline constexpr uint64_t kWaitingRoomToiletId = 0x485f'dbb8'd8f6'd205ull;    // Toilet_Modern_A_00
inline constexpr uint64_t kWaitingRoomSwitchId = 0xc78e'78f3'400b'91faull;    // ValueBool_Operation
inline constexpr uint64_t kWaitingRoomTriggerId = 0xc299'9b20'0ff0'b1cbull;   // VolumeTriggerCharacter
inline constexpr uint64_t kWaitingRoomApplicantId = 0x2f19'2e4d'b2ab'9eb4ull; // CHAR_Greedy_Unique_JobApplicant_M_01

// Inside the toilet: its toilet core, that one's sick spot, and the spot's three values (each an m_bValue).
inline constexpr uint64_t kToiletCoreId = 0x9ad2'9698'9f28'5f51ull;
inline constexpr uint64_t kToiletSickSpotId = 0xfe9f'0cca'bc66'bd73ull;
inline constexpr uint64_t kSpotEnabledId = 0xf001'287c'83f5'e146ull;   // "Enabled"
inline constexpr uint64_t kSpotReachableId = 0xb36d'b378'7944'0323ull; // "Reachable"
inline constexpr uint64_t kSpotOpenId = 0xfea6'76e3'852a'358full;      // "Enabled and reachable"

// ZValueBool_Operation_Signal.EEvaluationType.
inline constexpr int32_t kOperationAll = 0;
inline constexpr int32_t kOperationNone = 1;

// Lines in play, at most, in one load.
inline constexpr uint32_t kToiletMaxPlayLines = 100;

// The entities (their addresses) one list property holds, or why it wasn't read.
struct ToiletEntityList {
    std::vector<uintptr_t> entities;
    std::string why; // empty when read
};

// What was found in the brick. An address is 0 when the entity wasn't found.
struct ToiletWiring {
    std::string operationClass;
    uintptr_t operation = 0;
    uintptr_t trigger = 0;
    uintptr_t applicant = 0;
    uintptr_t toilet = 0;
    ToiletEntityList operationInputs; // the switch's m_aValues
    ToiletEntityList toiletInputs;    // the toilet's m_aValues
    ToiletEntityList trackedEntities; // the trigger's m_TriggerEntities
};

// The first thing that isn't as the game files say; empty when all of it is.
std::string ToiletWiringProblem(const ToiletWiring& wiring);

enum class ToiletSwitchAction : uint8_t {
    Fix,          // ALL -> NONE
    KeepFix,      // the mod's NONE, from an earlier level start on the same entities
    AlreadyFixed, // NONE, set by something else
    Restore,      // the setting is off now: the mod's NONE -> ALL
    LeaveOther,   // the setting is off, and something else set NONE
    LeaveGame,    // the setting is off, and the type is the game's
    LeaveUnknown, // neither ALL nor NONE
};

// What to do at a level start. ours: this switch is the one the mod remembers as its own (ToiletFixIsOurs).
ToiletSwitchAction PlanToiletSwitch(bool on, int32_t type, bool ours);

// The type an action writes; empty when it writes nothing.
std::optional<int32_t> ToiletTypeToWrite(ToiletSwitchAction action);

// Whether the switch is the mod's to put back later. typeAfter: the type once the action is done, empty when it can't
// be read.
bool ToiletFixIsOurs(ToiletSwitchAction action, std::optional<int32_t> typeAfter);

// The trigger's value, worked out from the switch's type and value: whether the applicant is in the bathroom.
std::optional<bool> ApplicantInside(int32_t type, std::optional<bool> value);

// The values as read; empty when unread.
struct ToiletValues {
    std::optional<bool> switchOn;
    std::optional<bool> enabled;
    std::optional<bool> reachable;
    std::optional<bool> open; // "Enabled and reachable"
};

// One level start, for its log line.
struct ToiletLoadReport {
    ToiletSwitchAction action = ToiletSwitchAction::LeaveGame;
    int32_t typeBefore = kOperationAll;
    std::optional<int32_t> typeAfter = kOperationAll; // empty when it can't be read back
    ToiletValues before;
    ToiletValues now;         // told after a write as well as before; without a write, only these
    std::string writeFailure; // what the engine's setter reported; empty when it reported none
    std::string unwatched;    // why the toilet can't be watched in play; empty when it is
};

// The log lines, without the tag and the scene.
std::string ToiletLoadText(const ToiletLoadReport& report);
// The toilet opened or closed in play. type: the switch's now, empty when unread. last: no more lines follow this load.
std::string ToiletPlayText(bool open, double seconds, std::optional<int32_t> type, const ToiletValues& values,
                           bool last);

} // namespace fr
