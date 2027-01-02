#include "SettingsMenu.h"

#include "Edition.h"
#include "OverlayCallout.h"
#include "OverlayStyle.h"
#include "TextFit.h"
#include "TouchScroll.h"
#include "WrappedText.h"

#include <IconsMaterialDesign.h>
#include <imgui.h>

#include <fmt/format.h>

#include <algorithm>
#include <cstring>
#include <optional>

namespace {

constexpr const ImVec4& kPendingColor = kNotableColor;
// A widget takes this share of the row; its label follows it.
constexpr float kWidgetShare = 0.42f;
// After a new setting's help mark, in the Settings tab.
constexpr const char* kNewMark = "New";

// Decimals a number's slider shows: enough for its step.
int Decimals(const fr::SettingInfo& p_Info) {
    if (p_Info.type == fr::SettingType::Int || p_Info.step >= 1.0)
        return 0;

    if (p_Info.step >= 0.1)
        return 1;

    return 2;
}

// A checklist's ids by name ("No Disguise, Doors Stay Locked"), or empty
// when the setting has no options.
std::string ChecklistNames(const fr::SettingInfo& p_Info, std::string_view p_Text) {
    const std::vector<fr::SettingListOption> s_Options = fr::SettingListOptions(fr::BuiltSettings(), p_Info);

    if (s_Options.empty())
        return {};

    const std::set<int32_t> s_Ids = fr::SettingListIds(fr::BuiltSettings(), p_Info, p_Text);
    std::string s_Out;

    for (const fr::SettingListOption& s_Option : s_Options) {
        if (s_Ids.contains(s_Option.id))
            s_Out += fmt::format("{}{}", s_Out.empty() ? "" : ", ", s_Option.name);
    }

    return s_Out.empty() ? std::string("(none)") : s_Out;
}

// A value as the help text shows it (a choice: as the combo names it; a
// checklist: the checked names).
std::string ValueLabel(const fr::SettingInfo& p_Info, std::string_view p_Text) {
    // A choice drawn as a checkbox, as the checkbox reads.
    if (p_Info.type == fr::SettingType::Choice && fr::SettingIsCheckbox(p_Info))
        return fr::SettingChecked(p_Info, p_Text) ? "on" : "off";

    if (std::string s_Names = ChecklistNames(p_Info, p_Text); !s_Names.empty())
        return s_Names;

    if (const int s_Index = fr::SettingChoiceIndex(p_Info, p_Text); s_Index >= 0)
        return fr::SettingChoiceLabel(fr::BuiltSettings(), p_Info, fr::SettingChoices(p_Info)[s_Index]);

    if (p_Text.empty())
        return "(empty)";

    // As the checkbox reads.
    if (p_Info.type == fr::SettingType::Bool)
        return fr::SettingBoolOr(p_Info, p_Text) ? "on" : "off";

    if (!p_Info.unit.empty() && (p_Info.type == fr::SettingType::Number || p_Info.type == fr::SettingType::Int))
        return fmt::format("{} {}", p_Text, p_Info.unit);

    return std::string(p_Text);
}

// A tap on the last item: pressed and released on it without dragging (a
// drag that starts on it scrolls the window, see TouchScroll). For items that
// are not buttons, such as a row's label.
bool Tapped() {
    const ImGuiIO& s_Io = ImGui::GetIO();
    const ImVec2 s_Min = ImGui::GetItemRectMin();
    const ImVec2 s_Max = ImGui::GetItemRectMax();
    const ImVec2 s_Press = s_Io.MouseClickedPos[ImGuiMouseButton_Left];
    const float s_Slop = s_Io.MouseDragThreshold;

    return ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
           s_Io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] <= s_Slop * s_Slop && s_Press.x >= s_Min.x &&
           s_Press.y >= s_Min.y && s_Press.x <= s_Max.x && s_Press.y <= s_Max.y;
}

// Whether the built mod has a group under a folding header (DrawSection; General's never fold).
bool AnyGroupFolds() {
    const fr::ModSettings& s_Mod = fr::BuiltSettings();

    for (const fr::SettingSectionLayout& s_Section : s_Mod.sections) {
        if (s_Section.section == &fr::sections::General)
            continue;

        for (const fr::SettingGroup* s_Group : fr::SettingSectionGroups(s_Mod, *s_Section.section)) {
            if (!fr::SettingGroupIsSection(s_Mod, *s_Group))
                return true;
        }
    }

    return false;
}

// A row's text in p_Values, or its default.
std::string ValueIn(const std::map<std::string, std::string>& p_Values, const fr::SettingInfo& p_Info) {
    const auto s_It = p_Values.find(std::string(p_Info.key));
    return s_It != p_Values.end() ? s_It->second : std::string(p_Info.def);
}

// Whether the row is drawn indented under its switch: the group has both.
bool UnderItsSwitch(const fr::SettingInfo& p_Info, const fr::SettingGroup& p_Group) {
    const std::string_view s_Key = fr::SettingParent(fr::BuiltSettings(), p_Info);
    const fr::SettingInfo* s_Parent = s_Key.empty() ? nullptr : fr::FindSetting(s_Key);
    return s_Parent && &fr::DisplayGroup(fr::BuiltSettings(), *s_Parent) == &p_Group;
}

// Why a row is disabled while its switch is off; empty for no switch.
std::string OnlyWithNote(const fr::SettingInfo& p_Info) {
    const std::string_view s_Key = fr::SettingParent(fr::BuiltSettings(), p_Info);
    const fr::SettingInfo* s_Parent = s_Key.empty() ? nullptr : fr::FindSetting(s_Key);
    return s_Parent ? fmt::format("Only with \"{}\" on.", fr::SettingLabel(fr::BuiltSettings(), *s_Parent))
                    : std::string();
}

// While p_Blocked, the items drawn in its lifetime take no input, so an item under the finger
// cannot activate from the same tap. BeginDisabled's flag without its dimming.
class InputBlock {
public:
    explicit InputBlock(bool p_Blocked) : m_Blocked(p_Blocked) {
        if (m_Blocked)
            ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
    }

    ~InputBlock() {
        if (m_Blocked)
            ImGui::PopItemFlag();
    }

    InputBlock(const InputBlock&) = delete;
    InputBlock& operator=(const InputBlock&) = delete;

private:
    bool m_Blocked;
};

// While p_Disabled, the items drawn in its lifetime are disabled and dimmed. Inside a guard block
// (p_Blocked), BeginDisabled does not dim: the disabled alpha is pushed then.
class DisabledScope {
public:
    DisabledScope(bool p_Disabled, bool p_Blocked) : m_Disabled(p_Disabled), m_Dim(p_Disabled && p_Blocked) {
        if (m_Dim)
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * ImGui::GetStyle().DisabledAlpha);

        if (m_Disabled)
            ImGui::BeginDisabled();
    }

    ~DisabledScope() {
        if (m_Disabled)
            ImGui::EndDisabled();

        if (m_Dim)
            ImGui::PopStyleVar();
    }

    DisabledScope(const DisabledScope&) = delete;
    DisabledScope& operator=(const DisabledScope&) = delete;

private:
    bool m_Disabled;
    bool m_Dim;
};

} // namespace

bool SettingsMenu::Accept() {
    const double s_Now = ImGui::GetTime();
    return !m_Guard.Blocked(s_Now) && m_Tap.Accept(s_Now);
}

void SettingsMenu::ArmGuard() {
    m_Guard.Arm(ImGui::GetTime());
}

bool SettingsMenu::Guarded() const {
    return m_Guard.Blocked(ImGui::GetTime());
}

void SettingsMenu::DrawGuarded(const std::function<void()>& p_Draw) {
    const InputBlock s_Block(Guarded());
    p_Draw();
}

void SettingsMenu::Loaded(std::map<std::string, std::string> p_Values) {
    std::lock_guard s_Lock(m_Mutex);
    m_Values = std::move(p_Values);

    // A setting that needs a game restart, or the next syndicate, stays marked until then.
    std::erase_if(m_Pending, [](const std::string& p_Key) {
        const fr::SettingInfo* s_Info = fr::FindSetting(p_Key);
        return !s_Info || s_Info->applies == fr::SettingApplies::NextLoad;
    });
}

void SettingsMenu::SetNew(std::vector<const fr::SettingInfo*> p_New) {
    m_New = std::move(p_New);
    m_NewGroups = fr::ArrangeNewSettings(fr::BuiltSettings(), m_New);
}

void SettingsMenu::SyndicateChosen() {
    std::lock_guard s_Lock(m_Mutex);
    std::erase_if(m_Pending, [](const std::string& p_Key) {
        const fr::SettingInfo* s_Info = fr::FindSetting(p_Key);
        return s_Info && s_Info->applies == fr::SettingApplies::NextSyndicate;
    });
}

void SettingsMenu::Commit(const fr::SettingInfo& p_Info, const std::string& p_Text, bool p_Extend) {
    if (m_Writer)
        m_Writer(p_Info, p_Text);

    Written(p_Info, p_Text);

    if (p_Extend && m_Extension)
        m_Extension->AfterCommit(*this, p_Info, p_Text);
}

void SettingsMenu::Written(const fr::SettingInfo& p_Info, const std::string& p_Text) {
    {
        std::lock_guard s_Lock(m_Mutex);
        m_Values[std::string(p_Info.key)] = p_Text;

        // Used as it is written: nothing waits.
        if (p_Info.applies != fr::SettingApplies::Now)
            m_Pending.insert(std::string(p_Info.key));
    }

    m_Changed.store(true);
}

std::string SettingsMenu::FrameValue(const fr::SettingInfo& p_Info) const {
    return ValueIn(m_FrameValues, p_Info);
}

bool SettingsMenu::FramePending(const fr::SettingInfo& p_Info) const {
    return m_FramePending.contains(std::string(p_Info.key));
}

std::map<std::string, std::string> SettingsMenu::Values() {
    std::lock_guard s_Lock(m_Mutex);
    return m_Values;
}

void SettingsMenu::BeginFrame(bool p_Live) {
    {
        std::lock_guard s_Lock(m_Mutex);
        m_FrameValues = m_Values;
        m_FramePending = m_Pending;
    }

    m_FrameLive = p_Live;
    m_MarkNew = false;
    m_NoteSwitchOff = false;

    if (m_Extension)
        m_Extension->BeginFrame();

    // A drop-down open in the last frame and closed now (by a choice, or by a tap outside it, which
    // ImGui handles at the end of that frame): guard the rows before any is drawn, so the rest of
    // that tap cannot reach the row the list covered.
    if (m_ComboOpen && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup))
        ArmGuard();

    m_ComboOpen = false;
}

void SettingsMenu::DrawUpdateRows(bool p_Live) {
    BeginFrame(p_Live);

    if (m_FrameValues.empty()) {
        WrappedTextAvail("Settings are still loading.");
        return;
    }

    std::vector<const fr::SettingInfo*> s_Rows;

    for (const fr::SettingInfo* s_Info : fr::SettingGroupRows(fr::BuiltSettings(), fr::groups::General)) {
        if (s_Info->applies == fr::SettingApplies::Now)
            s_Rows.push_back(s_Info);
    }

    ImGui::PushID("settings-updates");
    WrappedTextAvail("Changes save and apply at once.");
    DrawRows(fr::groups::General, s_Rows);
    ImGui::PopID();
}

void SettingsMenu::DrawTimingNote(bool p_Live) {
    const fr::ModSettings& s_Mod = fr::BuiltSettings();

    if (p_Live) {
        // The timings the mod names an exception for: "the common objectives, which change with ..., and ".
        std::string s_Except;

        for (const fr::SettingTimingWords& s_Words : s_Mod.timings) {
            if (!s_Words.exception.empty())
                s_Except += fmt::format("{}, and ", s_Words.exception);
        }

        WrappedTextAvail(
            fmt::format("Changes save at once and take effect {}, except {}the update switches, which apply "
                        "at once. Tap a setting's name or " ICON_MD_HELP_OUTLINE " for what it does.",
                        fr::SettingAppliesText(s_Mod, fr::SettingApplies::NextLoad), s_Except));
    }
    else {
        WrappedTextAvail("The mod is off: changes save now and take effect after you restart the game, except the "
                         "update switches, which apply at once.");
    }
}

SettingsMenu::NewTab SettingsMenu::DrawNew(bool p_Live) {
    BeginFrame(p_Live);

    if (m_FrameValues.empty()) {
        WrappedTextAvail("Settings are still loading.");
        return NewTab::Loading;
    }

    ImGui::PushID("settings-new");
    WrappedTextAvail("New since you last updated. Change them here or in the Settings tab.");
    bool s_GotIt = false;
    {
        const InputBlock s_Block(Guarded());
        s_GotIt = ImGui::Button(ICON_MD_CHECK " Got it") && Accept();
    }

    // The Settings tab replaces this one under the finger.
    if (s_GotIt)
        ArmGuard();

    WrappedTextDisabled("Hides this tab and the New marks. Otherwise they're gone the next time you start the game.",
                        ImGui::GetContentRegionAvail().x);
    ImGui::Spacing();
    DrawTimingNote(p_Live);

    for (const fr::NewSettingGroup& s_Group : m_NewGroups) {
        ImGui::Spacing();
        ImGui::SeparatorText(s_Group.heading.c_str());
        ImGui::PushID(s_Group.group);
        std::vector<const fr::SettingInfo*> s_Rows;

        for (const fr::NewSettingRow& s_Row : s_Group.rows) {
            // Its switch isn't above it in this group: while that is off, the row says so in words.
            const std::string_view s_Switch = fr::SettingParent(fr::BuiltSettings(), *s_Row.info);
            m_NoteSwitchOff = std::none_of(s_Rows.begin(), s_Rows.end(),
                                           [&](const fr::SettingInfo* p_Above) { return p_Above->key == s_Switch; });
            s_Rows.push_back(s_Row.info);
            DrawRows(*s_Group.group, {s_Row.info});

            if (!s_Row.showHelp)
                continue;

            // Indented as its row is.
            const bool s_Indent = UnderItsSwitch(*s_Row.info, *s_Group.group);

            if (s_Indent)
                ImGui::Indent();

            WrappedTextDisabled(fr::SettingHelp(fr::BuiltSettings(), *s_Row.info), ImGui::GetContentRegionAvail().x);

            if (s_Indent)
                ImGui::Unindent();
        }

        if (m_Extension)
            m_Extension->DrawLegends(s_Rows);

        ImGui::PopID();
    }

    ImGui::PopID();
    return s_GotIt ? NewTab::GotIt : NewTab::Shown;
}

void SettingsMenu::Draw(bool p_Live) {
    BeginFrame(p_Live);
    m_MarkNew = true;
    const std::map<std::string, std::string>& s_Values = m_FrameValues;
    const std::set<std::string>& s_Pending = m_FramePending;

    if (s_Values.empty()) {
        WrappedTextAvail("Settings are still loading.");
        return;
    }

    const fr::ModSettings& s_Mod = fr::BuiltSettings();

    DrawTimingNote(p_Live);
    WrappedTextAvail(fmt::format("You're running {} {}.", fr::EditionOf(fr::BuiltEdition()).displayName, FR_VERSION),
                     &ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);

    // The changes waiting, by when they are used (with the mod off, all after a restart). A key with no row, or with a
    // timing the mod has no words for, counts as waiting for the next load.
    std::map<fr::SettingApplies, size_t> s_Counts;

    for (const std::string& s_Key : s_Pending) {
        const fr::SettingInfo* s_Info = fr::FindSetting(s_Key);
        const fr::SettingApplies s_Applies = s_Info ? s_Info->applies : fr::SettingApplies::NextLoad;
        ++s_Counts[fr::SettingTimingWordsOf(s_Mod, fr::SettingAppliesWhile(s_Applies, p_Live)).applies];
    }

    const auto s_Waiting = [&](fr::SettingApplies p_Applies) {
        const size_t s_Count = s_Counts[p_Applies];

        if (s_Count > 0)
            WrappedTextAvail(fmt::format(ICON_MD_SCHEDULE " {} change{} wait{} for {}.", s_Count,
                                         s_Count == 1 ? "" : "s", s_Count == 1 ? "s" : "",
                                         fr::SettingTimingWordsOf(s_Mod, p_Applies).waitsFor),
                             &kPendingColor);
    };

    for (const fr::SettingTimingWords& s_Words : s_Mod.timings)
        s_Waiting(s_Words.applies);

    s_Waiting(fr::SettingApplies::Restart);

    // General (Mod enabled, then the update switches): at the top, never folded.
    for (const fr::SettingGroup* s_Group : fr::SettingSectionGroups(s_Mod, fr::sections::General))
        DrawGroup(*s_Group, false);

    // Every group starts closed, so each section is a short index of group headers. No buttons where no group folds.
    ImGui::Spacing();

    if (AnyGroupFolds()) {
        const InputBlock s_Block(Guarded());

        if (ImGui::Button(ICON_MD_UNFOLD_MORE " Expand all") && Accept()) {
            OpenAll(true);
        }

        ImGui::SameLine();

        if (ImGui::Button(ICON_MD_UNFOLD_LESS " Collapse all") && Accept()) {
            OpenAll(false);
        }
    }

    ImGui::Spacing();

    // In the window itself, not a child region: the window scrolls it (a drag scrolls only the
    // window it starts on, see TouchScroll).
    for (const fr::SettingSectionLayout& s_Section : s_Mod.sections) {
        if (s_Section.section != &fr::sections::General)
            DrawSection(*s_Section.section);
    }
}

std::optional<std::string_view> SettingsMenu::RowLock(const fr::SettingInfo& p_Info) const {
    return m_Extension ? m_Extension->RowLock(p_Info) : std::nullopt;
}

void SettingsMenu::OpenAll(bool p_Open) {
    m_Open.clear();

    if (!p_Open)
        return;

    for (const fr::SettingSectionLayout& s_Section : fr::BuiltSettings().sections)
        m_Open.insert(s_Section.groups.begin(), s_Section.groups.end());
}

void SettingsMenu::DrawSection(const fr::SettingSection& p_Section) {
    const fr::ModSettings& s_Mod = fr::BuiltSettings();
    const std::vector<const fr::SettingGroup*>& s_Groups = fr::SettingSectionGroups(s_Mod, p_Section);
    // The section's rows a reset may write (not a locked one's), and whether any differs from its default.
    std::vector<const fr::SettingInfo*> s_Rows;
    bool s_AnyRow = false;
    bool s_AnyChanged = false;

    for (const fr::SettingGroup* s_Group : s_Groups) {
        for (const fr::SettingInfo* s_Info : fr::SettingGroupRows(s_Mod, *s_Group)) {
            s_AnyRow = true;

            if (RowLock(*s_Info))
                continue;

            s_Rows.push_back(s_Info);
            s_AnyChanged = s_AnyChanged || !fr::IsDefaultSetting(*s_Info, FrameValue(*s_Info));
        }
    }

    if (!s_AnyRow)
        return;

    // Never folded: a heading with a divider, with room above it (the groups below fold, but for one that stands for
    // the section: fr::SettingGroupIsSection).
    const std::string s_Name(p_Section.name);
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::SeparatorText(s_Name.c_str());

    ImGui::PushID(fmt::format("settings-section-{}", s_Name).c_str());

    if (!p_Section.intro.empty())
        WrappedTextAvail(p_Section.intro);

    // The only reset: the whole section, under its heading, while any of its settings differs from its
    // default. Two taps: the first asks, Yes resets (a full-size button each, for the touchscreen).
    if (!s_AnyChanged && m_ConfirmReset == &p_Section)
        m_ConfirmReset = nullptr;

    if (s_AnyChanged) {
        // The reset's buttons replace each other under the finger.
        const InputBlock s_Block(Guarded());

        if (m_ConfirmReset != &p_Section) {
            if (ImGui::Button(fmt::format(ICON_MD_RESTORE " Reset {} to defaults", s_Name).c_str()) && Accept()) {
                m_ConfirmReset = &p_Section;
            }
        }
        else {
            WrappedTextAvail(fmt::format("Reset every {} setting to its default?", s_Name), &kPendingColor);

            if (ImGui::Button(ICON_MD_RESTORE " Yes, reset") && Accept()) {
                for (const fr::SettingInfo* s_Info : s_Rows) {
                    // Every default, as is: a reset skips the extension's AfterCommit.
                    if (!fr::IsDefaultSetting(*s_Info, FrameValue(*s_Info)))
                        Commit(*s_Info, std::string(s_Info->def), false);
                }

                m_ConfirmReset = nullptr;
            }

            ImGui::SameLine();

            if (ImGui::Button("Cancel") && Accept()) {
                m_ConfirmReset = nullptr;
            }
        }

        ImGui::Spacing();
    }

    // Each group under its own folding header, but for one named as its section in the Randomizer, or a section's only
    // group in the other editions (fr::SettingGroupIsSection): its rows go right under the section's heading.
    for (const fr::SettingGroup* s_Group : s_Groups)
        DrawGroup(*s_Group, !fr::SettingGroupIsSection(s_Mod, *s_Group));

    ImGui::PopID();
    ImGui::Spacing();
}

void SettingsMenu::DrawGroup(const fr::SettingGroup& p_Group, bool p_Heading) {
    const std::vector<const fr::SettingInfo*>& s_Rows = fr::SettingGroupRows(fr::BuiltSettings(), p_Group);

    if (s_Rows.empty())
        return;

    if (p_Heading) {
        // A group's fold-out: a framed, full-width tap target.
        const auto s_New = std::count_if(s_Rows.begin(), s_Rows.end(), [this](const fr::SettingInfo* p_Info) {
            return std::find(m_New.begin(), m_New.end(), p_Info) != m_New.end();
        });
        const std::string s_Label = fmt::format("{0}{1}###settings-group-{0}", p_Group.name,
                                                s_New > 0 ? fmt::format(" ({} new)", s_New) : std::string());
        const bool s_WasOpen = m_Open.contains(&p_Group);
        bool s_Now = false;
        {
            const InputBlock s_Block(Guarded());
            ImGui::SetNextItemOpen(s_WasOpen);
            s_Now = ImGui::CollapsingHeader(s_Label.c_str());
        }

        // Opening or closing moves every row below it.
        if (s_Now != s_WasOpen && Accept()) {
            if (s_Now)
                m_Open.insert(&p_Group);
            else
                m_Open.erase(&p_Group);
        }

        if (!m_Open.contains(&p_Group))
            return;
    }

    ImGui::PushID(&p_Group);

    if (const std::string_view s_Intro = fr::SettingGroupIntro(fr::BuiltSettings(), p_Group); !s_Intro.empty())
        WrappedTextAvail(s_Intro);

    // The extension may draw the group's rows itself (the Randomizer's variant chances under their maps).
    if (!m_Extension || !m_Extension->DrawGroupRows(*this, p_Group, s_Rows))
        DrawRows(p_Group, s_Rows);

    ImGui::PopID();
    ImGui::Spacing();
}

void SettingsMenu::DrawRows(const fr::SettingGroup& p_Group, const std::vector<const fr::SettingInfo*>& p_Rows) {
    for (const fr::SettingInfo* s_Info : p_Rows) {
        bool s_ParentOn = true;
        const std::string_view s_ParentKey = fr::SettingParent(fr::BuiltSettings(), *s_Info);
        const fr::SettingInfo* s_Parent = s_ParentKey.empty() ? nullptr : fr::FindSetting(s_ParentKey);

        if (s_Parent)
            s_ParentOn = fr::SettingChecked(*s_Parent, FrameValue(*s_Parent));

        // Set by another switch of this group while that one and its own parent are on (Blend start chance under
        // Even starting locations and Start blended in): disabled, with its note under it. With its parent off, it is
        // disabled for that instead.
        bool s_Locked = false;

        if (s_ParentOn && !s_Info->lockedBy.empty()) {
            if (const fr::SettingInfo* s_By = fr::FindSetting(s_Info->lockedBy))
                s_Locked = fr::SettingBoolOr(*s_By, FrameValue(*s_By));
        }

        // Indented under its switch when the switch shows in this group.
        DrawRow(*s_Info, FrameValue(*s_Info), FramePending(*s_Info), s_ParentOn, m_FrameLive,
                UnderItsSwitch(*s_Info, p_Group), {}, s_Locked);
    }
}

void SettingsMenu::Tooltip(const fr::SettingInfo& p_Info, bool p_Live, std::string_view p_Choice) {
    ImGui::BeginTooltip();
    // Wrapped at spaces only (WrappedText), never inside a word.
    const float s_Width = WrapWidthTo(ImGui::GetFontSize() * kTooltipWrapEms);
    WrappedText(fr::SettingLabel(fr::BuiltSettings(), p_Info), s_Width);

    if (!p_Choice.empty())
        WrappedText(fmt::format("Chosen: {}", p_Choice), s_Width);

    ImGui::Separator();
    WrappedText(fr::SettingHelp(fr::BuiltSettings(), p_Info), s_Width);

    if (m_Extension)
        m_Extension->Tooltip(p_Info);

    if (const std::string s_OnlyWith = OnlyWithNote(p_Info); !s_OnlyWith.empty())
        WrappedText(s_OnlyWith, s_Width);

    if (!p_Info.lockedBy.empty()) {
        if (const fr::SettingInfo* s_By = fr::FindSetting(p_Info.lockedBy))
            WrappedText(fmt::format("Set by \"{}\" while it is on.", fr::SettingLabel(fr::BuiltSettings(), *s_By)),
                        s_Width);
    }

    WrappedText(fmt::format("Default: {}", ValueLabel(p_Info, p_Info.def)), s_Width);
    const std::string_view s_When =
        fr::SettingAppliesText(fr::BuiltSettings(), fr::SettingAppliesWhile(p_Info.applies, p_Live));
    WrappedText(fmt::format("A change takes effect {}.", s_When), s_Width);
    WrappedTextDisabled(fmt::format("Settings file key: {}", p_Info.key), s_Width);
    ImGui::EndTooltip();
}

void SettingsMenu::DrawRow(const fr::SettingInfo& p_Info, const std::string& p_Value, bool p_Pending, bool p_ParentOn,
                           bool p_Live, bool p_Indent, std::string_view p_Shown, bool p_Locked) {
    // Checked as the row starts, so a guard armed by a row above in this frame already holds.
    const bool s_Blocked = Guarded();
    const InputBlock s_Block(s_Blocked);
    const std::string s_Key(p_Info.key);
    // The extension's marks after the label, and whether it disables the row (a variant that can't come up:
    // marked, disabled, its slider and label grayed out as a locked checkbox is).
    const std::string_view s_Mark = m_Extension ? m_Extension->Mark(p_Info, {}) : std::string_view();
    const bool s_Unusable = m_Extension && m_Extension->ChoiceDisabled(p_Info, {});
    const std::string_view s_Shown = p_Shown.empty() ? fr::SettingLabel(fr::BuiltSettings(), p_Info) : p_Shown;
    const std::string s_Label = fmt::format("{}{}", s_Shown, s_Mark);
    const std::optional<std::string_view> s_RowLock = RowLock(p_Info);
    // Its switch off, unavailable, set by another switch (p_Locked) or decided outside the settings: disabled as one.
    const bool s_Disabled = !p_ParentOn || s_Unusable || p_Locked || s_RowLock;
    ImGui::PushID(s_Key.c_str());

    if (p_Indent)
        ImGui::Indent();

    // Ended before the tooltip, which would draw dimmed under it.
    std::optional<DisabledScope> s_Off(std::in_place, s_Disabled, s_Blocked);

    const ImGuiStyle& s_Style = ImGui::GetStyle();
    // A Now row is never pending, so it never shows a mark.
    const fr::SettingApplies s_Applies = fr::SettingAppliesWhile(p_Info.applies, p_Live);
    const std::string s_PendingText =
        fmt::format("{} {}", s_Applies == fr::SettingApplies::Restart ? ICON_MD_RESTART_ALT : ICON_MD_SCHEDULE,
                    fr::SettingTimingWordsOf(fr::BuiltSettings(), s_Applies).mark);
    const bool s_New = m_MarkNew && std::find(m_New.begin(), m_New.end(), &p_Info) != m_New.end();
    // The marks after the label on its line: the help mark and, for a new setting or a saved change, its mark.
    const float s_Marks = s_Style.ItemSpacing.x + ImGui::CalcTextSize(ICON_MD_HELP_OUTLINE).x +
                          (s_New ? s_Style.ItemSpacing.x + ImGui::CalcTextSize(kNewMark).x : 0.0f) +
                          (p_Pending ? s_Style.ItemSpacing.x + ImGui::CalcTextSize(s_PendingText.c_str()).x : 0.0f);
    const float s_Width = std::max(120.0f, ImGui::GetContentRegionAvail().x * kWidgetShare);
    const std::vector<fr::SettingListOption> s_Options = fr::SettingListOptions(fr::BuiltSettings(), p_Info);
    // The widget drew the label itself (a checkbox whose label fits on the line, a checklist's
    // header); otherwise the label follows the widget, wrapped (below the switch).
    bool s_LabelDrawn = false;
    // A choice shortened to fit its box: the tooltip shows it whole.
    std::string s_ShortenedChoice;

    // A checkbox: every Bool, and a choice drawn as one (the lockpick grant: nails or off).
    const bool s_Checkbox = fr::SettingIsCheckbox(p_Info);

    switch (s_Checkbox ? fr::SettingType::Bool : p_Info.type) {
        case fr::SettingType::Bool: {
            bool s_On = !s_RowLock && fr::SettingChecked(p_Info, p_Value);
            s_LabelDrawn = ImGui::GetFrameHeight() + s_Style.ItemInnerSpacing.x +
                               ImGui::CalcTextSize(s_Label.c_str()).x + s_Marks <=
                           ImGui::GetContentRegionAvail().x;

            if (ImGui::Checkbox(s_LabelDrawn ? s_Label.c_str() : "##value", &s_On) && Accept())
                Commit(p_Info, fr::SettingCheckedValue(p_Info, s_On));

            break;
        }

        case fr::SettingType::Int:
        case fr::SettingType::Number: {
            const auto s_Editing = m_Editing.find(s_Key);
            double s_Value = fr::SettingNumberOr(p_Info, s_Editing != m_Editing.end() ? s_Editing->second : p_Value);
            ImGuiSliderFlags s_Flags = ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput;

            if (p_Info.logScale)
                s_Flags |= ImGuiSliderFlags_Logarithmic;

            ImGui::SetNextItemWidth(s_Width);

            // Every slider moves in its row's steps (5% for most percents, 50 merces, ...):
            // exact values are hard to hit on the touchscreen, and the d-pad moves one
            // step. The slider runs over the steps and shows the value, so it never shows
            // one between them. A value typed in the ini off the steps (33) shows as is
            // until moved.
            int s_Step = fr::SettingStepIndex(p_Info, s_Value);
            const double s_StepValue = fr::SettingStepValue(p_Info, s_Step);
            const double s_ShownValue = fr::SameSettingValue(p_Info, fr::NormalizeSettingNumber(p_Info, s_Value),
                                                             fr::FormatSettingNumber(s_Value))
                                            ? s_StepValue
                                            : s_Value;
            std::string s_Shown =
                fmt::format("{:.{}f}{}{}", s_ShownValue, Decimals(p_Info), p_Info.unit.empty() ? "" : " ", p_Info.unit);
            // The slider's text is a printf format: a percent sign is written twice.
            for (size_t i = s_Shown.find('%'); i != std::string::npos; i = s_Shown.find('%', i + 2))
                s_Shown.insert(i, 1, '%');

            if (ImGui::SliderInt("##value", &s_Step, 0, fr::SettingStepCount(p_Info), s_Shown.c_str(), s_Flags))
                m_Editing[s_Key] = fr::NormalizeSettingNumber(p_Info, fr::SettingStepValue(p_Info, s_Step));

            // A slider takes the drag (a vertical swipe on it does not scroll).
            TouchScroll::KeepItemDrag();

            // Written once, when the slider is let go (the SDK rewrites the ini on every write).
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                if (const auto s_It = m_Editing.find(s_Key); s_It != m_Editing.end()) {
                    if (!fr::SameSettingValue(p_Info, s_It->second, p_Value))
                        Commit(p_Info, s_It->second);

                    m_Editing.erase(s_It);
                }
            }
            else if (!ImGui::IsItemActive()) {
                m_Editing.erase(s_Key);
            }

            break;
        }

        case fr::SettingType::Choice: {
            const std::vector<std::string_view> s_Choices = fr::SettingChoices(p_Info);
            const int s_Index = fr::SettingChoiceIndex(p_Info, p_Value);
            const std::string s_Preview =
                s_Index < 0
                    ? fmt::format("{} (not a choice)", p_Value)
                    : fmt::format("{}{}", fr::SettingChoiceLabel(fr::BuiltSettings(), p_Info, s_Choices[s_Index]),
                                  m_Extension ? m_Extension->Mark(p_Info, s_Choices[s_Index]) : std::string_view());
            // Wide enough for the longest choice when the row has room (two thirds of it at
            // most, leaving the rest to the label); a choice that still does not fit is
            // shortened at a word, with "...", and shown whole in the tooltip.
            float s_Widest = ImGui::CalcTextSize(s_Preview.c_str()).x;

            for (const std::string_view s_Choice : s_Choices)
                s_Widest = std::max(
                    s_Widest,
                    ImGui::CalcTextSize(fr::SettingChoiceLabel(fr::BuiltSettings(), p_Info, s_Choice).c_str()).x);

            const float s_Chrome = 2.0f * s_Style.FramePadding.x + ImGui::GetFrameHeight();
            const float s_ComboWidth =
                std::clamp(s_Widest + s_Chrome, s_Width, std::max(s_Width, ImGui::GetContentRegionAvail().x * 0.66f));
            const std::string s_Shown = FitText(s_Preview, s_ComboWidth - s_Chrome);

            if (s_Shown != s_Preview)
                s_ShortenedChoice = s_Preview;

            ImGui::SetNextItemWidth(s_ComboWidth);

            if (ImGui::BeginCombo("##value", s_Shown.c_str())) {
                m_ComboOpen = true;

                for (size_t i = 0; i < s_Choices.size(); ++i) {
                    const bool s_Selected = static_cast<int>(i) == s_Index;
                    // A choice the extension disables (a variant that can't come up, in variant_force's list) is
                    // listed, but can't be chosen.
                    const bool s_Unavailable = m_Extension && m_Extension->ChoiceDisabled(p_Info, s_Choices[i]);
                    const std::string s_Name =
                        fmt::format("{}{}", fr::SettingChoiceLabel(fr::BuiltSettings(), p_Info, s_Choices[i]),
                                    m_Extension ? m_Extension->Mark(p_Info, s_Choices[i]) : std::string_view());
                    const ImGuiSelectableFlags s_Flags =
                        s_Unavailable ? ImGuiSelectableFlags_Disabled : ImGuiSelectableFlags_None;

                    // The list closes over the rows below it: they ignore the rest of the tap.
                    if (ImGui::Selectable(s_Name.c_str(), s_Selected, s_Flags)) {
                        ArmGuard();

                        if (!s_Selected)
                            Commit(p_Info, std::string(s_Choices[i]));
                    }

                    if (s_Selected)
                        ImGui::SetItemDefaultFocus();
                }

                ImGui::EndCombo();
            }

            break;
        }

        case fr::SettingType::List: {
            if (!s_Options.empty()) {
                // A header that unfolds the checkboxes (drawn below the row's marks).
                const size_t s_Checked = fr::SettingListIds(fr::BuiltSettings(), p_Info, p_Value).size();
                const std::string s_Header = fmt::format("{} ({} checked)###{}", s_Label, s_Checked, s_Key);
                ImGui::SetNextItemOpen(m_ListOpen[s_Key]);
                const bool s_Now = ImGui::TreeNodeEx(s_Header.c_str(), ImGuiTreeNodeFlags_NoTreePushOnOpen);

                // Unfolding or folding moves every row below it.
                if (s_Now != m_ListOpen[s_Key] && Accept()) {
                    m_ListOpen[s_Key] = s_Now;
                }

                s_LabelDrawn = true;
                break;
            }

            const auto s_Editing = m_Editing.find(s_Key);
            const std::string& s_Text = s_Editing != m_Editing.end() ? s_Editing->second : p_Value;
            char s_Buffer[512] {};
            std::memcpy(s_Buffer, s_Text.data(), std::min(s_Text.size(), sizeof(s_Buffer) - 1));
            ImGui::SetNextItemWidth(s_Width);

            if (ImGui::InputText("##value", s_Buffer, sizeof(s_Buffer)))
                m_Editing[s_Key] = s_Buffer;

            // A text field takes the drag (it selects text).
            TouchScroll::KeepItemDrag();

            // Written when the field is left (Enter or a tap elsewhere).
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                if (const auto s_It = m_Editing.find(s_Key); s_It != m_Editing.end()) {
                    if (s_It->second != p_Value)
                        Commit(p_Info, s_It->second);

                    m_Editing.erase(s_It);
                }
            }
            else if (!ImGui::IsItemActive()) {
                m_Editing.erase(s_Key);
            }

            break;
        }
    }

    // A disabled row still shows its tooltip.
    constexpr ImGuiHoveredFlags kRowHover = ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled;
    bool s_Hovered = ImGui::IsItemHovered(kRowHover);

    if (!s_LabelDrawn) {
        // After the widget, wrapped at spaces to the room the marks leave, so a long label
        // goes on in a second line instead of being cut off at the window's edge (never
        // inside a word; its lines are one item, so a tap on any of them counts).
        ImGui::SameLine(0.0f, s_Style.ItemInnerSpacing.x);
        const float s_Room = std::max(ImGui::GetContentRegionAvail().x - s_Marks, ImGui::GetFontSize() * 6.0f);
        WrappedText(s_Label, s_Room);
        s_Hovered = s_Hovered || ImGui::IsItemHovered(kRowHover);

        // A checkbox's label toggles it, as the checkbox's own label does.
        if (s_Checkbox && !s_Disabled && Tapped() && Accept()) {
            const bool s_On = !fr::SettingChecked(p_Info, p_Value);
            Commit(p_Info, fr::SettingCheckedValue(p_Info, s_On));
        }
    }

    s_Off.reset();

    if (s_Hovered)
        Tooltip(p_Info, p_Live, s_ShortenedChoice);

    // The help mark: a tap shows the tooltip without touching the setting.
    ImGui::SameLine();
    ImGui::TextDisabled(ICON_MD_HELP_OUTLINE);

    if (ImGui::IsItemHovered())
        Tooltip(p_Info, p_Live, s_ShortenedChoice);

    if (s_New) {
        ImGui::SameLine();
        ImGui::TextColored(kGoodColor, "%s", kNewMark);
    }

    if (p_Pending) {
        ImGui::SameLine();
        ImGui::TextColored(kPendingColor, "%s", s_PendingText.c_str());

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Saved; the mod uses it %s.",
                              std::string(fr::SettingAppliesText(fr::BuiltSettings(), s_Applies)).c_str());
    }

    // Why it is disabled, in words on its own line: a disabled row's tooltip can't be reached with a controller,
    // and the graying alone is easy to miss.
    if (p_Locked && !p_Info.lockedNote.empty())
        WrappedTextDisabled(p_Info.lockedNote, ImGui::GetContentRegionAvail().x);

    if (s_RowLock)
        WrappedTextDisabled(*s_RowLock, ImGui::GetContentRegionAvail().x);
    else if (!p_ParentOn && (m_NoteSwitchOff || (m_Extension && m_Extension->NotesParentOff())))
        WrappedTextDisabled(OnlyWithNote(p_Info), ImGui::GetContentRegionAvail().x);

    if (!s_Options.empty() && m_ListOpen[s_Key])
        DrawChecklist(p_Info, p_Value, s_Blocked, s_Disabled);

    if (p_Indent)
        ImGui::Unindent();

    ImGui::PopID();
}

void SettingsMenu::DrawChecklist(const fr::SettingInfo& p_Info, const std::string& p_Value, bool p_Blocked,
                                 bool p_Disabled) {
    const std::set<int32_t> s_Ids = fr::SettingListIds(fr::BuiltSettings(), p_Info, p_Value);
    bool s_AnyLocked = false;
    // The ids of the list its limit also depends on, if any.
    std::optional<std::set<int32_t>> s_Other;

    if (const std::string_view s_OtherKey = fr::SettingListDependsOn(fr::BuiltSettings(), p_Info);
        !s_OtherKey.empty()) {
        if (const fr::SettingInfo* s_OtherInfo = fr::FindSetting(s_OtherKey)) {
            std::lock_guard s_Lock(m_Mutex);
            s_Other = fr::SettingListIds(fr::BuiltSettings(), *s_OtherInfo, ValueIn(m_Values, *s_OtherInfo));
        }
    }

    ImGui::Indent();

    for (const fr::SettingListOption& s_Option : fr::SettingListOptions(fr::BuiltSettings(), p_Info)) {
        bool s_On = s_Ids.contains(s_Option.id);
        // Checking it would leave the shuffle too few to pick from: the box stays unchecked. A checked box is never
        // locked, so a hand-edited list that leaves too few can still be fixed by unchecking.
        std::set<int32_t> s_With = s_Ids;
        s_With.insert(s_Option.id);
        const bool s_Locked =
            !s_On && !fr::SettingListLeavesEnough(fr::BuiltSettings(), p_Info, s_With, s_Other ? &*s_Other : nullptr);
        s_AnyLocked = s_AnyLocked || s_Locked;

        ImGui::PushID(s_Option.id);

        {
            const DisabledScope s_Off(p_Disabled || s_Locked, p_Blocked);

            // A choice in the unfolded list: the other boxes and rows ignore the rest of the tap.
            if (ImGui::Checkbox(s_Option.name.c_str(), &s_On) && Accept()) {
                Commit(p_Info, fr::SettingListToggle(fr::BuiltSettings(), p_Info, p_Value, s_Option.id, s_On));
            }
        }

        if (s_Locked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", std::string(fr::SettingListLockedTip(fr::BuiltSettings(), p_Info)).c_str());

        ImGui::PopID();
    }

    if (s_AnyLocked) {
        WrappedTextDisabled(fr::SettingListLockedFooter(fr::BuiltSettings(), p_Info), ImGui::GetContentRegionAvail().x);
    }

    ImGui::Unindent();
}
