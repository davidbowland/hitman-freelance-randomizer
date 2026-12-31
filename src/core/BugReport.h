#pragma once

// The bug report's parts that need no Windows: reading the mod's log lines and its mission markers, the six ranges
// the player picks from (and why one can't be picked), the log slice for a range, the redaction the zip's logs (and
// report.txt's context) go through, report.txt, the prefilled GitHub form link, the zip's name and entries, and the
// Create button's state. src/mod/BugReportGlue.cpp reads the files and the clock and calls these;
// src/mod/BugReportUi.cpp draws them.
//
// Log lines are "[YYYY-MM-DD HH:MM:SS.mmm] text" (src/common/ModLog.cpp), stamped in local time with no UTC offset,
// so every time here is a local one: the caller passes "now" in local time, and report.txt records the offset.

#include "Edition.h"
#include "Scene.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fr {

struct ModSettings; // ModSettings.h

// A local wall-clock time, to the millisecond.
using LocalTime = std::chrono::local_time<std::chrono::milliseconds>;

// --- Log lines ---

// The time a log line is stamped with, or empty when it doesn't start with a valid "[YYYY-MM-DD HH:MM:SS.mmm] ".
std::optional<LocalTime> LogLineTime(std::string_view p_Line);

// The line's text after its time stamp (the whole line when it has none).
std::string_view LogLineText(std::string_view p_Line);

// p_Text up to and including its last '\n', so a line the logger is part-way through writing is left out. Empty
// when it has no '\n'.
std::string CompleteLines(std::string p_Text);

// The log files to read, by name in the mod's folder.
struct ReportLogNames {
    std::string current;  // this launch's
    std::string previous; // the launch before's
};

// ModLog.cpp renames the last launch's log to <base>.prev.log; when it can't, it leaves it as <base>.log and writes
// <base>.new.log. So .new.log is this launch's (and .log the previous one) when it exists and was written no earlier
// than .log (or .log's time can't be read); an older one is left from an earlier launch, and then .log and .prev.log
// are read. p_Base: the edition's modName ("FreelancerEssentials"). p_LogTime, p_NewTime: the last write times of
// .log and .new.log on any one clock, empty when the file is missing or its time can't be read.
ReportLogNames ChooseLogNames(std::string_view p_Base, std::optional<int64_t> p_LogTime,
                              std::optional<int64_t> p_NewTime);

// The lines the mod always writes (not a log topic, so log_missions and the topic cap never drop them) when a
// mission loads and when its scene clears: "mission marker: start <map>" and "mission marker: end". A Freelancer
// mission or, in Backup Investigations and Loud Footsteps, one of any MissionKind but None.
// The ranges find missions by them.
std::string MissionStartLine(std::string_view p_Map);
std::string MissionEndLine();

// The map a start marker names, or empty when the line isn't one. Takes a log line, with or without its stamp.
std::optional<std::string> ParseMissionStart(std::string_view p_Line);
// The line is an end marker (with or without its stamp).
bool IsMissionEnd(std::string_view p_Line);

// --- Ranges ---

// The "When it happened" choices, in the order the tab lists them.
enum class ReportRange : uint8_t {
    Last10Min,
    LastHour,
    ThisMission,
    PreviousMission,
    ThisLaunch,
    PreviousLaunch,
};

inline constexpr ReportRange kReportRanges[] = {
    ReportRange::Last10Min,       ReportRange::LastHour,   ReportRange::ThisMission,
    ReportRange::PreviousMission, ReportRange::ThisLaunch, ReportRange::PreviousLaunch,
};

// "Last 10 minutes", "Last hour", "This mission", "Previous mission", "This game launch", "Previous game launch".
std::string_view Label(ReportRange p_Range);

// The tab's "What goes in the file" line: the zip holds the mod's log from p_Range and the summary, with the
// edition's displayName and version, the SDK version and where the player is ("unknown" for any of them given
// empty).
std::string ContentsText(Edition p_Edition, ReportRange p_Range, std::string_view p_Version, std::string_view p_Sdk,
                         std::string_view p_Where);

// The text of the mod's logs: this launch's (<modName>.log, or .new.log) and the launch before's
// (.prev.log, or .log when this launch writes .new.log). An empty previous log counts as none.
struct ReportLogs {
    std::string_view current;
    std::optional<std::string_view> previous;
};

// A log read once: its lines, their stamps, its "config:" lines and its missions. The views point into the log's
// text, which must outlive it.
struct ParsedLog {
    struct Mission {
        size_t begin = 0;   // the start marker's line
        size_t end = 0;     // one past the mission's last line
        bool ended = false; // it has an end marker
    };

    std::string_view text;
    std::vector<std::string_view> lines;
    std::vector<std::optional<LocalTime>> stamps; // each line's own stamp, or empty when it has none
    std::vector<size_t> stamped;                  // the lines with a stamp, in order
    std::vector<size_t> configLines;              // the lines whose text starts with "config:", in order
    std::vector<Mission> missions;
};

// Both logs, parsed once per read (the tab keeps only their Summarize, not the parse or the text).
struct ParsedLogs {
    ParsedLog current;
    std::optional<ParsedLog> previous; // empty when there is no previous log, or it is empty
};

ParsedLogs Parse(const ReportLogs& p_Logs);

struct RangeAvailability {
    bool available = true;
    // When unavailable: the line the tab shows under the choice.
    std::string_view reason;
};

// Whether the range can be built from these logs. Last 10 minutes, Last hour and This game launch always can.
// This mission needs a mission in this launch's log ("Unavailable: play a mission first"). Previous mission is the
// newest mission before This mission: the second-newest in this launch's log, or, when this log has one mission or
// none, the previous log's newest. It is unavailable with "Unavailable: play a mission first" when neither log has a
// mission, and with "Unavailable: the mod has logged only one mission" when the only mission in either log is This
// mission. Previous game launch needs a previous log ("Unavailable: the mod has no logs from an earlier launch").
RangeAvailability Availability(ReportRange p_Range, const ParsedLogs& p_Logs);

// This mission when it is available, otherwise Last 10 minutes.
ReportRange DefaultRange(const ParsedLogs& p_Logs);

// The times the range covers, as the tab shows them: "9:35 PM – now", "9:31 PM – now (14 min)" (a mission still
// running, the minutes left out under one), "8:52 PM – 9:24 PM", "Dec 17, 1:00 PM – 4:12 PM" (a start on another
// day than p_Now carries its date; an end on another day than its start carries its own). Empty when the range is
// unavailable.
std::string Span(ReportRange p_Range, const ParsedLogs& p_Logs, LocalTime p_Now);

// What the tab needs from the logs, without their text: each range's availability and the stamps its span is made
// from, and the default range. The tab keeps this between reads; the zip reads the logs again.
struct ReportRangeSummary {
    RangeAvailability availability;
    std::optional<LocalTime> start; // the first stamp (mission and launch ranges); empty when there is none
    std::optional<LocalTime> end;   // the last stamp; empty while the range runs to now (This mission, This launch)
};

struct ReportLogSummary {
    std::array<ReportRangeSummary, std::size(kReportRanges)> ranges {}; // in kReportRanges' order
    ReportRange defaultRange = ReportRange::Last10Min;
};

ReportLogSummary Summarize(const ParsedLogs& p_Logs);

// The same as Availability and Span on the logs the summary was made from.
RangeAvailability Availability(ReportRange p_Range, const ReportLogSummary& p_Logs);
std::string Span(ReportRange p_Range, const ReportLogSummary& p_Logs, LocalTime p_Now);

// The tab's range once the logs are read again.
struct RangeChoice {
    ReportRange range = ReportRange::Last10Min;
    bool picked = false; // the player picked it (until then the selection follows the default)
};

// p_Selected while the player picked it and the logs can build it; otherwise the logs' default range, not picked.
RangeChoice ReconcileRange(ReportRange p_Selected, bool p_Picked, const ReportLogSummary& p_Logs);

// The log lines for the range, each ending in '\n':
// - Last 10 minutes, Last hour: the lines stamped at or after p_Now minus the window (a line with no stamp goes
//   with the stamped line before it): the previous launch's, when it has any there, then this launch's.
// - This mission: this launch's newest mission, from its start marker through its end marker, or through the end
//   of the log (or the next start marker) when it has none.
// - Previous mission: the mission before that one (see Availability), from the log it is in.
// - This game launch, Previous game launch: the whole log.
// Each log's part begins with its session header, when the part doesn't already hold it: the log's first line
// (the version line) and its newest block of "config:" lines at or before the part's first line (config lines
// logged less than 2 s apart): the settings in effect when the part starts. Empty when the range is unavailable.
std::string SliceLog(ReportRange p_Range, const ParsedLogs& p_Logs, LocalTime p_Now);

// --- Redaction ---

// p_Text with personal data replaced, the rest of each line kept:
// - the user name in a home folder path, ignoring case, with either slash (or a run of them, as JSON escapes
//   them), after any drive letter or a \\?\ prefix: <drive>:\Users\<name>, and \home\<name>, \var\home\<name>,
//   \media\<name> and \run\media\<name> at a path's root or after a drive letter (Proton's Z:), become ...\<user>.
//   The name runs to a slash, a control character, a double quote, one of <>|?*: (none of which a folder name can
//   hold) or " (" (a note after the path, as in "C:\Users\erin (error 5)"), so "Dan O'Neil" and "John Smith" are
//   each one name;
// - p_UsernameLeaf (the Windows user name) wherever it is a whole word, ignoring ASCII case, when it has at least
//   4 characters. A letter right after a backslash starts a word, for JSON escapes such as "\nbobby";
// - the string value of every JSON member whose key ends in UserId, ProfileId, PlayerId or AccountId (ignoring
//   case, any spacing around the colon, quotes escaped or not) becomes "<redacted>". A value not closed on its own
//   line is kept.
std::string Redact(std::string_view p_Text, std::string_view p_UsernameLeaf);

// --- report.txt ---

// What the report says about the game and the mod, gathered by the caller.
struct ReportContext {
    Edition edition = Edition::Randomizer;    // the one reporting: it names the report
    const ModSettings* modSettings = nullptr; // its settings, which the report lists in their order (null: none)
    std::string modVersion;                   // "1.4.2"
    std::string sdkVersion;                   // ZHMModSDK's
    std::string platform;                     // "Windows", or "Linux (Proton, Wine 9.0)"
    std::string map;                          // the current or last map, as WhereText gives it; empty when unknown
    bool freelancerMission = false;
    std::string scene; // that map's scene path; reported for a campaign or escalation mission
    // The current or last scene's; reported by the editions that work outside Freelancer
    // (WorksOutsideFreelancer), in place of freelancerMission.
    MissionKind missionKind = MissionKind::None;
    LocalTime localTime {};   // when the report was made
    int utcOffsetMinutes = 0; // local time minus UTC
    // The edition's settings file's [settings] values by key. Only the keys modSettings has are reported.
    std::map<std::string, std::string, std::less<>> settings;
    std::vector<std::string> otherMods; // EnabledMods
};

// Where the player is, for the tab's summary, report.txt's map and the form's "where": "Mumbai: Freelancer mission
// (mild)" for a Freelancer map's scene (its name from fr::FindFreelancerMap) in a mission, "Mumbai (mild)" for one
// outside a mission, "Safehouse", "Main menu", the mission folder's name ("paris", the folder under scenes/missions)
// for a campaign or escalation scene (p_Kind), and for any other scene its path (with " (Freelancer mission)" in a
// mission). Empty when p_Scene is empty.
std::string WhereText(std::string_view p_Scene, bool p_FreelancerMission, MissionKind p_Kind);

// "campaign", "escalation", "Freelancer", or "none" (a mission type Backup Investigations and Loud
// Footsteps don't run in, or no mission).
std::string_view MissionKindText(MissionKind p_Kind);

// "UTC-05:00", "UTC+05:30".
std::string UtcOffsetText(int p_Minutes);

// report.txt: "<displayName> bug report", the description (trimmed; "(no description given)" when empty), then the
// context: "<displayName>: <version>", SDK, platform, map (with a "Scene:" line for a campaign or escalation
// mission), whether it was a Freelancer mission (or, in Backup Investigations and Loud Footsteps, its mission kind),
// the local time with its UTC offset, the range with its span, the settings (the edition's rows, in its Settings tab's
// order), and the other mods. The description is kept as the player wrote it, as the form link has it; the context goes
// through Redact with no user name.
std::string ReportText(const ReportContext& p_Context, std::string_view p_Description, ReportRange p_Range,
                       std::string_view p_Span);

// The other mods ZHMModSDK loads: the section names of its mods.ini (one section per enabled mod), in file order,
// without "sdk" and p_OwnMod, this edition's modName (ignoring case). The other editions are listed when
// enabled.
std::vector<std::string> EnabledMods(std::string_view p_ModsIniText, std::string_view p_OwnMod);

// --- The GitHub bug form ---

// Values for the bug form's fields, by their ids in .github/ISSUE_TEMPLATE/bug_report.yml.
struct GitHubFormFields {
    std::string edition;      // the "Which mod?" option: the edition's displayName
    std::string whatHappened; // what-happened
    std::string when;
    std::string where;
    std::string version;
    std::string otherMods; // other-mods
};

// The form's fields from a report: the edition, the description, the range with its span and the report's date and
// time, the map (as WhereText gives it), the mod version, and the other mods.
GitHubFormFields FormFieldsFor(const ReportContext& p_Context, std::string_view p_Description, ReportRange p_Range,
                               std::string_view p_Span);

// The longest form link made: the handlers ShellExecute opens a link with can cut one near 2,083 characters.
inline constexpr size_t kMaxFormUrlChars = 2000;

// The bug form's link with the fields prefilled (empty ones left out), each value's UTF-8 bytes percent-encoded
// (unreserved characters kept), so the link is ASCII. Over kMaxFormUrlChars, what-happened is left out (report.txt
// still has it); still over, other-mods is cut short.
std::string GitHubFormUrl(const GitHubFormFields& p_Fields);

// --- The zip ---

// "<p_Base>-bug-20261218-214512.zip" (p_Base: the edition's modName, "FreelancerEssentials"), or with "-2", "-3",
// ... added before ".zip" while p_Exists says the name is taken. Empty when 9999 names are all taken: a file is never
// overwritten.
std::optional<std::string> BundleFileName(std::string_view p_Base, LocalTime p_LocalTime,
                                          const std::function<bool(const std::string&)>& p_Exists);

// The zip's files, as (name, bytes): report.txt (ReportText), then log.txt, redacted with p_UsernameLeaf: the
// range's slice (SliceLog) under the line "=== <label>, <span> ===". The zip holds no other log.
std::vector<std::pair<std::string, std::string>> ZipEntries(const ReportContext& p_Context,
                                                            std::string_view p_Description, ReportRange p_Range,
                                                            const ParsedLogs& p_Logs, LocalTime p_Now,
                                                            std::string_view p_UsernameLeaf);

// --- The Create button ---

// Why making the zip failed.
enum class ReportError : uint8_t { DiskFull, FolderCreate, LogRead, Write, Rename, Unknown };

struct FailureMessage {
    std::string reason; // "The disk is full."
    std::string helper; // what to do next
};

// What the failed box says. p_Drive: the letter of the bug-reports folder's drive, for DiskFull.
FailureMessage FailureText(ReportError p_Error, char p_Drive);

// Where the Create button is: never pressed, making the zip, done, or failed.
enum class BundleKind : uint8_t { Idle, Creating, Created, Failed };

// The Create button's state. Only the fields of the current kind are set; the others keep their defaults.
struct BundleState {
    BundleKind kind = BundleKind::Idle;
    // Creating:
    size_t done = 0;  // files added to the zip so far
    size_t total = 0; // files the zip will hold; 0 while the logs are read
    double startedAt = 0.0;
    // Created: the zip's path.
    std::string path;
    // Failed:
    ReportError error = ReportError::Unknown;
    char drive = 'C';
    // Creating, Failed: a file was created earlier this session. Created: a file was created before this one (it
    // is still in the folder).
    bool createdBefore = false;
};

// A zip is being made: Create does nothing.
bool Busy(const BundleState& p_State);

// Starts a zip at p_Now (a monotonic time in seconds): false, changing nothing, while one is being made.
bool BeginBundle(BundleState& p_State, double p_Now);
// The zip being made was written to p_Path / failed. Nothing changes unless one is being made.
void FinishBundle(BundleState& p_State, std::string p_Path);
void FailBundle(BundleState& p_State, ReportError p_Error, char p_Drive);

// How long making the zip runs before the tab shows its progress.
inline constexpr double kProgressDelaySeconds = 1.0;

// Once a zip has been in the making for kProgressDelaySeconds: "Reading the logs…" until its file count is set,
// then "Adding files to the zip: N of M". Empty otherwise.
std::string ProgressText(const BundleState& p_State, double p_Now);

} // namespace fr
