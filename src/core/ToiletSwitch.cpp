#include "ToiletSwitch.h"

#include <array>
#include <cmath>
#include <string_view>

namespace fr {

namespace {

constexpr std::string_view kSwitchClass = "ZValueBool_Operation_Signal";

// Why a list isn't just the wanted entity; empty when it is.
std::string ListProblem(const ToiletEntityList& list, std::string_view name, uintptr_t wanted,
                        std::string_view wantedName) {
    const std::string start(name);

    if (!list.why.empty())
        return start + " can't be read (" + list.why + ")";

    if (list.entities.empty())
        return start + " are empty, without " + std::string(wantedName);

    if (list.entities.size() > 1)
        return start + " are " + std::to_string(list.entities.size()) + " entities, not only " +
               std::string(wantedName);

    if (list.entities.front() != wanted)
        return start + " hold another entity, not " + std::string(wantedName);

    return {};
}

std::string TypeText(std::optional<int32_t> type) {
    if (!type)
        return "?";

    if (*type == kOperationAll)
        return "ALL";

    if (*type == kOperationNone)
        return "NONE";

    return std::to_string(*type);
}

std::string YesNo(std::optional<bool> value) {
    return value ? (*value ? "yes" : "no") : "?";
}

std::string SwitchAndSpotText(const ToiletValues& values) {
    return std::string("switch ") + (values.switchOn ? (*values.switchOn ? "on" : "off") : "?") + ", enabled " +
           YesNo(values.enabled) + ", reachable " + YesNo(values.reachable);
}

std::string ValuesText(const ToiletValues& values) {
    return SwitchAndSpotText(values) + ", open " + YesNo(values.open);
}

std::string ApplicantText(std::optional<bool> inside) {
    return "applicant in the bathroom: " + YesNo(inside);
}

// What was done, for an action that writes nothing.
std::string_view LeftText(ToiletSwitchAction action) {
    switch (action) {
        case ToiletSwitchAction::KeepFix: return "the switch is still fixed";
        case ToiletSwitchAction::AlreadyFixed: return "something else fixed the switch already; nothing changed";
        case ToiletSwitchAction::LeaveOther: return "setting off, but something else changed the switch; nothing changed";
        case ToiletSwitchAction::LeaveGame: return "setting off; the game's switch left as it is";
        case ToiletSwitchAction::LeaveUnknown: return "the switch has a type the mod doesn't know; nothing changed";
        case ToiletSwitchAction::Fix:
        case ToiletSwitchAction::Restore: break; // these write
    }

    return "?";
}

// What a write did, with the types, and what went wrong.
std::string WriteText(const ToiletLoadReport& report, int32_t written) {
    const bool fix = report.action == ToiletSwitchAction::Fix;
    const std::string types = " (type " + TypeText(report.typeBefore) + " -> " + TypeText(report.typeAfter) + ")";
    const bool took = report.typeAfter == written;
    std::string text;

    if (took)
        text = (fix ? "fixed the switch" : "put the game's switch back") + types;
    else if (!report.typeAfter)
        text = (fix ? "tried to fix the switch" : "tried to put the game's switch back") + types +
               ", but its type can't be read back";
    else
        text = (fix ? "couldn't fix the switch" : "couldn't put the game's switch back") + types;

    if (!report.writeFailure.empty())
        text += ", the write: " + report.writeFailure;
    else if (report.typeAfter && !took)
        text += ", the write didn't take";

    // With one input, the other type always means the other value.
    if (took && report.before.switchOn && report.now.switchOn && *report.before.switchOn == *report.now.switchOn)
        text += ", but its value didn't turn over";

    return text;
}

} // namespace

std::string ToiletWiringProblem(const ToiletWiring& wiring) {
    struct Entity {
        uintptr_t address;
        std::string_view name;
    };

    for (const Entity& entity :
         std::array {Entity {wiring.operation, "the switch"}, Entity {wiring.trigger, "the bathroom's trigger"},
                     Entity {wiring.applicant, "the job applicant"}, Entity {wiring.toilet, "the toilet"}}) {
        if (!entity.address)
            return std::string(entity.name) + " was not found";
    }

    if (wiring.operationClass != kSwitchClass)
        return "the switch is a " + (wiring.operationClass.empty() ? "(class unread)" : wiring.operationClass) +
               ", not a " + std::string(kSwitchClass);

    std::string problem =
        ListProblem(wiring.operationInputs, "the switch's inputs", wiring.trigger, "the bathroom's trigger");

    if (problem.empty())
        problem = ListProblem(wiring.toiletInputs, "the toilet's inputs", wiring.operation, "the switch");

    if (problem.empty())
        problem = ListProblem(wiring.trackedEntities, "the trigger's tracked entities", wiring.applicant,
                              "the job applicant");

    return problem;
}

ToiletSwitchAction PlanToiletSwitch(bool on, int32_t type, bool ours) {
    using enum ToiletSwitchAction;

    if (type == kOperationAll)
        return on ? Fix : LeaveGame;

    if (type != kOperationNone)
        return LeaveUnknown;

    if (ours)
        return on ? KeepFix : Restore;

    return on ? AlreadyFixed : LeaveOther;
}

std::optional<int32_t> ToiletTypeToWrite(ToiletSwitchAction action) {
    switch (action) {
        case ToiletSwitchAction::Fix: return kOperationNone;
        case ToiletSwitchAction::Restore: return kOperationAll;
        default: return std::nullopt;
    }
}

bool ToiletFixIsOurs(ToiletSwitchAction action, std::optional<int32_t> typeAfter) {
    switch (action) {
        case ToiletSwitchAction::Fix:
        case ToiletSwitchAction::KeepFix:
        case ToiletSwitchAction::Restore: return !typeAfter || *typeAfter == kOperationNone;
        default: return false;
    }
}

std::optional<bool> ApplicantInside(int32_t type, std::optional<bool> value) {
    if (!value)
        return std::nullopt;

    if (type == kOperationAll)
        return *value;

    if (type == kOperationNone)
        return !*value;

    return std::nullopt;
}

std::string ToiletLoadText(const ToiletLoadReport& report) {
    const std::optional<int32_t> written = ToiletTypeToWrite(report.action);
    std::string text = written ? WriteText(report, *written)
                               : std::string(LeftText(report.action)) + " (type " + TypeText(report.typeBefore) + ")";

    text += "; " + ApplicantText(ApplicantInside(report.typeBefore, report.before.switchOn));

    if (written)
        text += "; before: " + ValuesText(report.before);

    text += "; now: " + ValuesText(report.now);

    if (!report.unwatched.empty())
        text += "; the toilet can't be watched in play (" + report.unwatched + ")";

    return text;
}

std::string ToiletPlayText(bool open, double seconds, std::optional<int32_t> type, const ToiletValues& values,
                           bool last) {
    const std::optional<bool> inside = type ? ApplicantInside(*type, values.switchOn) : std::nullopt;
    return std::string(open ? "open" : "closed") + " to poisoned NPCs, " + std::to_string(std::lround(seconds)) +
           " s after the level started; " + ApplicantText(inside) + "; " + SwitchAndSpotText(values) +
           (last ? "; no more of these lines this load" : "");
}

} // namespace fr
