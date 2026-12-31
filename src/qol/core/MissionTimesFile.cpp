#include "MissionTimesFile.h"

#include "FreelancerMaps.h"
#include "TimedLimits.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <optional>
#include <utility>

namespace fr {

namespace {

constexpr std::string_view kName = "freelancer-times ";
constexpr std::string_view kVersion = "1";
// The columns this version reads (ParseRun) and writes (ValuesOf). A new one goes last, after the needed ones, and is
// empty for a win that lacks it.
enum Column : size_t { Map, Objective, Times, ColumnCount };
constexpr std::array<std::string_view, ColumnCount> kColumns {"map", "objective", "times"};
constexpr size_t kNeededColumns = Times + 1;
constexpr int kMostObjective = 9999;
constexpr std::string_view kScenePrefix = "assembly:/"; // every map's

constexpr std::string_view kUtf8Mark = "\xEF\xBB\xBF"; // some editors add it

std::vector<std::string_view> Split(std::string_view text, char separator) {
    std::vector<std::string_view> parts;

    for (size_t at = text.find(separator); at != std::string_view::npos; at = text.find(separator)) {
        parts.push_back(text.substr(0, at));
        text.remove_prefix(at + 1);
    }

    parts.push_back(text);
    return parts;
}

// The text's first line, which is taken off it.
std::string_view CutLine(std::string_view& rest) {
    const size_t at = rest.find('\n');
    std::string_view line = rest.substr(0, at);
    rest.remove_prefix(at == std::string_view::npos ? rest.size() : at + 1);

    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
        line.remove_suffix(1);

    return line;
}

// The whole text as a number from least to most.
std::optional<int> WholeNumber(std::string_view text, int least, int most) {
    int value = 0;
    const char* const end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, value);
    return error == std::errc() && stop == end && value >= least && value <= most ? std::optional(value) : std::nullopt;
}

MissionTimesRead ReadHeader(std::string_view line) {
    if (!line.starts_with(kName))
        return MissionTimesRead::BadHeader;

    const std::string_view version = line.substr(kName.size());

    if (version == kVersion)
        return MissionTimesRead::Ok;

    // However many digits: a version too large to hold is newer too.
    const bool number = !version.empty() && version.front() != '0' &&
                        std::all_of(version.begin(), version.end(), [](char c) { return c >= '0' && c <= '9'; });
    return number ? MissionTimesRead::Newer : MissionTimesRead::BadHeader;
}

// Where the file has each column.
struct Layout {
    std::array<size_t, ColumnCount> known {}; // count for one it lacks
    std::vector<size_t> others;
    size_t count = 0;
};

// Empty when a needed column is missing or any is named twice.
std::optional<Layout> ReadLayout(const std::vector<std::string_view>& names) {
    Layout layout;
    layout.count = names.size();

    for (size_t i = 0; i < names.size(); ++i) {
        if (std::count(names.begin(), names.end(), names[i]) > 1)
            return std::nullopt;

        if (std::find(kColumns.begin(), kColumns.end(), names[i]) == kColumns.end())
            layout.others.push_back(i);
    }

    for (size_t column = 0; column < ColumnCount; ++column) {
        const auto at = std::find(names.begin(), names.end(), kColumns[column]);

        if (at == names.end() && column < kNeededColumns)
            return std::nullopt;

        layout.known[column] = static_cast<size_t>(at - names.begin());
    }

    return layout;
}

std::optional<FileRun> ParseRun(std::string_view line, const Layout& layout) {
    const std::vector<std::string_view> values = Split(line, '|');

    // With too many, a value may be under the wrong name.
    if (values.size() > layout.count ||
        *std::max_element(layout.known.begin(), layout.known.begin() + kNeededColumns) >= values.size())
        return std::nullopt;

    const auto valueAt = [&](size_t at) { return at < values.size() ? values[at] : std::string_view(); };
    const auto value = [&](Column column) { return valueAt(layout.known[column]); };
    const FreelancerMap* const map = FindFreelancerMap(value(Map));
    const std::optional<int> objective = WholeNumber(value(Objective), 1, kMostObjective);

    // A newer version may know the map, or the objective.
    if ((!map && !value(Map).starts_with(kScenePrefix)) || !objective)
        return std::nullopt;

    FileRun run {{std::string(map ? map->scene : value(Map)), *objective, {}}};

    for (const std::string_view text : Split(value(Times), ',')) {
        const std::optional<int> time = WholeNumber(text, 0, kMaxRunTenths);

        if (!time)
            return std::nullopt;

        run.run.times.push_back(*time);
    }

    const TimedObjective* const known = TimedObjectiveByNumber(*objective);

    if (run.run.times.size() > (known && known->perTarget ? size_t {kMaxRunTargets} : kMaxRunTimes))
        return std::nullopt;

    for (const size_t at : layout.others)
        run.others.emplace_back(valueAt(at));

    return run;
}

std::array<std::string, ColumnCount> ValuesOf(const MissionRun& run) {
    std::array<std::string, ColumnCount> values;
    values[Map] = run.map;
    values[Objective] = std::to_string(run.objective);

    for (size_t i = 0; i < run.times.size(); ++i)
        values[Times] += (i > 0 ? "," : "") + std::to_string(run.times[i]);

    return values;
}

std::string Format(const MissionTimes& times, size_t others) {
    std::string text = std::string(kName) + std::string(kVersion) + '\n';

    for (size_t i = 0; i < kColumns.size(); ++i)
        text += (i > 0 ? "|" : "") + std::string(kColumns[i]);

    for (size_t i = 0; i < others; ++i)
        text += '|' + times.otherColumns[i];

    text += '\n';

    for (const FileRun& run : times.runs) {
        const std::array<std::string, ColumnCount> values = ValuesOf(run.run);

        for (size_t i = 0; i < values.size(); ++i)
            text += (i > 0 ? "|" : "") + values[i];

        for (size_t i = 0; i < others; ++i)
            text += '|' + (i < run.others.size() ? run.others[i] : std::string());

        text += '\n';
    }

    return text;
}

} // namespace

void AddRun(std::vector<FileRun>& runs, FileRun run) {
    const auto alike = [&](const FileRun& other) {
        return other.run.objective == run.run.objective && other.run.map == run.run.map;
    };

    if (static_cast<size_t>(std::count_if(runs.begin(), runs.end(), alike)) >= kRunsKept)
        runs.erase(std::find_if(runs.begin(), runs.end(), alike));

    runs.push_back(std::move(run));
}

MissionTimes ParseMissionTimes(std::string_view text) {
    const bool tooBig = text.size() > kMaxMissionTimesBytes;

    if (text.starts_with(kUtf8Mark))
        text.remove_prefix(kUtf8Mark.size());

    MissionTimes times;
    times.read = ReadHeader(CutLine(text));

    // The header comes first: a newer version's file is left alone at any size.
    if (times.read == MissionTimesRead::Ok && tooBig)
        times.read = MissionTimesRead::TooBig;

    if (times.read != MissionTimesRead::Ok)
        return times;

    std::string_view names;

    while (names.empty() && !text.empty())
        names = CutLine(text);

    const std::vector<std::string_view> columns = Split(names, '|');
    const std::optional<Layout> layout = ReadLayout(columns);

    if (!layout) {
        times.read = MissionTimesRead::BadHeader;
        return times;
    }

    for (const size_t at : layout->others)
        times.otherColumns.emplace_back(columns[at]);

    while (!text.empty()) {
        const std::string_view line = CutLine(text);

        if (line.empty())
            continue;

        if (std::optional<FileRun> run = ParseRun(line, *layout))
            AddRun(times.runs, std::move(*run));
        else
            ++times.badLines;
    }

    return times;
}

std::vector<MissionRun> RunsOf(const MissionTimes& times) {
    std::vector<MissionRun> runs;

    for (const FileRun& run : times.runs)
        runs.push_back(run.run);

    return runs;
}

std::string FormatMissionTimes(const MissionTimes& times) {
    std::string text = Format(times, times.otherColumns.size());

    if (text.size() > kMaxMissionTimesBytes)
        text = Format(times, 0);

    if (text.size() > kMaxMissionTimesBytes) {
        MissionTimes known = times;
        std::erase_if(known.runs, [](const FileRun& run) {
            return !FindFreelancerMap(run.run.map) || !TimedObjectiveByNumber(run.run.objective);
        });
        text = Format(known, 0);
    }

    return text;
}

} // namespace fr
