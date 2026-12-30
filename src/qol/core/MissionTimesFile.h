#pragma once

// The text of the file that keeps the won missions' times (MissionTimes.h), which Freelancer Essentials and the
// Randomizer share. The version, the columns' names, then one line per win, oldest first:
//   freelancer-times 1
//   map|first|gaps
//   assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity|1386|478,512
// with the map's scene and whole tenths of a second. The gaps are empty for one target.
//
// How it changes, as one of the two mods may be older than the other:
//   - Columns are found by name, in any order.
//   - A new column needs no new version, but older files lack it, so a file without it must still be read.
//   - A column no mod needs is dropped by no longer naming it in kColumns. Without map, first or gaps, older mods
//     can't read the file: that takes a new version.
//   - Columns this version doesn't know are written back as they were, empty for the wins it adds.
//   - The version changes only when an older mod would get the file wrong, such as with another unit of time.

#include "MissionTimes.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

constexpr size_t kMaxMissionTimesBytes = 256 * 1024;
constexpr size_t kRunsKeptPerMap = 20;

enum class MissionTimesRead : uint8_t {
    Ok,
    Newer,     // a later version's file: leave it alone
    BadHeader, // not this file, or damaged: also when the columns' line lacks one it needs or names one twice
    TooBig,    // this version's, over kMaxMissionTimesBytes
};

// A win as the file holds it.
struct FileRun {
    MissionRun run;
    std::vector<std::string> others {}; // one for each of MissionTimes::otherColumns; the last ones may be left out

    bool operator==(const FileRun&) const = default;
};

struct MissionTimes {
    MissionTimesRead read = MissionTimesRead::Ok;
    std::vector<std::string> otherColumns {}; // the ones this version doesn't know
    std::vector<FileRun> runs {};             // oldest first; empty unless Ok
    size_t badLines = 0;                      // skipped
};

// Any text is safe. Keeps the newest runs of each map (kRunsKeptPerMap). A line may leave out its last values when none
// of them is one this version needs; a line with more values than columns is a bad one.
MissionTimes ParseMissionTimes(std::string_view text);

// Adds the newest run and drops that map's oldest past kRunsKeptPerMap.
void AddRun(std::vector<FileRun>& runs, FileRun run);

std::vector<MissionRun> RunsOf(const MissionTimes& times);

// Never more than kMaxMissionTimesBytes: the other columns are left out when they would make it so.
std::string FormatMissionTimes(const MissionTimes& times);

} // namespace fr
