#pragma once

// The timed prestige objectives' limits: what each one is and why, and how to write it into the objective's state
// machine in the contract. The game takes the limits from the contract as it loads the mission.

#include "MissionTimes.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// --- The contract's JSON ---

// A JSON value. An object's keys[i] names items[i], so a child's index is the same in the engine's own object.
struct JsonNode {
    enum class Kind : uint8_t { Null, Bool, Number, String, Array, Object, Other };

    Kind kind = Kind::Null;
    bool boolean = false;
    double number = 0.0;
    std::string text; // String; Other: the engine's type name
    std::vector<std::string> keys;
    std::vector<JsonNode> items;

    bool operator==(const JsonNode&) const = default;

    static JsonNode Of(double value);
    static JsonNode Of(std::string_view value);
    static JsonNode Array(std::vector<JsonNode> items);
    JsonNode& Add(std::string_view key, JsonNode value); // makes this an object; returns *this
};

using JsonPath = std::vector<size_t>; // child indexes, from the root

struct JsonEdit {
    JsonPath path;       // from the objective
    JsonNode value;      // replaces what is there
    JsonPath numberLike; // a number whose engine type the value's numbers take
};

// False when a path leads nowhere.
bool ApplyEdits(JsonNode& node, const std::vector<JsonEdit>& edits);

// --- The objectives and their settings ---

struct TimedObjective {
    std::string_view id;
    int number;     // OptinPayoutObjective
    bool perTarget; // Time Trial: one limit for the mission, by its targets; the others: a countdown that resets
    std::string_view name;
    std::string_view activateEvent; // the game's event when the objective starts, in the safehouse too
};

std::span<const TimedObjective> TimedObjectiveList();
// Ignores case; null for any other id.
const TimedObjective* FindTimedObjective(std::string_view id);
// By its OptinPayoutObjective; null for any other number.
const TimedObjective* TimedObjectiveByNumber(int number);

// Whole seconds, and a percent.
struct TimedSettings {
    bool on = true; // false: every objective keeps the game's own limit
    int trialBase = 120;
    int trialPerTarget = 120;
    bool pace = true;
    int pacePercent = 90;
    int getDisguises = 240;
    int hideAndSeek = 180;
    int silentTakedown = 240;
    int pacifySuspects = 270;
};

// Each in its row's range; when both of Time Trial's times are 0, the time per target becomes 0:15.
TimedSettings ClampTimedSettings(TimedSettings settings);

// --- The limits ---

constexpr int kLeastLimit = 15;     // s
constexpr int kTrialMaxTargets = 8; // Time Trial has a limit for each count up to this; more targets get the last

enum class LimitSource : uint8_t {
    SetTime,
    SetTimeNoWins,   // the pace is on, but there is no win with this objective on this map yet
    SetTimeShowdown, // the pace is on, but this objective never uses it in showdowns
    Pace,
    PaceAndSetGap, // Time Trial: no gap between deaths is known on this map: the time per target stands in
};

struct TimedLimit {
    int seconds = 0; // what the countdown starts at
    LimitSource source = LimitSource::SetTime;
    int before = 0;          // the set time, or the percent of the usual one, before the random change
    int usual = 0;           // the pace: the usual time, or a reset objective's usual longest wait, rounded
    int percent = 0;         // the pace's percent of the usual time; 0 for a set time
    std::optional<int> roll; // the random change; empty: none
    bool floored = false;    // raised to kLeastLimit
};

// Time Trial: one limit for each count from 1 to kTrialMaxTargets, as the count isn't known when the contract is
// fetched. The others: one. settings: clamped. roll: the random change in seconds, empty for none.
std::vector<TimedLimit> LimitsFor(const TimedObjective& objective, const TimedSettings& settings, const MapPace& pace,
                                  std::optional<int> roll);

// The line under the time per target: Time Trial's set times for 1 to 4 targets, whatever the pace is set to. settings:
// clamped. random: the most the Randomizer adds or removes, 0 for no random change. Says so when that could take one of
// them below kLeastLimit.
std::string SetTimesText(TimedSettings settings, int random = 0);

struct TimedPlan {
    std::vector<JsonEdit> edits; // empty: leave the objective as it is
    std::string problem;         // why there are none
};

// The edits that give the objective LimitsFor's limits. None when its state machine isn't the expected one, which
// includes a Time Trial that was rewritten already; writing a reset time again only sets it again.
TimedPlan PlanTimedRewrite(const TimedObjective& objective, const JsonNode& node, std::span<const TimedLimit> limits);

// The status line, in the Randomizer's Status tab and Personalized Timers' Settings tab. limits: LimitsFor's, or empty
// when the objective kept the game's own. targets: the mission's, empty until the game has sent them.
std::string TimedStatusText(const TimedObjective& objective, std::span<const TimedLimit> limits,
                            std::optional<int> targets);

} // namespace fr
