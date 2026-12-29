#include "MissionTimesFile.h"

#include "FreelancerMaps.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <utility>

namespace fr {

namespace {

constexpr std::string_view kName = "freelancer-times ";
constexpr std::string_view kVersion = "1";
constexpr std::string_view kUtf8Mark = "\xEF\xBB\xBF"; // some editors add it

// The text up to the separator, which is taken off rest with it; all of rest without one.
std::string_view Cut(std::string_view& rest, char separator) {
    const size_t at = rest.find(separator);
    const std::string_view part = rest.substr(0, at);
    rest.remove_prefix(at == std::string_view::npos ? rest.size() : at + 1);
    return part;
}

std::string_view CutLine(std::string_view& rest) {
    std::string_view line = Cut(rest, '\n');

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

std::optional<MissionRun> ParseRun(std::string_view line) {
    if (std::count(line.begin(), line.end(), '|') != 3)
        return std::nullopt;

    const FreelancerMap* const map = FindFreelancerMap(Cut(line, '|'));
    const std::optional<int> targets = WholeNumber(Cut(line, '|'), 1, kMaxRunTargets);
    const std::optional<int> first = WholeNumber(Cut(line, '|'), 0, kMaxRunTenths);
    const auto gaps = static_cast<int>(line.empty() ? 0 : std::count(line.begin(), line.end(), ',') + 1);

    if (!map || !targets || !first || gaps != *targets - 1)
        return std::nullopt;

    MissionRun run {std::string(map->scene), *first, {}};

    for (int i = 0; i < gaps; ++i) {
        const std::optional<int> gap = WholeNumber(Cut(line, ','), 0, kMaxRunTenths);

        if (!gap)
            return std::nullopt;

        run.gaps.push_back(*gap);
    }

    return run;
}

} // namespace

void AddRun(std::vector<MissionRun>& runs, MissionRun run) {
    const auto sameMap = [&](const MissionRun& other) { return other.map == run.map; };

    if (static_cast<size_t>(std::count_if(runs.begin(), runs.end(), sameMap)) >= kRunsKeptPerMap)
        runs.erase(std::find_if(runs.begin(), runs.end(), sameMap));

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

    while (!text.empty()) {
        const std::string_view line = CutLine(text);

        if (line.empty())
            continue;

        if (std::optional<MissionRun> run = ParseRun(line))
            AddRun(times.runs, std::move(*run));
        else
            ++times.badLines;
    }

    return times;
}

std::string FormatMissionTimes(const std::vector<MissionRun>& runs) {
    std::string text = std::string(kName) + std::string(kVersion) + '\n';

    for (const MissionRun& run : runs) {
        text += run.map + '|' + std::to_string(run.Targets()) + '|' + std::to_string(run.first) + '|';

        for (size_t i = 0; i < run.gaps.size(); ++i)
            text += (i > 0 ? "," : "") + std::to_string(run.gaps[i]);

        text += '\n';
    }

    return text;
}

} // namespace fr
