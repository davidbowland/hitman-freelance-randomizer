#include "doctest.h"

#include "ToiletSwitch.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Action = fr::ToiletSwitchAction;

constexpr int32_t kAll = fr::kOperationAll;
constexpr int32_t kNone = fr::kOperationNone;

bool Has(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

// The level's operation, as the engine keeps it: its value follows the trigger's under its type.
struct FakeOperation {
    int32_t type = kAll;
    bool inside = false;     // the applicant is in the bathroom (the trigger's value)
    bool takesWrites = true; // false: the engine refuses
    bool readableAfter = true;
    int writes = 0;

    bool Value() const { return type == kNone ? !inside : inside; }

    void Write(int32_t value) {
        ++writes;

        if (takesWrites)
            type = value;
    }
};

// The mod over several level starts: it remembers the operation it changed.
struct FakeMod {
    bool on = true;
    const FakeOperation* remembered = nullptr;

    Action LevelStart(FakeOperation& operation) {
        const Action action = fr::PlanToiletSwitch(on, operation.type, remembered == &operation);
        std::optional<int32_t> after = operation.type;

        if (const std::optional<int32_t> write = fr::ToiletTypeToWrite(action)) {
            operation.Write(*write);
            after = operation.readableAfter ? std::optional(operation.type) : std::nullopt;
        }

        remembered = fr::ToiletFixIsOurs(action, after) ? &operation : nullptr;
        return action;
    }
};

// Poisoned NPCs can use the toilet exactly while the applicant is out.
bool FollowsApplicant(FakeOperation operation) {
    operation.inside = true;
    const bool closedWithHim = !operation.Value();
    operation.inside = false;
    return closedWithHim && operation.Value();
}

constexpr uintptr_t kOperation = 0x1000;
constexpr uintptr_t kTrigger = 0x2000;
constexpr uintptr_t kApplicant = 0x3000;
constexpr uintptr_t kToilet = 0x4000;
constexpr uintptr_t kStranger = 0x5000;

// Wired as the game files say.
fr::ToiletWiring GameWiring() {
    fr::ToiletWiring wiring;
    wiring.operationClass = "ZValueBool_Operation_Signal";
    wiring.operation = kOperation;
    wiring.trigger = kTrigger;
    wiring.applicant = kApplicant;
    wiring.toilet = kToilet;
    wiring.operationInputs.entities = {kTrigger};
    wiring.toiletInputs.entities = {kOperation};
    wiring.trackedEntities.entities = {kApplicant};
    return wiring;
}

// The report of a fix with the applicant in the bathroom that worked.
fr::ToiletLoadReport FixedReport() {
    fr::ToiletLoadReport report;
    report.action = Action::Fix;
    report.typeBefore = kAll;
    report.typeAfter = kNone;
    report.before = {true, true, true, true};
    report.now = {false, false, true, false};
    return report;
}

} // namespace

TEST_CASE("toilet switch: the game's wiring has no problem") {
    CHECK(fr::ToiletWiringProblem(GameWiring()).empty());
}

TEST_CASE("toilet switch: a missing entity or another class is named") {
    struct Case {
        uintptr_t fr::ToiletWiring::* entity;
        std::string_view name;
    };

    constexpr std::array cases {
        Case {&fr::ToiletWiring::operation, "switch"},
        Case {&fr::ToiletWiring::trigger, "trigger"},
        Case {&fr::ToiletWiring::applicant, "applicant"},
        Case {&fr::ToiletWiring::toilet, "toilet"},
    };

    for (const Case& c : cases) {
        CAPTURE(c.name);
        fr::ToiletWiring wiring = GameWiring();
        wiring.*c.entity = 0;
        const std::string problem = fr::ToiletWiringProblem(wiring);
        CHECK(Has(problem, c.name));
        CHECK(Has(problem, "not found"));
    }

    fr::ToiletWiring wiring = GameWiring();
    wiring.operationClass = "ZValueBool_Basic";
    CHECK(Has(fr::ToiletWiringProblem(wiring), "ZValueBool_Basic"));
    wiring.operationClass.clear();
    CHECK_FALSE(fr::ToiletWiringProblem(wiring).empty());
}

TEST_CASE("toilet switch: a list that isn't just the one entity is named") {
    struct Case {
        fr::ToiletEntityList fr::ToiletWiring::* list;
        std::string_view name;
    };

    for (const Case& c : {Case {&fr::ToiletWiring::operationInputs, "the switch's inputs"},
                          Case {&fr::ToiletWiring::toiletInputs, "the toilet's inputs"},
                          Case {&fr::ToiletWiring::trackedEntities, "the trigger's tracked entities"}}) {
        CAPTURE(c.name);
        const auto problemWith = [&](const fr::ToiletEntityList& list) {
            fr::ToiletWiring wiring = GameWiring();
            wiring.*c.list = list;
            return fr::ToiletWiringProblem(wiring);
        };
        const uintptr_t wanted = (GameWiring().*c.list).entities.front();

        const std::string unread = problemWith({{}, "no such property"});
        CHECK(Has(unread, c.name));
        CHECK(Has(unread, "no such property"));

        // A fault after the first element: what was read isn't trusted.
        CHECK(Has(problemWith({{wanted}, "fault reading element 1"}), "fault reading element 1"));

        const std::string empty = problemWith({});
        const std::string other = problemWith({{kStranger}, {}});
        const std::string null = problemWith({{0}, {}});
        const std::string two = problemWith({{wanted, kStranger}, {}});

        for (const std::string& problem : {empty, other, null, two})
            CHECK(Has(problem, c.name));

        CHECK(empty != other);
        CHECK(other != two);
    }
}

TEST_CASE("toilet switch: only the first problem is told") {
    fr::ToiletWiring wiring = GameWiring();
    wiring.toilet = 0;
    const std::string alone = fr::ToiletWiringProblem(wiring);
    wiring.operationClass = "ZValueBool_Basic";
    wiring.operationInputs = {};
    CHECK(fr::ToiletWiringProblem(wiring) == alone);
}

TEST_CASE("toilet switch: the plan for each setting, type and owner") {
    for (const bool ours : {false, true}) {
        CAPTURE(ours);
        CHECK(fr::PlanToiletSwitch(true, kAll, ours) == Action::Fix);
        CHECK(fr::PlanToiletSwitch(false, kAll, ours) == Action::LeaveGame);

        for (const bool on : {false, true}) {
            for (const int32_t type : {-1, 2, 5, 1000})
                CHECK(fr::PlanToiletSwitch(on, type, ours) == Action::LeaveUnknown);
        }
    }

    CHECK(fr::PlanToiletSwitch(true, kNone, true) == Action::KeepFix);
    CHECK(fr::PlanToiletSwitch(true, kNone, false) == Action::AlreadyFixed);
    CHECK(fr::PlanToiletSwitch(false, kNone, true) == Action::Restore);
    CHECK(fr::PlanToiletSwitch(false, kNone, false) == Action::LeaveOther);
}

TEST_CASE("toilet switch: level starts on kept entities write once") {
    FakeOperation operation;
    FakeMod mod;
    CHECK_FALSE(FollowsApplicant(operation));

    for (int start = 0; start < 4; ++start) {
        CAPTURE(start);
        operation.inside = start % 2 == 1;
        mod.LevelStart(operation);
        CHECK(FollowsApplicant(operation));
        CHECK(operation.writes == 1);
    }
}

TEST_CASE("toilet switch: level starts on new entities fix each") {
    FakeMod mod;
    std::vector<FakeOperation> loads(3);

    for (FakeOperation& operation : loads) {
        mod.LevelStart(operation);
        CHECK(FollowsApplicant(operation));
        CHECK(operation.writes == 1);
    }

    // The same entity, set back to the game's type by the restart.
    FakeOperation& reset = loads.back();
    reset.type = kAll;
    mod.LevelStart(reset);
    CHECK(FollowsApplicant(reset));
}

TEST_CASE("toilet switch: turning the setting off and on again on kept entities") {
    FakeOperation operation;
    const int32_t game = operation.type;
    FakeMod mod;
    mod.LevelStart(operation);

    mod.on = false;
    mod.LevelStart(operation);
    CHECK(operation.type == game);
    CHECK(operation.writes == 2);

    // Off again: nothing left to do.
    mod.LevelStart(operation);
    CHECK(operation.type == game);
    CHECK(operation.writes == 2);

    mod.on = true;
    mod.LevelStart(operation);
    CHECK(FollowsApplicant(operation));

    mod.on = false;
    mod.LevelStart(operation);
    CHECK(operation.type == game);
}

TEST_CASE("toilet switch: with the setting off the game's switch is never written") {
    FakeOperation operation;
    FakeMod mod {.on = false};
    mod.LevelStart(operation);
    mod.LevelStart(operation);
    CHECK(operation.writes == 0);
}

TEST_CASE("toilet switch: a refused write is tried again, and the switch isn't taken for the mod's") {
    FakeOperation operation;
    operation.takesWrites = false;
    FakeMod mod;
    mod.LevelStart(operation);
    CHECK(mod.remembered == nullptr);

    operation.takesWrites = true;
    mod.LevelStart(operation);
    CHECK(FollowsApplicant(operation));

    // A put-back that is refused stays the mod's to put back.
    operation.takesWrites = false;
    mod.on = false;
    mod.LevelStart(operation);
    CHECK(operation.type == kNone);
    operation.takesWrites = true;
    mod.LevelStart(operation);
    CHECK(operation.type == kAll);
}

TEST_CASE("toilet switch: a write that can't be read back can still be put back") {
    FakeOperation operation;
    operation.readableAfter = false;
    FakeMod mod;
    mod.LevelStart(operation);

    mod.on = false;
    mod.LevelStart(operation);
    CHECK(operation.type == kAll);
}

TEST_CASE("toilet switch: a NONE something else set is never written") {
    FakeOperation operation;
    operation.type = kNone;
    FakeMod mod;

    for (const bool on : {true, false, true, true, false}) {
        mod.on = on;
        mod.LevelStart(operation);
        CHECK(operation.type == kNone);
        CHECK(operation.writes == 0);
    }

    // Also when the mod had fixed another operation before.
    FakeOperation own;
    mod.on = true;
    mod.LevelStart(own);
    mod.on = false;
    mod.LevelStart(operation);
    CHECK(operation.writes == 0);
}

TEST_CASE("toilet switch: the applicant's place reads the same under both types") {
    for (const bool inside : {false, true}) {
        CAPTURE(inside);
        FakeOperation operation;
        operation.inside = inside;

        for (const int32_t type : {kAll, kNone}) {
            operation.type = type;
            CHECK(fr::ApplicantInside(type, operation.Value()) == inside);
        }
    }

    CHECK_FALSE(fr::ApplicantInside(kAll, std::nullopt).has_value());
    CHECK_FALSE(fr::ApplicantInside(kNone, std::nullopt).has_value());
    CHECK_FALSE(fr::ApplicantInside(2, true).has_value());
}

TEST_CASE("toilet switch: the load line tells the fix with the values before and after") {
    CHECK(fr::ToiletLoadText(FixedReport()) ==
          "fixed the switch (type ALL -> NONE); applicant in the bathroom: yes; before: switch on, enabled yes, "
          "reachable yes, open yes; now: switch off, enabled no, reachable yes, open no");
}

TEST_CASE("toilet switch: the load line without a write tells the values once") {
    for (const Action action : {Action::KeepFix, Action::AlreadyFixed, Action::LeaveOther}) {
        fr::ToiletLoadReport report;
        report.action = action;
        report.typeBefore = report.typeAfter.emplace(kNone);
        report.before = report.now = {true, true, std::nullopt, false};
        const std::string text = fr::ToiletLoadText(report);
        CAPTURE(text);
        CHECK(Has(text, "(type NONE)"));
        CHECK(Has(text, "applicant in the bathroom: no"));
        CHECK_FALSE(Has(text, "before:"));
        CHECK(Has(text, "now: switch on, enabled yes, reachable ?, open no"));
        CHECK_FALSE(Has(text, "turn over"));
    }

    fr::ToiletLoadReport unknown;
    unknown.action = Action::LeaveUnknown;
    unknown.typeBefore = unknown.typeAfter.emplace(4);
    unknown.before = unknown.now = {true, true, true, true};
    CHECK(Has(fr::ToiletLoadText(unknown), "(type 4)"));
    CHECK(Has(fr::ToiletLoadText(unknown), "applicant in the bathroom: ?"));
}

TEST_CASE("toilet switch: each action reads differently in the log") {
    std::vector<std::string> texts;

    for (const Action action : {Action::Fix, Action::KeepFix, Action::AlreadyFixed, Action::Restore, Action::LeaveOther,
                                Action::LeaveGame, Action::LeaveUnknown}) {
        fr::ToiletLoadReport report;
        report.action = action;
        report.typeAfter = fr::ToiletTypeToWrite(action).value_or(report.typeBefore);
        const std::string text = fr::ToiletLoadText(report);

        for (const std::string& other : texts)
            CHECK(text != other);

        texts.push_back(text);
    }
}

TEST_CASE("toilet switch: the load line says when the value didn't turn over") {
    fr::ToiletLoadReport report = FixedReport();
    CHECK_FALSE(Has(fr::ToiletLoadText(report), "turn over"));

    report.now.switchOn = report.before.switchOn;
    CHECK(Has(fr::ToiletLoadText(report), "didn't turn over"));

    // Unread: nothing to say about it.
    report.now.switchOn.reset();
    CHECK_FALSE(Has(fr::ToiletLoadText(report), "turn over"));
}

TEST_CASE("toilet switch: the load line doesn't claim a write that failed") {
    for (const Action action : {Action::Fix, Action::Restore}) {
        fr::ToiletLoadReport report;
        report.action = action;
        report.typeBefore = action == Action::Fix ? kAll : kNone;
        report.typeAfter = fr::ToiletTypeToWrite(action);
        const std::string worked = fr::ToiletLoadText(report);

        // Didn't take.
        report.typeAfter = report.typeBefore;
        const std::string ignored = fr::ToiletLoadText(report);
        CAPTURE(ignored);
        CHECK(Has(ignored, "couldn't"));
        CHECK_FALSE(Has(worked, "couldn't"));

        // Refused, with the reason.
        report.writeFailure = "refused";
        CHECK(Has(fr::ToiletLoadText(report), "refused"));

        // Can't be read back.
        report.typeAfter.reset();
        report.writeFailure.clear();
        const std::string unread = fr::ToiletLoadText(report);
        CAPTURE(unread);
        CHECK(Has(unread, "-> ?"));
        CHECK(Has(unread, "can't be read back"));
    }
}

TEST_CASE("toilet switch: the load line says why the toilet can't be watched") {
    fr::ToiletLoadReport report = FixedReport();
    const std::string watched = fr::ToiletLoadText(report);
    report.unwatched = "Reachable not found";
    const std::string text = fr::ToiletLoadText(report);
    CHECK(text.starts_with(watched));
    CHECK(Has(text, "can't be watched"));
    CHECK(Has(text, "Reachable not found"));
}

TEST_CASE("toilet switch: the lines in play say open or closed") {
    CHECK(fr::ToiletPlayText(true, 95.2, kNone, {true, true, true, true}, false) ==
          "open to poisoned NPCs, 95 s after the level started; applicant in the bathroom: no; switch on, enabled yes, "
          "reachable yes");

    const std::string closed = fr::ToiletPlayText(false, 7.0, kNone, {false, false, true, false}, false);
    CHECK(closed.starts_with("closed to poisoned NPCs, 7 s"));
    CHECK(Has(closed, "applicant in the bathroom: yes"));

    // The type can't be read: where the applicant is isn't known.
    CHECK(Has(fr::ToiletPlayText(true, 7.0, std::nullopt, {true, true, true, true}, false),
              "applicant in the bathroom: ?"));

    // The last one adds that no more follow.
    const std::string last = fr::ToiletPlayText(false, 7.0, kNone, {false, false, true, false}, true);
    CHECK(last.starts_with(closed));
    CHECK(Has(last, "no more"));
}
