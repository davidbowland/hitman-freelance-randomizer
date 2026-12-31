#include "BugReport.h"

#include "Edition.h"
#include "FreelancerMaps.h"
#include "Scene.h"
#include "ModSettings.h"

#include <algorithm>
#include <iterator>
#include <span>

namespace fr {

namespace {

// "[YYYY-MM-DD HH:MM:SS.mmm]", without the space after it.
constexpr size_t kStampChars = 25;

constexpr std::string_view kStartMarker = "mission marker: start ";
constexpr std::string_view kEndMarker = "mission marker: end";
constexpr std::string_view kConfigPrefix = "config:";

// LoadConfig writes its "config:" lines within milliseconds of each other; a later reload is a new block.
constexpr auto kConfigBlockGap = std::chrono::milliseconds {2000};

// U+2013, between a span's two ends.
constexpr std::string_view kEnDash = "\xE2\x80\x93";

constexpr std::string_view kFormBase =
    "https://github.com/davidbowland/hitman-freelance-randomizer/issues/new?template=bug_report.yml";

// After the edition's modName: "FreelancerEssentials-bug-".
constexpr std::string_view kBundleInfix = "-bug-";
constexpr int kMaxBundleNames = 9999;

constexpr std::string_view kOtherHelper = "Try again. No partial file was left behind.";

bool IsDigit(char p_Char) {
    return p_Char >= '0' && p_Char <= '9';
}

bool IsAlpha(char p_Char) {
    return (p_Char >= 'a' && p_Char <= 'z') || (p_Char >= 'A' && p_Char <= 'Z');
}

bool IsAlnum(char p_Char) {
    return IsDigit(p_Char) || IsAlpha(p_Char);
}

bool IsSpace(char p_Char) {
    return p_Char == ' ' || p_Char == '\t' || p_Char == '\r' || p_Char == '\n';
}

bool IsSlash(char p_Char) {
    return p_Char == '\\' || p_Char == '/';
}

// A letter, digit, '_' or any byte of a UTF-8 sequence: part of a word for the user name match.
bool IsWordByte(char p_Char) {
    return IsAlnum(p_Char) || p_Char == '_' || static_cast<unsigned char>(p_Char) >= 0x80;
}

char LowerAscii(char p_Char) {
    return p_Char >= 'A' && p_Char <= 'Z' ? static_cast<char>(p_Char - 'A' + 'a') : p_Char;
}

bool EqualsNoCase(std::string_view p_A, std::string_view p_B) {
    return p_A.size() == p_B.size() && std::equal(p_A.begin(), p_A.end(), p_B.begin(),
                                                  [](char a, char b) { return LowerAscii(a) == LowerAscii(b); });
}

// p_Text has p_Word at p_At, ignoring ASCII case.
bool HasNoCaseAt(std::string_view p_Text, size_t p_At, std::string_view p_Word) {
    return p_At <= p_Text.size() && p_Text.size() - p_At >= p_Word.size() &&
           EqualsNoCase(p_Text.substr(p_At, p_Word.size()), p_Word);
}

std::string_view Trim(std::string_view p_Text) {
    while (!p_Text.empty() && IsSpace(p_Text.front()))
        p_Text.remove_prefix(1);

    while (!p_Text.empty() && IsSpace(p_Text.back()))
        p_Text.remove_suffix(1);

    return p_Text;
}

std::string Pad(int p_Value, size_t p_Width) {
    std::string s_Text = std::to_string(p_Value);

    if (s_Text.size() < p_Width)
        s_Text.insert(0, p_Width - s_Text.size(), '0');

    return s_Text;
}

// p_Count digits at p_At, or -1.
int Digits(std::string_view p_Text, size_t p_At, size_t p_Count) {
    int s_Value = 0;

    for (size_t s_Index = p_At; s_Index < p_At + p_Count; ++s_Index) {
        if (s_Index >= p_Text.size() || !IsDigit(p_Text[s_Index]))
            return -1;

        s_Value = s_Value * 10 + (p_Text[s_Index] - '0');
    }

    return s_Value;
}

// The text's lines, without their '\n' (or "\r\n"); no empty last line for a text ending in a newline.
std::vector<std::string_view> SplitLines(std::string_view p_Text) {
    std::vector<std::string_view> s_Lines;
    size_t s_At = 0;

    while (s_At < p_Text.size()) {
        size_t s_End = p_Text.find('\n', s_At);

        if (s_End == std::string_view::npos)
            s_End = p_Text.size();

        std::string_view s_Line = p_Text.substr(s_At, s_End - s_At);

        if (!s_Line.empty() && s_Line.back() == '\r')
            s_Line.remove_suffix(1);

        s_Lines.push_back(s_Line);
        s_At = s_End + 1;
    }

    return s_Lines;
}

// --- Times ---

struct DateTimeParts {
    int year = 0;
    unsigned month = 0;
    unsigned day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
};

DateTimeParts Parts(LocalTime p_Time) {
    const auto s_Day = std::chrono::floor<std::chrono::days>(p_Time);
    const std::chrono::year_month_day s_Date {s_Day};
    const std::chrono::hh_mm_ss<std::chrono::milliseconds> s_Clock {p_Time - s_Day};
    return {static_cast<int>(s_Date.year()),
            static_cast<unsigned>(s_Date.month()),
            static_cast<unsigned>(s_Date.day()),
            static_cast<int>(s_Clock.hours().count()),
            static_cast<int>(s_Clock.minutes().count()),
            static_cast<int>(s_Clock.seconds().count())};
}

bool SameDay(LocalTime p_A, LocalTime p_B) {
    return std::chrono::floor<std::chrono::days>(p_A) == std::chrono::floor<std::chrono::days>(p_B);
}

// "9:31 PM", "12:05 AM".
std::string ClockText(LocalTime p_Time) {
    const DateTimeParts s_Parts = Parts(p_Time);
    const int s_Hour = s_Parts.hour % 12 == 0 ? 12 : s_Parts.hour % 12;
    return std::to_string(s_Hour) + ":" + Pad(s_Parts.minute, 2) + (s_Parts.hour < 12 ? " AM" : " PM");
}

// "Dec 17".
std::string DateText(LocalTime p_Time) {
    static constexpr std::string_view s_Months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const DateTimeParts s_Parts = Parts(p_Time);
    return std::string(s_Months[(s_Parts.month - 1) % 12]) + " " + std::to_string(s_Parts.day);
}

// "Dec 17, 2026, 9:45 PM".
std::string DateClockText(LocalTime p_Time) {
    return DateText(p_Time) + ", " + std::to_string(Parts(p_Time).year) + ", " + ClockText(p_Time);
}

// "2026-12-18 21:45:12", the log's own form.
std::string StampText(LocalTime p_Time) {
    const DateTimeParts s_Parts = Parts(p_Time);
    return Pad(s_Parts.year, 4) + "-" + Pad(static_cast<int>(s_Parts.month), 2) + "-" +
           Pad(static_cast<int>(s_Parts.day), 2) + " " + Pad(s_Parts.hour, 2) + ":" + Pad(s_Parts.minute, 2) + ":" +
           Pad(s_Parts.second, 2);
}

// "9:31 PM – 9:58 PM", with dates as Span (BugReport.h) adds them; an empty p_End is "now".
std::string SpanText(LocalTime p_Start, std::optional<LocalTime> p_End, LocalTime p_Now) {
    std::string s_Text = SameDay(p_Start, p_Now) ? ClockText(p_Start) : DateText(p_Start) + ", " + ClockText(p_Start);
    s_Text += " ";
    s_Text += kEnDash;
    s_Text += " ";

    if (!p_End)
        return s_Text + "now";

    return s_Text + (SameDay(*p_End, p_Start) ? ClockText(*p_End) : DateText(*p_End) + ", " + ClockText(*p_End));
}

// --- A parsed log ---

// The line's text after its stamp, given whether it has one.
std::string_view TextAfterStamp(std::string_view p_Line, bool p_Stamped) {
    if (!p_Stamped)
        return p_Line;

    p_Line.remove_prefix(kStampChars);

    if (!p_Line.empty() && p_Line.front() == ' ')
        p_Line.remove_prefix(1);

    return p_Line;
}

ParsedLog ParseLog(std::string_view p_Text) {
    ParsedLog s_Log;
    s_Log.text = p_Text;
    s_Log.lines = SplitLines(p_Text);
    s_Log.stamps.reserve(s_Log.lines.size());

    for (size_t s_Index = 0; s_Index < s_Log.lines.size(); ++s_Index) {
        const std::string_view s_Line = s_Log.lines[s_Index];
        const std::optional<LocalTime> s_Stamp = LogLineTime(s_Line);
        s_Log.stamps.push_back(s_Stamp);

        if (s_Stamp)
            s_Log.stamped.push_back(s_Index);

        if (TextAfterStamp(s_Line, s_Stamp.has_value()).starts_with(kConfigPrefix)) {
            s_Log.configLines.push_back(s_Index);
        }
        else if (ParseMissionStart(s_Line)) {
            // A start without an end before it: the earlier mission stops where this one starts.
            if (!s_Log.missions.empty() && s_Log.missions.back().end == 0)
                s_Log.missions.back().end = s_Index;

            s_Log.missions.push_back({s_Index, 0, false});
        }
        else if (!s_Log.missions.empty() && s_Log.missions.back().end == 0 && IsMissionEnd(s_Line)) {
            s_Log.missions.back().end = s_Index + 1;
            s_Log.missions.back().ended = true;
        }
    }

    if (!s_Log.missions.empty() && s_Log.missions.back().end == 0)
        s_Log.missions.back().end = s_Log.lines.size();

    return s_Log;
}

// The mission a range covers, and the log it is in.
struct MissionPick {
    const ParsedLog* log = nullptr;
    ParsedLog::Mission mission;
    bool running = false; // this launch's newest, with no end marker yet
};

// This mission: this launch's newest. Previous mission: the newest before it, which is in the previous log when
// this launch has logged fewer than two.
std::optional<MissionPick> PickMission(ReportRange p_Range, const ParsedLogs& p_Logs) {
    const std::vector<ParsedLog::Mission>& s_Missions = p_Logs.current.missions;

    if (p_Range == ReportRange::ThisMission) {
        if (s_Missions.empty())
            return std::nullopt;

        return MissionPick {&p_Logs.current, s_Missions.back(), !s_Missions.back().ended};
    }

    if (s_Missions.size() >= 2)
        return MissionPick {&p_Logs.current, s_Missions[s_Missions.size() - 2], false};

    if (p_Logs.previous && !p_Logs.previous->missions.empty())
        return MissionPick {&*p_Logs.previous, p_Logs.previous->missions.back(), false};

    return std::nullopt;
}

// The first and last stamps of lines [p_Begin, p_End).
std::optional<std::pair<LocalTime, LocalTime>> StampRange(const ParsedLog& p_Log, size_t p_Begin, size_t p_End) {
    const auto s_First = std::lower_bound(p_Log.stamped.begin(), p_Log.stamped.end(), p_Begin);
    const auto s_End = std::lower_bound(s_First, p_Log.stamped.end(), p_End);

    if (s_First == s_End)
        return std::nullopt;

    return std::pair {*p_Log.stamps[*s_First], *p_Log.stamps[*std::prev(s_End)]};
}

// The lines marked in p_Include, in order, plus the log's session header when the slice doesn't start the log.
std::string Assemble(const ParsedLog& p_Log, std::vector<bool> p_Include) {
    const size_t s_Count = p_Log.lines.size();
    size_t s_First = 0;

    while (s_First < s_Count && !p_Include[s_First])
        ++s_First;

    if (s_First > 0 && s_Count > 0) {
        p_Include[0] = true;

        // The newest config block at or before the slice's first line (after the version line): the settings in
        // effect when it starts.
        std::optional<LocalTime> s_Later;
        bool s_InBlock = false;

        for (auto s_At = std::upper_bound(p_Log.configLines.begin(), p_Log.configLines.end(), s_First);
             s_At != p_Log.configLines.begin();) {
            const size_t s_Index = *--s_At;

            if (s_Index == 0)
                break;

            const std::optional<LocalTime> s_Time = p_Log.stamps[s_Index];

            if (s_InBlock && (!s_Time || !s_Later || *s_Later - *s_Time > kConfigBlockGap))
                break;

            p_Include[s_Index] = true;
            s_InBlock = true;
            s_Later = s_Time;
        }
    }

    std::string s_Out;

    for (size_t s_Index = 0; s_Index < s_Count; ++s_Index) {
        if (p_Include[s_Index]) {
            s_Out.append(p_Log.lines[s_Index]);
            s_Out += '\n';
        }
    }

    return s_Out;
}

std::string AssembleRange(const ParsedLog& p_Log, size_t p_Begin, size_t p_End) {
    std::vector<bool> s_Include(p_Log.lines.size(), false);

    for (size_t s_Index = p_Begin; s_Index < p_End && s_Index < s_Include.size(); ++s_Index)
        s_Include[s_Index] = true;

    return Assemble(p_Log, std::move(s_Include));
}

// p_Log's lines stamped at or after p_From (a line with no stamp goes with the stamped line before it), under the
// session header. With none in the window: the header alone when p_HeaderAlone, otherwise empty.
std::string WindowSlice(const ParsedLog& p_Log, LocalTime p_From, bool p_HeaderAlone) {
    std::vector<bool> s_Include(p_Log.lines.size(), false);
    std::optional<LocalTime> s_Time;
    bool s_Any = false;

    for (size_t s_Index = 0; s_Index < s_Include.size(); ++s_Index) {
        if (p_Log.stamps[s_Index])
            s_Time = p_Log.stamps[s_Index];

        s_Include[s_Index] = s_Time && *s_Time >= p_From;
        s_Any = s_Any || s_Include[s_Index];
    }

    if (!s_Any && !p_HeaderAlone)
        return {};

    return Assemble(p_Log, std::move(s_Include));
}

// The range's place in kReportRanges.
size_t RangeIndex(ReportRange p_Range) {
    const auto s_At = std::find(std::begin(kReportRanges), std::end(kReportRanges), p_Range);
    return s_At == std::end(kReportRanges) ? 0 : static_cast<size_t>(s_At - std::begin(kReportRanges));
}

std::optional<std::chrono::minutes> Window(ReportRange p_Range) {
    switch (p_Range) {
        case ReportRange::Last10Min: return std::chrono::minutes {10};
        case ReportRange::LastHour: return std::chrono::minutes {60};
        default: return std::nullopt;
    }
}

// --- Redaction ---

// Replaces whole-word occurrences of p_Name (ignoring ASCII case) with <user>.
std::string RedactName(std::string_view p_Text, std::string_view p_Name) {
    std::string s_Out;
    s_Out.reserve(p_Text.size());
    size_t s_At = 0;

    while (s_At < p_Text.size()) {
        // A letter right after a backslash is a JSON escape ("\\nbobby"), not part of the word.
        const bool s_Boundary = s_At == 0 || !IsWordByte(p_Text[s_At - 1]) ||
                                (s_At >= 2 && p_Text[s_At - 2] == '\\' && IsAlpha(p_Text[s_At - 1]));
        const bool s_Starts = s_Boundary && HasNoCaseAt(p_Text, s_At, p_Name);
        const size_t s_After = s_At + p_Name.size();

        if (s_Starts && (s_After == p_Text.size() || !IsWordByte(p_Text[s_After]))) {
            s_Out += "<user>";
            s_At = s_After;
        }
        else {
            s_Out += p_Text[s_At++];
        }
    }

    return s_Out;
}

// A character that ends a user name in a path: a slash, a control character, or one a Windows folder name can't
// hold. An apostrophe can be in a name ("Dan O'Neil"); a double quote can't, and ends the JSON string a path is in.
bool EndsName(char p_Char) {
    return IsSlash(p_Char) || p_Char == '"' || p_Char == '<' || p_Char == '>' || p_Char == '|' || p_Char == '?' ||
           p_Char == '*' || p_Char == ':' || static_cast<unsigned char>(p_Char) < 0x20;
}

// A character a folder name can end in, so a slash after it is not a path's root.
bool InName(char p_Char) {
    return IsAlnum(p_Char) || p_Char == '.' || p_Char == '_' || p_Char == '-' || p_Char == '~' ||
           static_cast<unsigned char>(p_Char) >= 0x80;
}

size_t SkipSlashes(std::string_view p_Text, size_t p_At) {
    while (p_At < p_Text.size() && IsSlash(p_Text[p_At]))
        ++p_At;

    return p_At;
}

// The folders a user name follows: Users only after a drive letter; the rest after a drive letter (Proton's Z:) or
// at a path's root. A '/' stands for a run of either slash.
struct HomeFolder {
    std::string_view path;
    bool driveOnly;
};

// var/home is the home root on Fedora Atomic and Bazzite.
constexpr HomeFolder kHomeFolders[] = {
    {"users", true}, {"home", false}, {"var/home", false}, {"media", false}, {"run/media", false}};

// The position after p_Folder at p_At and the slashes after it (ignoring case, a run of either slash for each '/'),
// or npos when it isn't there.
size_t AfterFolder(std::string_view p_Text, size_t p_At, std::string_view p_Folder) {
    for (const char s_Char : p_Folder) {
        if (p_At >= p_Text.size())
            return std::string_view::npos;

        if (s_Char == '/') {
            if (!IsSlash(p_Text[p_At]))
                return std::string_view::npos;

            p_At = SkipSlashes(p_Text, p_At);
        }
        else if (LowerAscii(p_Text[p_At++]) != s_Char) {
            return std::string_view::npos;
        }
    }

    if (p_At >= p_Text.size() || !IsSlash(p_Text[p_At]))
        return std::string_view::npos;

    return SkipSlashes(p_Text, p_At);
}

// <drive>:\Users\<name>, and \home\<name>, \var\home\<name>, \media\<name> and \run\media\<name> at a root or
// after a drive letter (any slashes, any case), with <user> for the name.
std::string RedactHomePaths(std::string_view p_Text) {
    std::string s_Out;
    s_Out.reserve(p_Text.size());
    size_t s_Copied = 0;
    size_t s_At = 0;

    while (s_At < p_Text.size()) {
        if (!IsSlash(p_Text[s_At]) || (s_At > 0 && IsSlash(p_Text[s_At - 1]))) {
            ++s_At;
            continue;
        }

        // A drive letter before the slash, itself not the end of a word ("C:", "\\?\C:").
        const bool s_Drive = s_At >= 2 && p_Text[s_At - 1] == ':' && IsAlpha(p_Text[s_At - 2]) &&
                             (s_At == 2 || !IsAlnum(p_Text[s_At - 3]));
        const bool s_Root = s_Drive || s_At == 0 || !InName(p_Text[s_At - 1]);
        const size_t s_Folder = SkipSlashes(p_Text, s_At);
        size_t s_Name = std::string_view::npos;

        for (const HomeFolder& s_Home : kHomeFolders) {
            if (s_Home.driveOnly ? s_Drive : s_Root) {
                s_Name = AfterFolder(p_Text, s_Folder, s_Home.path);

                if (s_Name != std::string_view::npos)
                    break;
            }
        }

        if (s_Name == std::string_view::npos) {
            s_At = s_Folder;
            continue;
        }

        size_t s_End = s_Name;

        // " (" ends the name too, so a note after a path ("C:\Users\erin (error 5)") survives.
        while (s_End < p_Text.size() && !EndsName(p_Text[s_End]) && p_Text.substr(s_End, 2) != " (")
            ++s_End;

        if (s_End > s_Name) {
            s_Out.append(p_Text.substr(s_Copied, s_Name - s_Copied));
            s_Out += "<user>";
            s_Copied = s_End;
        }

        s_At = s_End;
    }

    s_Out.append(p_Text.substr(s_Copied));
    return s_Out;
}

// The string value of every JSON member whose key ends in an account id key becomes "<redacted>".
std::string RedactAccountIds(std::string_view p_Text) {
    static constexpr std::string_view s_Suffixes[] = {"userid", "profileid", "playerid", "accountid"};
    std::string s_Out;
    s_Out.reserve(p_Text.size());
    size_t s_Copied = 0;
    size_t s_At = 0;

    while (s_At < p_Text.size()) {
        size_t s_KeyEnd = std::string_view::npos;

        for (const std::string_view s_Suffix : s_Suffixes) {
            if (HasNoCaseAt(p_Text, s_At, s_Suffix)) {
                s_KeyEnd = s_At + s_Suffix.size();
                break;
            }
        }

        if (s_KeyEnd == std::string_view::npos) {
            ++s_At;
            continue;
        }

        // The key's closing quote (escaped inside a JSON string, or not), spacing, the colon, spacing, and the
        // value's opening quote.
        size_t s_Cursor = s_KeyEnd;
        const auto s_Quote = [&]() -> std::optional<bool> {
            if (s_Cursor < p_Text.size() && p_Text[s_Cursor] == '"') {
                ++s_Cursor;
                return false;
            }

            if (s_Cursor + 1 < p_Text.size() && p_Text[s_Cursor] == '\\' && p_Text[s_Cursor + 1] == '"') {
                s_Cursor += 2;
                return true;
            }

            return std::nullopt;
        };
        const auto s_Spaces = [&] {
            while (s_Cursor < p_Text.size() && (p_Text[s_Cursor] == ' ' || p_Text[s_Cursor] == '\t'))
                ++s_Cursor;
        };

        bool s_Matched = false;

        if (s_Quote()) {
            s_Spaces();

            if (s_Cursor < p_Text.size() && p_Text[s_Cursor] == ':') {
                ++s_Cursor;
                s_Spaces();

                if (const std::optional<bool> s_Escaped = s_Quote()) {
                    const size_t s_Value = s_Cursor;
                    size_t s_ValueEnd = s_Value;
                    bool s_Closed = false;

                    // A plain value ends at a quote; a backslash escapes the character after it. An escaped value
                    // (inside a JSON string) ends at \"; its own escapes are doubled, so a backslash takes the
                    // character after it along. A value still open at the end of its line is not one.
                    while (s_ValueEnd < p_Text.size() && p_Text[s_ValueEnd] != '\n' && p_Text[s_ValueEnd] != '\r') {
                        if (p_Text[s_ValueEnd] == '\\') {
                            if (*s_Escaped && s_ValueEnd + 1 < p_Text.size() && p_Text[s_ValueEnd + 1] == '"') {
                                s_Closed = true;
                                break;
                            }

                            // Never past the end of the line.
                            const bool s_LineEnds = s_ValueEnd + 1 < p_Text.size() &&
                                                    (p_Text[s_ValueEnd + 1] == '\n' || p_Text[s_ValueEnd + 1] == '\r');
                            s_ValueEnd += s_LineEnds ? 1 : 2;
                            continue;
                        }

                        if (!*s_Escaped && p_Text[s_ValueEnd] == '"') {
                            s_Closed = true;
                            break;
                        }

                        ++s_ValueEnd;
                    }

                    if (s_Closed) {
                        s_Out.append(p_Text.substr(s_Copied, s_Value - s_Copied));
                        s_Out += "<redacted>";
                        s_Copied = s_ValueEnd;
                        s_At = s_ValueEnd;
                        s_Matched = true;
                    }
                }
            }
        }

        if (!s_Matched)
            s_At = s_KeyEnd;
    }

    s_Out.append(p_Text.substr(s_Copied));
    return s_Out;
}

// --- The form link ---

void PercentEncode(std::string& p_Out, std::string_view p_Text) {
    static constexpr char s_Hex[] = "0123456789ABCDEF";

    for (const char s_Char : p_Text) {
        if (IsAlnum(s_Char) || s_Char == '-' || s_Char == '.' || s_Char == '_' || s_Char == '~') {
            p_Out += s_Char;
        }
        else {
            const auto s_Byte = static_cast<unsigned char>(s_Char);
            p_Out += '%';
            p_Out += s_Hex[s_Byte >> 4];
            p_Out += s_Hex[s_Byte & 0xF];
        }
    }
}

size_t EncodedSize(std::string_view p_Text) {
    std::string s_Out;
    PercentEncode(s_Out, p_Text);
    return s_Out.size();
}

struct FormParam {
    std::string_view id;
    std::string_view value;
};

std::string FormUrl(std::span<const FormParam> p_Params) {
    std::string s_Url(kFormBase);

    for (const FormParam& s_Param : p_Params) {
        if (s_Param.value.empty())
            continue;

        s_Url += '&';
        s_Url += s_Param.id;
        s_Url += '=';
        PercentEncode(s_Url, s_Param.value);
    }

    return s_Url;
}

// p_Text's longest prefix, cut between UTF-8 characters, whose encoding fits p_Budget characters.
std::string_view FitEncoded(std::string_view p_Text, size_t p_Budget) {
    size_t s_Used = 0;
    size_t s_At = 0;

    while (s_At < p_Text.size()) {
        size_t s_Next = s_At + 1;

        while (s_Next < p_Text.size() && (static_cast<unsigned char>(p_Text[s_Next]) & 0xC0) == 0x80)
            ++s_Next;

        const size_t s_Size = EncodedSize(p_Text.substr(s_At, s_Next - s_At));

        if (s_Used + s_Size > p_Budget)
            break;

        s_Used += s_Size;
        s_At = s_Next;
    }

    return p_Text.substr(0, s_At);
}

std::string Joined(const std::vector<std::string>& p_Items, std::string_view p_Separator) {
    std::string s_Out;

    for (const std::string& s_Item : p_Items) {
        if (!s_Out.empty())
            s_Out += p_Separator;

        s_Out += s_Item;
    }

    return s_Out;
}

std::string RangeLine(ReportRange p_Range, std::string_view p_Span) {
    std::string s_Line(Label(p_Range));

    if (!p_Span.empty()) {
        s_Line += ", ";
        s_Line += p_Span;
    }

    return s_Line;
}

} // namespace

// --- Log lines ---

std::optional<LocalTime> LogLineTime(std::string_view p_Line) {
    if (p_Line.size() < kStampChars || p_Line[0] != '[' || p_Line[5] != '-' || p_Line[8] != '-' || p_Line[11] != ' ' ||
        p_Line[14] != ':' || p_Line[17] != ':' || p_Line[20] != '.' || p_Line[24] != ']')
        return std::nullopt;

    const int s_Year = Digits(p_Line, 1, 4);
    const int s_Month = Digits(p_Line, 6, 2);
    const int s_Day = Digits(p_Line, 9, 2);
    const int s_Hour = Digits(p_Line, 12, 2);
    const int s_Minute = Digits(p_Line, 15, 2);
    const int s_Second = Digits(p_Line, 18, 2);
    const int s_Millis = Digits(p_Line, 21, 3);

    if (s_Year < 0 || s_Month < 1 || s_Day < 1 || s_Hour < 0 || s_Hour > 23 || s_Minute < 0 || s_Minute > 59 ||
        s_Second < 0 || s_Second > 59 || s_Millis < 0)
        return std::nullopt;

    const std::chrono::year_month_day s_Date {std::chrono::year {s_Year},
                                              std::chrono::month {static_cast<unsigned>(s_Month)},
                                              std::chrono::day {static_cast<unsigned>(s_Day)}};

    if (!s_Date.ok())
        return std::nullopt;

    return LocalTime {std::chrono::local_days {s_Date}} + std::chrono::hours {s_Hour} +
           std::chrono::minutes {s_Minute} + std::chrono::seconds {s_Second} + std::chrono::milliseconds {s_Millis};
}

std::string_view LogLineText(std::string_view p_Line) {
    return TextAfterStamp(p_Line, LogLineTime(p_Line).has_value());
}

std::string CompleteLines(std::string p_Text) {
    const size_t s_End = p_Text.rfind('\n');
    p_Text.resize(s_End == std::string::npos ? 0 : s_End + 1);
    return p_Text;
}

ReportLogNames ChooseLogNames(std::string_view p_Base, std::optional<int64_t> p_LogTime,
                              std::optional<int64_t> p_NewTime) {
    const std::string s_Base(p_Base);

    if (p_NewTime && (!p_LogTime || *p_NewTime >= *p_LogTime))
        return {s_Base + ".new.log", s_Base + ".log"};

    return {s_Base + ".log", s_Base + ".prev.log"};
}

std::string MissionStartLine(std::string_view p_Map) {
    return std::string(kStartMarker) + std::string(p_Map);
}

std::string MissionEndLine() {
    return std::string(kEndMarker);
}

std::optional<std::string> ParseMissionStart(std::string_view p_Line) {
    const std::string_view s_Text = LogLineText(p_Line);

    if (!s_Text.starts_with(kStartMarker))
        return std::nullopt;

    return std::string(s_Text.substr(kStartMarker.size()));
}

bool IsMissionEnd(std::string_view p_Line) {
    return LogLineText(p_Line) == kEndMarker;
}

// --- Ranges ---

std::string_view Label(ReportRange p_Range) {
    switch (p_Range) {
        case ReportRange::Last10Min: return "Last 10 minutes";
        case ReportRange::LastHour: return "Last hour";
        case ReportRange::ThisMission: return "This mission";
        case ReportRange::PreviousMission: return "Previous mission";
        case ReportRange::ThisLaunch: return "This game launch";
        case ReportRange::PreviousLaunch: return "Previous game launch";
    }

    return "";
}

std::string ContentsText(Edition p_Edition, ReportRange p_Range, std::string_view p_Version, std::string_view p_Sdk,
                         std::string_view p_Where) {
    std::string_view s_From;

    switch (p_Range) {
        case ReportRange::Last10Min: s_From = "the last 10 minutes"; break;
        case ReportRange::LastHour: s_From = "the last hour"; break;
        case ReportRange::ThisMission: s_From = "this mission"; break;
        case ReportRange::PreviousMission: s_From = "the previous mission"; break;
        case ReportRange::ThisLaunch: s_From = "this game launch"; break;
        case ReportRange::PreviousLaunch: s_From = "the previous game launch"; break;
    }

    const auto s_OrUnknown = [](std::string_view p_Text) {
        return std::string(p_Text.empty() ? std::string_view("unknown") : p_Text);
    };

    return "A zip with the mod's log from " + std::string(s_From) + " and a summary: your description, " +
           std::string(EditionOf(p_Edition).displayName) + " " + s_OrUnknown(p_Version) + ", ZHMModSDK " +
           s_OrUnknown(p_Sdk) + ", the date and time, your settings, your other mods, and where you are (" +
           s_OrUnknown(p_Where) + ").";
}

ParsedLogs Parse(const ReportLogs& p_Logs) {
    ParsedLogs s_Parsed {ParseLog(p_Logs.current), std::nullopt};

    if (p_Logs.previous && !p_Logs.previous->empty())
        s_Parsed.previous = ParseLog(*p_Logs.previous);

    return s_Parsed;
}

RangeAvailability Availability(ReportRange p_Range, const ParsedLogs& p_Logs) {
    static constexpr std::string_view s_NoMission = "Unavailable: play a mission first";
    static constexpr std::string_view s_OneMission = "Unavailable: the mod has logged only one mission";
    static constexpr std::string_view s_NoPrevious = "Unavailable: the mod has no logs from an earlier launch";

    switch (p_Range) {
        case ReportRange::ThisMission:
        case ReportRange::PreviousMission: {
            if (PickMission(p_Range, p_Logs))
                return {};

            // Previous mission can't be picked: either no log has a mission, or the only one is This mission.
            const bool s_Any =
                !p_Logs.current.missions.empty() || (p_Logs.previous && !p_Logs.previous->missions.empty());
            return {false, p_Range == ReportRange::PreviousMission && s_Any ? s_OneMission : s_NoMission};
        }
        case ReportRange::PreviousLaunch:
            return p_Logs.previous ? RangeAvailability {} : RangeAvailability {false, s_NoPrevious};
        default: return {};
    }
}

ReportRange DefaultRange(const ParsedLogs& p_Logs) {
    return Availability(ReportRange::ThisMission, p_Logs).available ? ReportRange::ThisMission : ReportRange::Last10Min;
}

ReportLogSummary Summarize(const ParsedLogs& p_Logs) {
    ReportLogSummary s_Summary;
    s_Summary.defaultRange = DefaultRange(p_Logs);

    for (size_t i = 0; i < std::size(kReportRanges); ++i) {
        const ReportRange s_Range = kReportRanges[i];
        ReportRangeSummary& s_Out = s_Summary.ranges[i];
        s_Out.availability = Availability(s_Range, p_Logs);

        if (!s_Out.availability.available || Window(s_Range))
            continue;

        if (s_Range == ReportRange::ThisLaunch) {
            if (const auto s_Stamps = StampRange(p_Logs.current, 0, p_Logs.current.lines.size()))
                s_Out.start = s_Stamps->first;

            continue;
        }

        if (s_Range == ReportRange::PreviousLaunch) {
            if (const auto s_Stamps = StampRange(*p_Logs.previous, 0, p_Logs.previous->lines.size())) {
                s_Out.start = s_Stamps->first;
                s_Out.end = s_Stamps->second;
            }

            continue;
        }

        const std::optional<MissionPick> s_Pick = PickMission(s_Range, p_Logs);

        if (!s_Pick)
            continue;

        if (const auto s_Stamps = StampRange(*s_Pick->log, s_Pick->mission.begin, s_Pick->mission.end)) {
            s_Out.start = s_Stamps->first;

            if (!s_Pick->running)
                s_Out.end = s_Stamps->second;
        }
    }

    return s_Summary;
}

RangeAvailability Availability(ReportRange p_Range, const ReportLogSummary& p_Logs) {
    return p_Logs.ranges[RangeIndex(p_Range)].availability;
}

std::string Span(ReportRange p_Range, const ReportLogSummary& p_Logs, LocalTime p_Now) {
    const ReportRangeSummary& s_Range = p_Logs.ranges[RangeIndex(p_Range)];

    if (!s_Range.availability.available)
        return {};

    if (const auto s_Window = Window(p_Range))
        return SpanText(p_Now - *s_Window, std::nullopt, p_Now);

    // Before its first stamped line, this launch runs from now.
    if (p_Range == ReportRange::ThisLaunch)
        return SpanText(s_Range.start.value_or(p_Now), std::nullopt, p_Now);

    if (!s_Range.start)
        return {};

    if (s_Range.end)
        return SpanText(*s_Range.start, s_Range.end, p_Now);

    std::string s_Text = SpanText(*s_Range.start, std::nullopt, p_Now);
    // The start stamp and p_Now are both local wall-clock times with no UTC offset, so a mission running across a
    // daylight saving change reads an hour long or short. The log records no offset to correct it with.
    const auto s_Minutes = std::chrono::floor<std::chrono::minutes>(p_Now - *s_Range.start).count();

    if (s_Minutes >= 1)
        s_Text += " (" + std::to_string(s_Minutes) + " min)";

    return s_Text;
}

std::string Span(ReportRange p_Range, const ParsedLogs& p_Logs, LocalTime p_Now) {
    return Span(p_Range, Summarize(p_Logs), p_Now);
}

RangeChoice ReconcileRange(ReportRange p_Selected, bool p_Picked, const ReportLogSummary& p_Logs) {
    if (p_Picked && Availability(p_Selected, p_Logs).available)
        return {p_Selected, true};

    return {p_Logs.defaultRange, false};
}

std::string SliceLog(ReportRange p_Range, const ParsedLogs& p_Logs, LocalTime p_Now) {
    if (!Availability(p_Range, p_Logs).available)
        return {};

    const ParsedLog& s_Current = p_Logs.current;

    if (p_Range == ReportRange::ThisLaunch)
        return AssembleRange(s_Current, 0, std::string_view::npos);

    if (p_Range == ReportRange::PreviousLaunch)
        return AssembleRange(*p_Logs.previous, 0, std::string_view::npos);

    if (const auto s_Window = Window(p_Range)) {
        const LocalTime s_From = p_Now - *s_Window;
        // The previous launch's lines in the window (the game restarted inside it) come first, when it has any.
        std::string s_Slice = p_Logs.previous ? WindowSlice(*p_Logs.previous, s_From, false) : std::string();
        s_Slice += WindowSlice(s_Current, s_From, true);
        return s_Slice;
    }

    const std::optional<MissionPick> s_Pick = PickMission(p_Range, p_Logs);

    if (!s_Pick)
        return {};

    return AssembleRange(*s_Pick->log, s_Pick->mission.begin, s_Pick->mission.end);
}

// --- Redaction ---

std::string Redact(std::string_view p_Text, std::string_view p_UsernameLeaf) {
    // The name first: a home folder named for it is then already <user>.
    std::string s_Text = p_UsernameLeaf.size() >= 4 ? RedactName(p_Text, p_UsernameLeaf) : std::string(p_Text);
    s_Text = RedactHomePaths(s_Text);
    return RedactAccountIds(s_Text);
}

// --- report.txt ---

namespace {

bool IsCampaignOrEscalation(MissionKind p_Kind) {
    return p_Kind == MissionKind::Campaign || p_Kind == MissionKind::Escalation;
}

// "paris" of "assembly:/_pro/scenes/missions/paris/_scene_paris.entity"; empty for a scene in no mission folder.
std::string_view MissionFolder(std::string_view p_Scene) {
    constexpr std::string_view kMissions = "/scenes/missions/";
    const size_t s_At = ToLower(p_Scene).find(kMissions);

    if (s_At == std::string::npos)
        return {};

    const std::string_view s_Rest = p_Scene.substr(s_At + kMissions.size());
    const size_t s_End = s_Rest.find('/');
    return s_End == std::string_view::npos ? std::string_view() : s_Rest.substr(0, s_End);
}

} // namespace

std::string WhereText(std::string_view p_Scene, bool p_FreelancerMission, MissionKind p_Kind) {
    if (p_Scene.empty())
        return {};

    if (ToLower(p_Scene).find("/snug/") != std::string::npos)
        return "Safehouse";

    if (IsMainMenuScene(p_Scene))
        return "Main menu";

    if (const FreelancerMap* s_Map = FindFreelancerMap(p_Scene)) {
        // "Mumbai mild": the place, then the kind of scene.
        const std::string_view s_Name = s_Map->name;
        const size_t s_Space = s_Name.rfind(' ');
        const std::string s_Place(s_Space == std::string_view::npos ? s_Name : s_Name.substr(0, s_Space));
        const std::string s_Kind(s_Space == std::string_view::npos ? std::string_view() : s_Name.substr(s_Space + 1));
        const std::string s_Paren = s_Kind.empty() ? std::string() : " (" + s_Kind + ")";
        return p_FreelancerMission ? s_Place + ": Freelancer mission" + s_Paren : s_Place + s_Paren;
    }

    if (IsCampaignOrEscalation(p_Kind)) {
        if (const std::string_view s_Folder = MissionFolder(p_Scene); !s_Folder.empty())
            return std::string(s_Folder);
    }

    return std::string(p_Scene) + (p_FreelancerMission ? " (Freelancer mission)" : "");
}

std::string_view MissionKindText(MissionKind p_Kind) {
    switch (p_Kind) {
        case MissionKind::None: break;
        case MissionKind::Campaign: return "campaign";
        case MissionKind::Escalation: return "escalation";
        case MissionKind::Freelancer: return "Freelancer";
    }

    return "none";
}

std::string UtcOffsetText(int p_Minutes) {
    const int s_Abs = p_Minutes < 0 ? -p_Minutes : p_Minutes;
    return std::string("UTC") + (p_Minutes < 0 ? "-" : "+") + Pad(s_Abs / 60, 2) + ":" + Pad(s_Abs % 60, 2);
}

std::string ReportText(const ReportContext& p_Context, std::string_view p_Description, ReportRange p_Range,
                       std::string_view p_Span) {
    const std::string s_DisplayName(EditionOf(p_Context.edition).displayName);
    std::string s_Out = s_DisplayName + ": " + p_Context.modVersion + "\n";
    s_Out += "ZHMModSDK: " + p_Context.sdkVersion + "\n";
    s_Out += "Platform: " + p_Context.platform + "\n";
    s_Out += "Map: " + (p_Context.map.empty() ? std::string("(unknown)") : p_Context.map) + "\n";

    if (IsCampaignOrEscalation(p_Context.missionKind) && !p_Context.scene.empty())
        s_Out += "Scene: " + p_Context.scene + "\n";

    if (WorksOutsideFreelancer(p_Context.edition))
        s_Out += "Mission kind: " + std::string(MissionKindText(p_Context.missionKind)) + "\n";
    else
        s_Out += std::string("Freelancer mission: ") + (p_Context.freelancerMission ? "yes" : "no") + "\n";

    s_Out += "Local time: " + StampText(p_Context.localTime) + " " + UtcOffsetText(p_Context.utcOffsetMinutes) + "\n";
    s_Out += "Range: " + RangeLine(p_Range, p_Span) + "\n\n";

    s_Out += "Settings:\n";
    bool s_AnySetting = false;

    static const std::vector<const SettingInfo*> s_NoRows;

    for (const SettingInfo* s_Info : p_Context.modSettings ? p_Context.modSettings->rows : s_NoRows) {
        const auto s_Value = p_Context.settings.find(s_Info->key);

        if (s_Value == p_Context.settings.end())
            continue;

        s_Out += "  " + std::string(s_Info->key) + " = " + s_Value->second + "\n";
        s_AnySetting = true;
    }

    if (!s_AnySetting)
        s_Out += "  (none read)\n";

    s_Out +=
        "\nOther mods: " + (p_Context.otherMods.empty() ? std::string("(none)") : Joined(p_Context.otherMods, ", ")) +
        "\n";

    // The description as the player wrote it, as the form link has it; the context redacted.
    const std::string_view s_Description = Trim(p_Description);
    std::string s_Head = s_DisplayName + " bug report\n\nWhat happened:\n";
    s_Head += s_Description.empty() ? std::string_view("(no description given)") : s_Description;
    s_Head += "\n\n";
    return s_Head + Redact(s_Out, "");
}

std::vector<std::string> EnabledMods(std::string_view p_ModsIniText, std::string_view p_OwnMod) {
    std::vector<std::string> s_Mods;

    for (const std::string_view s_Raw : SplitLines(p_ModsIniText)) {
        const std::string_view s_Line = Trim(s_Raw);

        if (s_Line.size() < 2 || s_Line.front() != '[' || s_Line.back() != ']')
            continue;

        const std::string_view s_Name = Trim(s_Line.substr(1, s_Line.size() - 2));

        if (s_Name.empty() || EqualsNoCase(s_Name, "sdk") || EqualsNoCase(s_Name, p_OwnMod))
            continue;

        s_Mods.emplace_back(s_Name);
    }

    return s_Mods;
}

// --- The GitHub bug form ---

GitHubFormFields FormFieldsFor(const ReportContext& p_Context, std::string_view p_Description, ReportRange p_Range,
                               std::string_view p_Span) {
    GitHubFormFields s_Fields;
    s_Fields.edition = std::string(EditionOf(p_Context.edition).displayName);
    s_Fields.whatHappened = std::string(Trim(p_Description));
    s_Fields.when = RangeLine(p_Range, p_Span) + "; report made " + DateClockText(p_Context.localTime) + " (" +
                    UtcOffsetText(p_Context.utcOffsetMinutes) + ")";
    s_Fields.where = p_Context.map.empty() ? std::string("(unknown)") : p_Context.map;
    s_Fields.version = p_Context.modVersion;
    s_Fields.otherMods = Joined(p_Context.otherMods, ", ");
    return s_Fields;
}

std::string GitHubFormUrl(const GitHubFormFields& p_Fields) {
    // In the form's order.
    FormParam s_Params[] = {
        {"what-happened", p_Fields.whatHappened},
        {"when", p_Fields.when},
        {"where", p_Fields.where},
        {"edition", p_Fields.edition},
        {"version", p_Fields.version},
        {"other-mods", p_Fields.otherMods},
    };
    FormParam& s_WhatHappened = s_Params[0];
    FormParam& s_OtherMods = s_Params[std::size(s_Params) - 1];
    std::string s_Url = FormUrl(s_Params);

    if (s_Url.size() <= kMaxFormUrlChars)
        return s_Url;

    // The description is always in report.txt.
    s_WhatHappened.value = {};
    s_Url = FormUrl(s_Params);

    if (s_Url.size() <= kMaxFormUrlChars)
        return s_Url;

    s_OtherMods.value = {};
    const std::string s_Rest = FormUrl(s_Params);
    const size_t s_Overhead = s_Rest.size() + std::string_view("&other-mods=").size();

    if (s_Overhead < kMaxFormUrlChars)
        s_OtherMods.value = FitEncoded(p_Fields.otherMods, kMaxFormUrlChars - s_Overhead);

    return FormUrl(s_Params);
}

// --- The zip ---

std::optional<std::string> BundleFileName(std::string_view p_Base, LocalTime p_LocalTime,
                                          const std::function<bool(const std::string&)>& p_Exists) {
    const DateTimeParts s_Parts = Parts(p_LocalTime);
    const std::string s_Stem = std::string(p_Base) + std::string(kBundleInfix) + Pad(s_Parts.year, 4) +
                               Pad(static_cast<int>(s_Parts.month), 2) + Pad(static_cast<int>(s_Parts.day), 2) + "-" +
                               Pad(s_Parts.hour, 2) + Pad(s_Parts.minute, 2) + Pad(s_Parts.second, 2);

    for (int s_Number = 1; s_Number <= kMaxBundleNames; ++s_Number) {
        const std::string s_Name = s_Stem + (s_Number == 1 ? "" : "-" + std::to_string(s_Number)) + ".zip";

        if (!p_Exists || !p_Exists(s_Name))
            return s_Name;
    }

    return std::nullopt;
}

std::vector<std::pair<std::string, std::string>> ZipEntries(const ReportContext& p_Context,
                                                            std::string_view p_Description, ReportRange p_Range,
                                                            const ParsedLogs& p_Logs, LocalTime p_Now,
                                                            std::string_view p_UsernameLeaf) {
    const std::string s_Span = Span(p_Range, p_Logs, p_Now);
    std::vector<std::pair<std::string, std::string>> s_Entries;

    s_Entries.emplace_back("report.txt", ReportText(p_Context, p_Description, p_Range, s_Span));
    s_Entries.emplace_back(
        "log.txt",
        Redact("=== " + RangeLine(p_Range, s_Span) + " ===\n" + SliceLog(p_Range, p_Logs, p_Now), p_UsernameLeaf));
    return s_Entries;
}

// --- The Create button ---

FailureMessage FailureText(ReportError p_Error, char p_Drive) {
    switch (p_Error) {
        case ReportError::DiskFull: {
            const char s_Drive = static_cast<char>(p_Drive >= 'a' && p_Drive <= 'z' ? p_Drive - 'a' + 'A' : p_Drive);

            if (!IsAlpha(s_Drive))
                return {"The disk is full.",
                        "Free up space on the disk, then try again. No partial file was left behind."};

            return {"The disk is full.", std::string("Free up space on drive ") + s_Drive +
                                             ":, then try again. No partial file was left behind."};
        }
        case ReportError::FolderCreate: return {"The bug-reports folder can't be created.", std::string(kOtherHelper)};
        case ReportError::LogRead: return {"The log can't be read.", std::string(kOtherHelper)};
        case ReportError::Write:
        case ReportError::Rename: return {"Windows refused to save the file.", std::string(kOtherHelper)};
        case ReportError::Unknown: break;
    }

    return {"Something went wrong while saving.", std::string(kOtherHelper)};
}

bool Busy(const BundleState& p_State) {
    return p_State.kind == BundleKind::Creating;
}

bool BeginBundle(BundleState& p_State, double p_Now) {
    if (Busy(p_State))
        return false;

    BundleState s_Creating;
    s_Creating.kind = BundleKind::Creating;
    s_Creating.startedAt = p_Now;
    s_Creating.createdBefore =
        p_State.kind == BundleKind::Created || (p_State.kind == BundleKind::Failed && p_State.createdBefore);
    p_State = std::move(s_Creating);
    return true;
}

void FinishBundle(BundleState& p_State, std::string p_Path) {
    if (!Busy(p_State))
        return;

    BundleState s_Created;
    s_Created.kind = BundleKind::Created;
    s_Created.path = std::move(p_Path);
    s_Created.createdBefore = p_State.createdBefore;
    p_State = std::move(s_Created);
}

void FailBundle(BundleState& p_State, ReportError p_Error, char p_Drive) {
    if (!Busy(p_State))
        return;

    BundleState s_Failed;
    s_Failed.kind = BundleKind::Failed;
    s_Failed.error = p_Error;
    s_Failed.drive = p_Drive;
    s_Failed.createdBefore = p_State.createdBefore;
    p_State = std::move(s_Failed);
}

std::string ProgressText(const BundleState& p_State, double p_Now) {
    if (!Busy(p_State) || p_Now - p_State.startedAt < kProgressDelaySeconds)
        return {};

    if (p_State.total == 0)
        return "Reading the logs\xE2\x80\xA6";

    return "Adding files to the zip: " + std::to_string(p_State.done) + " of " + std::to_string(p_State.total);
}

} // namespace fr
