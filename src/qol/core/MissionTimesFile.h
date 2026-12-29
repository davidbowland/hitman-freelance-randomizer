#pragma once

// The text of the file that keeps the won missions' times (MissionTimes.h), which Freelancer Essentials and the
// Randomizer share. Its first line is "freelancer-times 1"; then one line per win, oldest first:
//   map|targets|first|gap,gap
// with the map's scene and whole tenths of a second. The gaps are empty for one target.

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
    BadHeader, // not this file, or damaged
    TooBig,    // this version's, over kMaxMissionTimesBytes
};

struct MissionTimes {
    MissionTimesRead read = MissionTimesRead::Ok;
    std::vector<MissionRun> runs; // oldest first; empty unless Ok
    size_t badLines = 0;          // skipped
};

// Any text is safe. Keeps the newest runs of each map (kRunsKeptPerMap).
MissionTimes ParseMissionTimes(std::string_view text);

// Adds the newest run and drops that map's oldest past kRunsKeptPerMap.
void AddRun(std::vector<MissionRun>& runs, MissionRun run);

std::string FormatMissionTimes(const std::vector<MissionRun>& runs);

} // namespace fr
