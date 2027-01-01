#include "FootstepsSettings.h"

#include "CoreSettings.h"
#include "Edition.h"
#include "GuardSettings.h"
#include "Footsteps.h"
#include "Investigations.h"
#include "LogTopics.h"

#include <array>
#include <vector>

namespace fr {

namespace {

using T = SettingType;

// Trailing fields a row leaves out keep their defaults.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
// clang-format off
constexpr std::array kRows = {
    SettingInfo {"footsteps_investigate", &groups::Footsteps, "Guards investigate footsteps",
        "A guard who hears 47 trespassing can come over to check instead of only turning to look. At most one check "
        "every 8 seconds, and one every 20 seconds per guard.",
        T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_investigate_chance", &groups::Footsteps, "Investigate chance",
        "How often a guard who hears 47's footsteps comes over to check, instead of only turning to look.",
        T::Int, "70", 0, 100, 5, false, {}, "footsteps_investigate", {}, "%"},
    SettingInfo {"footsteps_crouch_run", &groups::Footsteps, "Crouch running heard",
        "Guards hear 47 crouch running.", T::Bool, "false", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_crouch_walk", &groups::Footsteps, "Crouch walking heard",
        "Guards hear 47 crouch walking. Off by default: crouching is how you sneak.",
        T::Bool, "false", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_run", &groups::Footsteps, "Running heard",
        "Guards hear 47 running.", T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_crouch_walk_slow", &groups::Footsteps, "Slow crouch walking heard",
        "Guards hear 47 crouch walking slowly.", T::Bool, "false", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_walk_slow", &groups::Footsteps, "Slow walking heard",
        "Guards hear 47 walking slowly.", T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}},
    SettingInfo {"footsteps_walk", &groups::Footsteps, "Walking heard",
        "Guards hear 47 walking.", T::Bool, "true", 0, 0, 0, false, {}, "footsteps", {}, {}},
    // Footstep ranges.
    SettingInfo {"footsteps_walk_range", &groups::Footsteps, "Walk range",
        "How far away guards hear 47 walking.",
        T::Number, "10", 0.5, 30, 0.5, false, {}, "footsteps_walk", {}, "m"},
    SettingInfo {"footsteps_walk_slow_range", &groups::Footsteps, "Slow walk range",
        "How far away guards hear 47 walking slowly.",
        T::Number, "6", 0.5, 30, 0.5, false, {}, "footsteps_walk_slow", {}, "m"},
    SettingInfo {"footsteps_run_range", &groups::Footsteps, "Run range",
        "How far away guards hear 47 running.",
        T::Number, "18", 0.5, 30, 0.5, false, {}, "footsteps_run", {}, "m"},
    SettingInfo {"footsteps_crouch_walk_range", &groups::Footsteps, "Crouch walk range",
        "How far away guards hear 47 crouch walking.",
        T::Number, "4", 0.5, 30, 0.5, false, {}, "footsteps_crouch_walk", {}, "m"},
    SettingInfo {"footsteps_crouch_walk_slow_range", &groups::Footsteps, "Slow crouch walk range",
        "How far away guards hear 47 crouch walking slowly.",
        T::Number, "2", 0.5, 30, 0.5, false, {}, "footsteps_crouch_walk_slow", {}, "m"},
    SettingInfo {"footsteps_crouch_run_range", &groups::Footsteps, "Crouch run range",
        "How far away guards hear 47 crouch running.",
        T::Number, "8", 0.5, 30, 0.5, false, {}, "footsteps_crouch_run", {}, "m"},
};
// clang-format on
#pragma GCC diagnostic pop

// A setting's value in the config that holds it, as ini text.
template <typename C>
struct Start {
    std::string_view key;
    std::string (*value)(const C&);
};

constexpr std::array kGaitStarts = {
    Start<FootstepConfig> {"footsteps_crouch_run", +[](const FootstepConfig& c) { return SettingText(c.enabled[5]); }},
    Start<FootstepConfig> {"footsteps_crouch_walk", +[](const FootstepConfig& c) { return SettingText(c.enabled[3]); }},
    Start<FootstepConfig> {"footsteps_run", +[](const FootstepConfig& c) { return SettingText(c.enabled[2]); }},
    Start<FootstepConfig> {"footsteps_crouch_walk_slow",
                           +[](const FootstepConfig& c) { return SettingText(c.enabled[4]); }},
    Start<FootstepConfig> {"footsteps_walk_slow", +[](const FootstepConfig& c) { return SettingText(c.enabled[1]); }},
    Start<FootstepConfig> {"footsteps_walk", +[](const FootstepConfig& c) { return SettingText(c.enabled[0]); }},
    Start<FootstepConfig> {"footsteps_walk_range", +[](const FootstepConfig& c) { return SettingText(c.range[0]); }},
    Start<FootstepConfig> {"footsteps_walk_slow_range",
                           +[](const FootstepConfig& c) { return SettingText(c.range[1]); }},
    Start<FootstepConfig> {"footsteps_run_range", +[](const FootstepConfig& c) { return SettingText(c.range[2]); }},
    Start<FootstepConfig> {"footsteps_crouch_walk_range",
                           +[](const FootstepConfig& c) { return SettingText(c.range[3]); }},
    Start<FootstepConfig> {"footsteps_crouch_walk_slow_range",
                           +[](const FootstepConfig& c) { return SettingText(c.range[4]); }},
    Start<FootstepConfig> {"footsteps_crouch_run_range",
                           +[](const FootstepConfig& c) { return SettingText(c.range[5]); }},
};
constexpr std::array kCheckStarts = {
    Start<InvestigationConfig> {"footsteps_investigate",
                                +[](const InvestigationConfig& c) { return SettingText(c.footstepsInvestigate); }},
    Start<InvestigationConfig> {
        "footsteps_investigate_chance",
        +[](const InvestigationConfig& c) { return SettingText(c.footstepsInvestigateChance); }},
};

ModSettings Make() {
    ModSettings mod;
    mod.sections = {
        {&sections::General, {&groups::General}},
        {&sections::Places, {&groups::Places}},
        {&sections::Footsteps, {&groups::Footsteps}},
        {&sections::Advanced, {&groups::Logs}},
    };
    mod.overrides = {
        {.key = "check_for_updates", .help = kGuardUpdateHelp},
        {.key = "log_ai_difficulty",
         .label = "Log: footsteps",
         .help = "Logs how far away guards hear each of 47's movements, and any the mod couldn't set."},
    };
    // Guards investigate footsteps stays ahead of the movement checkboxes.
    mod.rows = ArrangeSettings(mod, SettingRows({CoreRows(), PlaceRows(), FootstepsRows(), AiLogRows()}),
                               "footsteps_investigate");
    mod.intros = {GuardLogsIntro(EditionOf(Edition::Footsteps).modName)};
    mod.choiceNames = CoreChoiceNames();
    // Built, then moved in: GCC 13 warns falsely (array-bounds) when a one-entry list is assigned directly.
    mod.timings = std::vector {SmallLoadWords()};
    mod.topicsToLoad = {&topics::Missions, &topics::AiDifficulty};
    mod.topicsToShow = mod.topicsToLoad;
    mod.startValues = {CoreStartValue, PlaceStartValue, FootstepsStartValue};
    IndexSettings(mod);
    return mod;
}

} // namespace

std::span<const SettingInfo> FootstepsRows() {
    return kRows;
}

std::optional<std::string> FootstepsStartValue(std::string_view p_Key) {
    for (const Start<FootstepConfig>& start : kGaitStarts) {
        if (start.key == p_Key)
            return start.value(DefaultFootstepConfig());
    }

    for (const Start<InvestigationConfig>& start : kCheckStarts) {
        if (start.key == p_Key)
            return start.value(InvestigationConfig {});
    }

    return std::nullopt;
}

const ModSettings& FootstepsSettings() {
    static const ModSettings s_Mod = Make();
    return s_Mod;
}

} // namespace fr
