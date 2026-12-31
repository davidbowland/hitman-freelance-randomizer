#pragma once

// The file of won missions' times (MissionTimesFile.h) on disk, which Freelancer Essentials and the Randomizer share.
// Nothing is kept from it between calls, so what the other mod or the player changed is always seen.

#include "MissionTimes.h"
#include "MissionTimesFile.h"

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace fr {

// Any thread. Each call reads the file, at most a little over kMaxMissionTimesBytes of it.
class MissionTimesStore {
public:
    // An empty path: the mods folder isn't known, so no file is read or written.
    explicit MissionTimesStore(std::filesystem::path path) : m_Path(std::move(path)) {}

    struct History {
        std::optional<std::vector<MissionRun>> runs; // oldest first; empty: can't be used now
        std::string note;                            // for the log: what is wrong with the file, if anything
    };
    // The file's runs, then those Save couldn't write yet.
    History Load();

    struct Saved {
        bool saved = false;
        std::string note; // for the log: why it wasn't saved, or what became of the file that was there
    };
    // Adds the run to the file as it is now. One that can't be written is kept for the next call, except beside a newer
    // version's file. A file that isn't a history is moved aside first (MoveUnreadAside).
    Saved Save(MissionRun run);

private:
    const std::filesystem::path m_Path;
    std::mutex m_Mutex;             // the file and the runs below
    std::vector<FileRun> m_Unsaved; // at most kRunsKept of each map and objective
};

} // namespace fr
