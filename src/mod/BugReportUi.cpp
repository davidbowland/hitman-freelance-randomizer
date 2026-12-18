// The Report a bug tab: a description, the "When it happened" range, what goes in the file, the Create button and
// its result box (BugReportGlue.cpp does the work; BugReport.h has the text and the state).
#include "FreelancerRandomizer.h"

#include "ModLog.h"
#include "OverlayCallout.h"
#include "OverlayStyle.h"
#include "TouchScroll.h"
#include "WrappedText.h"

#include <IconsMaterialDesign.h>
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>

namespace {

// #A8A8A8 (5.5:1 on the window): the tab's helper lines, spans and reasons.
constexpr ImVec4 kSecondaryColor(168.0f / 255.0f, 168.0f / 255.0f, 168.0f / 255.0f, 1.00f);
// #808080 (3.3:1 on the window): the description box's and the radio circles' 1 px border.
constexpr ImVec4 kFieldBorderColor(128.0f / 255.0f, 128.0f / 255.0f, 128.0f / 255.0f, 1.00f);

// The description box's height, in lines.
constexpr float kDescriptionLines = 5.0f;
// How often the spans' "now" moves on.
constexpr double kRowsRefreshSeconds = 1.0;

constexpr std::string_view kModOff = "The mod is off. You can still report a bug with its logs.";
constexpr std::string_view kIntro =
    "Saw something wrong? Create a file with the mod's logs, then attach it to a bug report on GitHub.";
constexpr std::string_view kRangeHelper =
    "The file has every log either way. This tells the developer where to look first.";
constexpr std::string_view kPrivacy = "Bug reports on GitHub are public. The file leaves out your Windows username and "
                                      "account IDs, but keeps items, seeds, and play times.";
constexpr const char* kCreateLabel = ICON_MD_BUG_REPORT " Create bug report file";
constexpr const char* kCreatingLabel = ICON_MD_HOURGLASS_EMPTY " Creating\xE2\x80\xA6";

// A section heading, as the Status tab's: a divider with room above it.
void ReportHeading(const char* p_Name) {
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::SeparatorText(p_Name);
}

// The scoped ImGui pushes below end with their scope, so a throw from the controls between can't leave them open.
// Callout (OverlayCallout.h) is the exception: its ChannelsSplit, Indent and BeginGroup are not scoped, so a throw
// from inside its box leaves them open.

// ImGui::BeginDisabled for the scope.
class DisabledScope {
public:
    explicit DisabledScope(bool p_Disabled) { ImGui::BeginDisabled(p_Disabled); }
    ~DisabledScope() { ImGui::EndDisabled(); }
    DisabledScope(const DisabledScope&) = delete;
    DisabledScope& operator=(const DisabledScope&) = delete;
};

// One ImGui style variable for the scope.
class StyleVarScope {
public:
    StyleVarScope(ImGuiStyleVar p_Var, const ImVec2& p_Value) { ImGui::PushStyleVar(p_Var, p_Value); }
    ~StyleVarScope() { ImGui::PopStyleVar(); }
    StyleVarScope(const StyleVarScope&) = delete;
    StyleVarScope& operator=(const StyleVarScope&) = delete;
};

// The 1 px #808080 edge on the framed controls drawn in the scope.
class FieldBorderScope {
public:
    FieldBorderScope() {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_Border, kFieldBorderColor);
    }
    ~FieldBorderScope() {
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
    }
    FieldBorderScope(const FieldBorderScope&) = delete;
    FieldBorderScope& operator=(const FieldBorderScope&) = delete;
};

// An ImGui ID for the scope.
class IdScope {
public:
    explicit IdScope(int p_Id) { ImGui::PushID(p_Id); }
    explicit IdScope(const char* p_Id) { ImGui::PushID(p_Id); }
    ~IdScope() { ImGui::PopID(); }
    IdScope(const IdScope&) = delete;
    IdScope& operator=(const IdScope&) = delete;
};

// ImGui::Indent for the scope.
class IndentScope {
public:
    explicit IndentScope(float p_Width) : m_Width(p_Width) { ImGui::Indent(m_Width); }
    ~IndentScope() { ImGui::Unindent(m_Width); }
    IndentScope(const IndentScope&) = delete;
    IndentScope& operator=(const IndentScope&) = delete;

private:
    float m_Width;
};

// ImGui::PushTextWrapPos for the scope.
class TextWrapScope {
public:
    explicit TextWrapScope(float p_WrapPos) { ImGui::PushTextWrapPos(p_WrapPos); }
    ~TextWrapScope() { ImGui::PopTextWrapPos(); }
    TextWrapScope(const TextWrapScope&) = delete;
    TextWrapScope& operator=(const TextWrapScope&) = delete;
};

// A file path wrapped to p_Width: at spaces where it can, inside a folder name where one is wider than the line.
void PathText(const std::string& p_Path, float p_Width) {
    const TextWrapScope s_Wrap(ImGui::GetCursorPosX() + p_Width);
    ImGui::TextUnformatted(p_Path.c_str(), p_Path.c_str() + p_Path.size());
}

} // namespace

void FreelancerRandomizer::DrawReportTab(const OverlaySnapshot& p_Snapshot) {
    // The Steam Deck's touch sizes for this tab's body only (the tab strip above is the window's). Pushed outside the
    // guard, so they are popped even when the body throws.
    const bool s_Touch = ImGui::GetIO().DisplaySize.y <= fr::kTouchDisplayHeight;

    if (s_Touch) {
        const fr::ReportPaddingStyle s_Padding = fr::ReportPadding(ImGui::GetIO().DisplaySize.y);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(s_Padding.framePadding.x, s_Padding.framePadding.y));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(s_Padding.itemSpacing.x, s_Padding.itemSpacing.y));
    }

    Contained("bug report", "drawing the tab", [&] { DrawReportBody(p_Snapshot); });

    if (s_Touch)
        ImGui::PopStyleVar(2);
}

void FreelancerRandomizer::DrawReportBody(const OverlaySnapshot& p_Snapshot) {
    const double s_Now = ImGui::GetTime();

    // The logs are read when the tab opens and again when a mission marker was written since (a mission started or
    // ended), never every frame; a Create reads them too.
    if (const uint64_t s_Markers = m_MissionMarkers.load();
        (!m_ReportScanMarkers || *m_ReportScanMarkers != s_Markers) && StartReportScan())
        m_ReportScanMarkers = s_Markers;

    fr::BundleState s_State;
    std::shared_ptr<const fr::ReportLogSummary> s_Summary;
    std::string s_FormUrl;
    {
        std::lock_guard s_Lock(m_ReportMutex);
        s_State = m_Bundle;
        s_Summary = m_ReportSummary;
        s_FormUrl = m_ReportFormUrl;
    }

    // The choices' availability and spans: from a new read at once, otherwise once a second for "now".
    if (s_Summary != m_ReportRowsSummary || m_ReportRowsAt < 0.0 || s_Now < m_ReportRowsAt ||
        s_Now - m_ReportRowsAt >= kRowsRefreshSeconds) {
        m_ReportRowsSummary = s_Summary;
        m_ReportRowsAt = s_Now;
        const fr::LocalTime s_LocalNow = ReportNow().time;

        for (size_t i = 0; i < std::size(fr::kReportRanges); ++i) {
            // Before the first read: every choice, with no span.
            m_ReportRows[i] = s_Summary ? ReportRow {fr::Availability(fr::kReportRanges[i], *s_Summary),
                                                     fr::Span(fr::kReportRanges[i], *s_Summary, s_LocalNow)}
                                        : ReportRow {};
        }

        // The default until the player picks one, and in place of a pick the logs can't build.
        if (s_Summary) {
            const fr::RangeChoice s_Choice = fr::ReconcileRange(m_ReportRange, m_ReportRangePicked, *s_Summary);
            m_ReportRange = s_Choice.range;
            m_ReportRangePicked = s_Choice.picked;
        }
    }

    const bool s_Busy = fr::Busy(s_State);

    if (!p_Snapshot.enabled)
        WrappedTextAvail(kModOff, &kSecondaryColor);

    WrappedTextAvail(kIntro);

    ReportHeading("What happened");
    ImGui::TextUnformatted("Describe the bug (optional)");
    const ImGuiStyle& s_Style = ImGui::GetStyle();
    {
        const DisabledScope s_Disabled(s_Busy);
        {
            const FieldBorderScope s_Border;
            ImGui::InputTextMultiline(
                "##description", &m_ReportDescription,
                ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * kDescriptionLines + s_Style.FramePadding.y * 2.0f),
                ImGuiInputTextFlags_WordWrap);
        }
        // A text field takes the drag (it selects text, and the box scrolls itself).
        TouchScroll::KeepItemDrag();
    }

    ReportHeading("When it happened");
    WrappedTextAvail(kRangeHelper, &kSecondaryColor);
    DrawReportRanges(s_Busy);

    ReportHeading("What goes in the file");
    const std::string s_Where = fr::WhereText(p_Snapshot.scene, p_Snapshot.isMission);
    WrappedTextAvail(fmt::format("A zip with the mod's logs from this launch and the previous one, plus a summary: "
                                 "your description, Freelancer Randomizer {}, ZHMModSDK {}, the date and time, your "
                                 "settings, your other mods, and where you are ({}).",
                                 FR_VERSION, m_SdkVersion ? fr::VersionText(*m_SdkVersion) : std::string("unknown"),
                                 s_Where.empty() ? std::string("unknown") : s_Where));
    WrappedTextAvail(kPrivacy, &kSecondaryColor);

    ImGui::Spacing();

    // As wide as the wider label, so "Creating..." doesn't move what is beside it.
    const float s_ButtonWidth = std::max(ImGui::CalcTextSize(kCreateLabel).x, ImGui::CalcTextSize(kCreatingLabel).x) +
                                2.0f * s_Style.FramePadding.x;
    {
        const DisabledScope s_Disabled(s_Busy);
        const StyleVarScope s_Align(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
        // One ID for both labels.
        const std::string s_Label = std::string(s_Busy ? kCreatingLabel : kCreateLabel) + "###create";

        // A double tap makes one file: the debounce, then Busy until the zip is done.
        if (ImGui::Button(s_Label.c_str(), ImVec2(s_ButtonWidth, 0.0f)) && m_ReportDebounce.Accept(s_Now))
            StartBundle(SnapshotReportInputs(p_Snapshot), s_Now);
    }

    // After a second of making the zip: how far it got.
    if (const std::string s_Progress = fr::ProgressText(s_State, s_Now); !s_Progress.empty()) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        WrappedTextAvail(s_Progress, &kSecondaryColor);
    }

    DrawReportResult(s_State, s_FormUrl, p_Snapshot);
}

void FreelancerRandomizer::DrawReportRanges(bool p_Busy) {
    const ImGuiStyle& s_Style = ImGui::GetStyle();
    // Where a radio's label starts: its reason line goes under the label.
    const float s_LabelIndent = ImGui::GetFrameHeight() + s_Style.ItemInnerSpacing.x;

    for (size_t i = 0; i < std::size(fr::kReportRanges); ++i) {
        const fr::ReportRange s_Range = fr::kReportRanges[i];
        const ReportRow& s_Row = m_ReportRows[i];
        const std::string s_Name(fr::Label(s_Range));

        const IdScope s_Id(static_cast<int>(i));
        {
            const DisabledScope s_Disabled(p_Busy || !s_Row.availability.available);
            const FieldBorderScope s_Border;

            // Picking the same range twice is harmless: no debounce.
            if (ImGui::RadioButton(s_Name.c_str(), m_ReportRange == s_Range)) {
                m_ReportRange = s_Range;
                m_ReportRangePicked = true;
            }
        }

        // Outside the disabled block, so the span keeps its full color while a zip is made; an unavailable row has
        // none.
        if (s_Row.availability.available && !s_Row.span.empty()) {
            ImGui::SameLine();
            WrappedTextAvail(s_Row.span, &kSecondaryColor);
        }

        // Outside the disabled block too, so the reason keeps its full color.
        if (!s_Row.availability.available) {
            const IndentScope s_Indent(s_LabelIndent);
            WrappedTextAvail(s_Row.availability.reason, &kSecondaryColor);
        }
    }
}

// Under the Create button until the next Create, through closing the tab or the overlay.
void FreelancerRandomizer::DrawReportResult(const fr::BundleState& p_State, const std::string& p_FormUrl,
                                            const OverlaySnapshot& p_Snapshot) {
    if (p_State.kind == fr::BundleKind::Created) {
        const IdScope s_Id("fr-report-created");
        Callout(kGoodColor, [&](float p_Width) {
            CalloutHeading(kGoodColor, ICON_MD_CHECK_CIRCLE, "Bug report file created", p_Width);
            PathText(p_State.path, p_Width);

            if (p_State.createdBefore)
                WrappedText("New file created. The earlier one is still in the folder.", p_Width);

            if (ImGui::Button(ICON_MD_FOLDER_OPEN " Open folder") && m_ReportDebounce.Accept(ImGui::GetTime()))
                OpenReportFolder(p_State.path);

            ImGui::SameLine();

            if (ImGui::Button(ICON_MD_OPEN_IN_NEW " Open GitHub bug form") &&
                m_ReportDebounce.Accept(ImGui::GetTime()) && !p_FormUrl.empty())
                OpenUrl("bug report", "the GitHub bug form", p_FormUrl);

            WrappedText("On the GitHub form, drag the zip into the Logs box, then submit the report.", p_Width);
            WrappedText("Changed something above? Create the file again to make a new one.", p_Width, &kSecondaryColor);
        });
    }
    else if (p_State.kind == fr::BundleKind::Failed) {
        const fr::FailureMessage s_Message = fr::FailureText(p_State.error, p_State.drive);
        const IdScope s_Id("fr-report-failed");
        Callout(kNotableColor, [&](float p_Width) {
            CalloutHeading(kNotableColor, ICON_MD_ERROR_OUTLINE, "Couldn't create the bug report file", p_Width);
            WrappedText(s_Message.reason, p_Width);
            WrappedText(s_Message.helper, p_Width, &kSecondaryColor);

            if (ImGui::Button(ICON_MD_REFRESH " Try again") && m_ReportDebounce.Accept(ImGui::GetTime()))
                StartBundle(SnapshotReportInputs(p_Snapshot), ImGui::GetTime());
        });
    }
}
