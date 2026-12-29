#pragma once

// New York toilet fix (new_york_toilet_fix, on by default): the pure part; qol/mod/ToiletSwitchFix.h does the rest. The
// toilet by the second-floor waiting lounge has a switch, "Disable sickspot if toilet is occupied by interview
// applicant", that works backward: poisoned NPCs can use the toilet only while the applicant is in the bathroom.
//
// In scenario_raccoon.brick the switch is a ZValueBool_Operation_Signal whose one input is a trigger box over the
// bathroom that only the applicant sets off. Its m_eEvaluation is ALL, so its value is the trigger's; NONE is the
// opposite.

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace fr {

inline constexpr uint64_t kNewYorkScenarioBrickRid = 0x009F'DC60'393C'0DA2ull; // scenario_raccoon.brick
inline constexpr uint64_t kToiletSwitchId = 0xc78e'78f3'400b'91faull;
inline constexpr uint64_t kApplicantInBathroomTriggerId = 0xc299'9b20'0ff0'b1cbull;

// ZValueBool_Operation_Signal.EEvaluationType.
inline constexpr int32_t kOperationAll = 0;
inline constexpr int32_t kOperationNone = 1;

// Whether the switch is as the game files say. inputs, trigger: entity addresses, 0 for one that wasn't found.
inline bool ToiletSwitchAsExpected(std::string_view className, const std::vector<uintptr_t>& inputs,
                                   uintptr_t trigger) {
    return className == "ZValueBool_Operation_Signal" && trigger && inputs.size() == 1 && inputs.front() == trigger;
}

// The type to write: NONE with the setting on, the game's ALL with it off. Empty when the switch has it already, or has
// a type that is neither.
inline std::optional<int32_t> ToiletSwitchTypeToWrite(bool on, int32_t type) {
    if (type != kOperationAll && type != kOperationNone)
        return std::nullopt;

    const int32_t wanted = on ? kOperationNone : kOperationAll;
    return type == wanted ? std::nullopt : std::optional(wanted);
}

} // namespace fr
