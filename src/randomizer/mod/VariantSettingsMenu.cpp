#include "VariantSettingsMenu.h"

#include "OverlayStyle.h"
#include "RandomizerRows.h"
#include "Variants.h"
#include "WrappedText.h"

#include <imgui.h>

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>

namespace {

constexpr const ImVec4& kPendingColor = kNotableColor;

// After a map variant's label when it never comes up in a showdown, with its legend at the top of the group
// and under its last map (in the New tab, under the group's rows).
constexpr std::string_view kNotInShowdownsLegend = "* Not in showdowns";
// A map variant that can't come up this session: the group's notes over the grayed-out rows (in the New tab,
// under the group's rows), each row's tooltip line, and its mark in the row and in variant_force's list.
constexpr std::string_view kNotBuildableLegend =
    "Variants marked (unavailable) don't work with your version of the game yet. A mod update will bring them back.";
constexpr std::string_view kSwitchedOffLegend =
    "Variants marked (unavailable) are off because Full map variants is off.";
constexpr std::string_view kNotInstalledLegend =
    "Variants marked (unavailable) couldn't be installed; the log says why.";
constexpr std::string_view kNotBuildableTip = "Can't be built: the game files it needs have changed.";
constexpr std::string_view kSwitchedOffTip = "Off because Full map variants is off.";
constexpr std::string_view kNotInstalledTip =
    "Can't be installed: another mod or a file error is in the way. See the log.";
// A chance row's marks: " *" (not in showdowns), then " (unavailable)".
constexpr std::string_view kNotInShowdownsMark = " *";
constexpr std::string_view kUnavailableMark = " (unavailable)";
constexpr std::string_view kBothMarks = " * (unavailable)";

// A legend and a tooltip line per reason.
std::string_view UnavailableLegend(fr::FullAvailability p_Why) {
    switch (p_Why) {
        case fr::FullAvailability::SwitchedOff: return kSwitchedOffLegend;
        case fr::FullAvailability::NotInstalled: return kNotInstalledLegend;
        default: return kNotBuildableLegend;
    }
}

std::string_view UnavailableTip(fr::FullAvailability p_Why) {
    switch (p_Why) {
        case fr::FullAvailability::SwitchedOff: return kSwitchedOffTip;
        case fr::FullAvailability::NotInstalled: return kNotInstalledTip;
        default: return kNotBuildableTip;
    }
}

// The map variant option a variant_chance_<option> setting sets, or null.
const fr::VariantOption* ChanceOption(const fr::SettingInfo& p_Info) {
    constexpr std::string_view s_Prefix = "variant_chance_";

    if (p_Info.key.substr(0, s_Prefix.size()) != s_Prefix)
        return nullptr;

    return fr::FindVariantOption(p_Info.key.substr(s_Prefix.size()));
}

// A chance setting's text as a whole percent.
int32_t ChancePercent(const fr::SettingInfo& p_Info, std::string_view p_Text) {
    return static_cast<int32_t>(std::lround(fr::SettingNumberOr(p_Info, p_Text)));
}

// What p_Option's map's chances add up to this frame, in percent (p_Missing: options that can't come up, never
// picked); 100 less this is the normal map's share. Over 100: the roll scales them down.
int32_t PlaceChanceSum(const fr::VariantOption& p_Option, const SettingsMenu& p_Menu,
                       const VariantSettingsMenu::UnavailableOptions& p_Missing) {
    int32_t s_Sum = 0;

    for (const fr::VariantOption* s_Sibling : fr::VariantSiblings(p_Option)) {
        if (p_Missing.contains(std::string(s_Sibling->name)))
            continue;

        if (const fr::SettingInfo* s_Chance = fr::FindSetting(fr::VariantChanceKey(*s_Sibling)))
            s_Sum += std::clamp(ChancePercent(*s_Chance, p_Menu.FrameValue(*s_Chance)), int32_t {0}, int32_t {100});
    }

    return s_Sum;
}

// A variant chance's label under its map's heading: "Sapienza: The Icon" is "The Icon", "Colorado:
// daylight" is "Daylight".
std::string PlaceRowLabel(std::string_view p_Label, std::string_view p_Place) {
    if (p_Place.empty() || p_Label.size() <= p_Place.size() + 2 || p_Label.substr(0, p_Place.size()) != p_Place ||
        p_Label.substr(p_Place.size(), 2) != ": ")
        return std::string(p_Label);

    std::string s_Out(p_Label.substr(p_Place.size() + 2));

    if (s_Out[0] >= 'a' && s_Out[0] <= 'z')
        s_Out[0] = static_cast<char>(s_Out[0] - 'a' + 'A');

    return s_Out;
}

} // namespace

void VariantSettingsMenu::SetUnavailable(UnavailableOptions p_Options) {
    std::lock_guard s_Lock(m_Mutex);
    m_Missing = std::move(p_Options);
}

bool VariantSettingsMenu::RowMissing(const fr::SettingInfo& p_Info) const {
    const fr::VariantOption* s_Chance = ChanceOption(p_Info);
    return s_Chance && m_MissingNow.contains(std::string(s_Chance->name));
}

void VariantSettingsMenu::BeginFrame() {
    std::lock_guard s_Lock(m_Mutex);
    m_MissingNow = m_Missing;
}

void VariantSettingsMenu::DrawLegends(const std::vector<const fr::SettingInfo*>& p_Rows) const {
    DrawMarkLegends(p_Rows);

    // The map's other chances may not be listed here, so FitVariantChances lowering them wouldn't show.
    if (std::any_of(p_Rows.begin(), p_Rows.end(), [](const fr::SettingInfo* p_Info) { return ChanceOption(*p_Info); }))
        WrappedTextAvail("Raising a chance can lower the map's other variants.");
}

void VariantSettingsMenu::DrawMarkLegends(const std::vector<const fr::SettingInfo*>& p_Rows) const {
    bool s_NotInShowdowns = false;
    std::set<fr::FullAvailability> s_Reasons;

    for (const fr::SettingInfo* s_Info : p_Rows) {
        const fr::VariantOption* s_Option = ChanceOption(*s_Info);

        if (!s_Option)
            continue;

        s_NotInShowdowns = s_NotInShowdowns || !fr::OfferedInShowdowns(*s_Option);

        if (const auto s_It = m_MissingNow.find(std::string(s_Option->name)); s_It != m_MissingNow.end())
            s_Reasons.insert(s_It->second);
    }

    if (s_NotInShowdowns)
        WrappedTextAvail(kNotInShowdownsLegend);

    // Shown, not only in a tooltip: a disabled row's tooltip can't be reached with a controller.
    for (const fr::FullAvailability s_Why :
         {fr::FullAvailability::NotBuildable, fr::FullAvailability::NotInstalled, fr::FullAvailability::SwitchedOff}) {
        if (s_Reasons.contains(s_Why))
            WrappedTextAvail(UnavailableLegend(s_Why));
    }
}

bool VariantSettingsMenu::DrawGroupRows(SettingsMenu& p_Menu, const fr::SettingGroup& p_Group,
                                        const std::vector<const fr::SettingInfo*>& p_Rows) {
    if (&p_Group != &fr::groups::Variants)
        return false;

    // The variant chances go under their maps' headings (DrawVariantPlaces), after the other rows.
    std::vector<const fr::SettingInfo*> s_Others;

    for (const fr::SettingInfo* s_Info : p_Rows) {
        if (!ChanceOption(*s_Info))
            s_Others.push_back(s_Info);
    }

    p_Menu.DrawRows(p_Group, s_Others);
    DrawVariantPlaces(p_Menu, p_Rows);
    return true;
}

void VariantSettingsMenu::DrawVariantPlaces(SettingsMenu& p_Menu, const std::vector<const fr::SettingInfo*>& p_Rows) {
    // The chance rows by map (the rows are A-Z by label, so a map's rows are together).
    struct Place {
        std::string_view name;
        const fr::VariantOption* option;
        std::vector<const fr::SettingInfo*> rows;
    };
    std::vector<Place> s_Places;

    for (const fr::SettingInfo* s_Info : p_Rows) {
        if (const fr::VariantOption* s_Option = ChanceOption(*s_Info)) {
            const std::string_view s_Name = fr::VariantPlaceName(*s_Option);

            if (s_Places.empty() || s_Places.back().name != s_Name)
                s_Places.push_back({s_Name, s_Option, {}});

            s_Places.back().rows.push_back(s_Info);
        }
    }

    if (s_Places.empty())
        return;

    bool s_VariantsOn = true;
    const fr::SettingInfo* s_Switch = fr::FindSetting("variants");

    if (s_Switch)
        s_VariantsOn = fr::SettingBoolOr(*s_Switch, p_Menu.FrameValue(*s_Switch));

    ImGui::Spacing();
    DrawMarkLegends(p_Rows);

    // Once for all the chance rows, not under each.
    if (!s_VariantsOn && s_Switch) {
        WrappedTextDisabled(fmt::format("Only with \"{}\" on.", fr::SettingLabel(fr::BuiltSettings(), *s_Switch)),
                            ImGui::GetContentRegionAvail().x);
    }

    for (const Place& s_Place : s_Places) {
        // Not folded: a heading with a divider, its sliders right under it. The heading says what is left
        // for the normal map, or that the chances are over 100 %.
        const int32_t s_Sum = PlaceChanceSum(*s_Place.option, p_Menu, m_MissingNow);
        const std::string s_Share =
            s_Sum <= 100 ? fmt::format("normal map {}%", 100 - s_Sum) : fmt::format("chances add up to {}%", s_Sum);
        const std::string s_Label = fmt::format("{}: {}", s_Place.name, s_Share);

        // Dimmed as its rows are while the switch is off.
        if (!s_VariantsOn)
            ImGui::BeginDisabled();

        if (s_Sum > 100)
            ImGui::PushStyleColor(ImGuiCol_Text, kPendingColor);

        ImGui::Spacing();
        // The style's own divider thickness (the SDK's ImGui has no SeparatorTextBorderSize var).
        ImGui::SeparatorText(s_Label.c_str());

        if (s_Sum > 100)
            ImGui::PopStyleColor();

        if (!s_VariantsOn)
            ImGui::EndDisabled();

        // Wrapped at the window's edge, never cut off.
        if (s_Sum > 100) {
            WrappedTextAvail(fmt::format("The chances add up to {}%, so each is scaled down to fit. Move a slider "
                                         "to fix it.",
                                         s_Sum),
                             &kPendingColor);
        }

        for (const fr::SettingInfo* s_Info : s_Place.rows) {
            p_Menu.DrawRow(*s_Info, p_Menu.FrameValue(*s_Info), p_Menu.FramePending(*s_Info), s_VariantsOn,
                           p_Menu.FrameLive(), false,
                           PlaceRowLabel(fr::SettingLabel(fr::BuiltSettings(), *s_Info), s_Place.name));
        }
    }

    // Again under the last map, where the marked rows end.
    ImGui::Spacing();
    WrappedTextAvail(kNotInShowdownsLegend);
}

void VariantSettingsMenu::AfterCommit(SettingsMenu& p_Menu, const fr::SettingInfo& p_Info, const std::string& p_Text) {
    // A reset skips this: the default chances already fit their maps.
    FitVariantChances(p_Menu, p_Info, p_Text);
}

void VariantSettingsMenu::FitVariantChances(SettingsMenu& p_Menu, const fr::SettingInfo& p_Info,
                                            const std::string& p_Text) {
    const fr::VariantOption* s_Edited = ChanceOption(p_Info);

    if (!s_Edited)
        return;

    // The chances as the ini has them (0 for an option that can't come up); the edit then
    // lowers the other options of its map (each written like any edit) so the map never adds
    // up to more than 100 %. An option that can't come up is never written.
    const auto s_Missing = [this](const fr::VariantOption& p_Option) {
        return m_MissingNow.contains(std::string(p_Option.name));
    };
    fr::VariantChances s_Before {};
    {
        const std::map<std::string, std::string> s_Values = p_Menu.Values();

        for (const fr::VariantOption* s_Option : fr::AllVariantOptions()) {
            if (s_Missing(*s_Option))
                continue;

            if (const fr::SettingInfo* s_Info = fr::FindSetting(fr::VariantChanceKey(*s_Option))) {
                const auto s_It = s_Values.find(std::string(s_Info->key));
                fr::SetChance(s_Before, *s_Option,
                              ChancePercent(*s_Info, s_It != s_Values.end() ? s_It->second : s_Info->def));
            }
        }
    }

    const fr::VariantChances s_After = fr::FitVariantChances(s_Before, *s_Edited, ChancePercent(p_Info, p_Text));

    for (const fr::VariantOption* s_Option : fr::VariantSiblings(*s_Edited)) {
        if (s_Option == s_Edited || s_Missing(*s_Option) ||
            fr::ChanceOf(s_After, *s_Option) == fr::ChanceOf(s_Before, *s_Option))
            continue;

        if (const fr::SettingInfo* s_Info = fr::FindSetting(fr::VariantChanceKey(*s_Option)))
            p_Menu.Commit(*s_Info, fr::NormalizeSettingNumber(*s_Info, fr::ChanceOf(s_After, *s_Option)), false);
    }
}

std::string_view VariantSettingsMenu::Mark(const fr::SettingInfo& p_Info, std::string_view p_Choice) const {
    // A choice (variant_force's list) names a variant option.
    if (!p_Choice.empty())
        return m_MissingNow.contains(std::string(p_Choice)) ? kUnavailableMark : std::string_view();

    const fr::VariantOption* s_Chance = ChanceOption(p_Info);

    if (!s_Chance)
        return {};

    const bool s_NotInShowdowns = !fr::OfferedInShowdowns(*s_Chance);
    const bool s_Missing = m_MissingNow.contains(std::string(s_Chance->name));

    if (s_NotInShowdowns && s_Missing)
        return kBothMarks;

    if (s_NotInShowdowns)
        return kNotInShowdownsMark;

    return s_Missing ? kUnavailableMark : std::string_view();
}

void VariantSettingsMenu::Tooltip(const fr::SettingInfo& p_Info) const {
    const fr::VariantOption* s_Option = ChanceOption(p_Info);

    if (!s_Option)
        return;

    // Wrapped as the menu's tooltip lines are.
    if (const auto s_It = m_MissingNow.find(std::string(s_Option->name)); s_It != m_MissingNow.end())
        WrappedText(UnavailableTip(s_It->second), WrapWidthTo(ImGui::GetFontSize() * kTooltipWrapEms));
}

bool VariantSettingsMenu::ChoiceDisabled(const fr::SettingInfo& p_Info, std::string_view p_Choice) const {
    // variant_force: a variant that can't come up is listed, but can't be chosen.
    if (!p_Choice.empty())
        return m_MissingNow.contains(std::string(p_Choice));

    return RowMissing(p_Info);
}
