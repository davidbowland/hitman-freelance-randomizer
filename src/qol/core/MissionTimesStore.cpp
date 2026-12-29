#include "MissionTimesStore.h"

#include "AtomicFile.h"
#include "MissionTimesFile.h"
#include "UnreadFile.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <system_error>

namespace fr {

namespace {

enum class FileState : uint8_t {
    Missing,
    Read,
    Newer,
    NotHistory, // too big, or its first line isn't ours
    Failed,     // there may be a file, but it couldn't be read
};

struct FileRead {
    FileState state = FileState::Failed;
    std::vector<MissionRun> runs;
    size_t badLines = 0;
};

FileRead ReadHistory(const std::filesystem::path& path) {
    if (path.empty())
        return {};

    std::error_code error;

    if (std::filesystem::status(path, error).type() == std::filesystem::file_type::not_found)
        return {FileState::Missing, {}, 0};

    const std::uintmax_t size = std::filesystem::file_size(path, error);

    if (error)
        return {};

    // One byte past the cap is enough for the parser to see that the file is too big, and it still sees the version.
    std::string text(static_cast<size_t>(std::min<std::uintmax_t>(size, kMaxMissionTimesBytes + 1)), '\0');
    std::ifstream in(path, std::ios::binary);

    if (!in.read(text.data(), static_cast<std::streamsize>(text.size())))
        return {};

    MissionTimes times = ParseMissionTimes(text);

    switch (times.read) {
        case MissionTimesRead::Ok: return {FileState::Read, std::move(times.runs), times.badLines};
        case MissionTimesRead::Newer: return {FileState::Newer, {}, 0};
        case MissionTimesRead::BadHeader:
        case MissionTimesRead::TooBig: break;
    }

    return {FileState::NotHistory, {}, 0};
}

void AddRuns(std::vector<MissionRun>& runs, const std::vector<MissionRun>& more) {
    for (const MissionRun& run : more)
        AddRun(runs, run);
}

std::string BadLinesText(size_t badLines) {
    return badLines == 0 ? std::string() : "lines skipped because they couldn't be read: " + std::to_string(badLines);
}

constexpr const char* kNewer = "a newer version of the mod wrote the file, so it is left alone";
constexpr const char* kFailed = "the file couldn't be read, so it is left alone";

} // namespace

MissionTimesStore::History MissionTimesStore::Load() {
    std::lock_guard lock(m_Mutex);
    FileRead file = ReadHistory(m_Path);

    if (file.state == FileState::Newer)
        return {{}, kNewer};

    if (file.state == FileState::Failed)
        return {{}, kFailed};

    History history {std::move(file.runs), BadLinesText(file.badLines)};
    AddRuns(*history.runs, m_Unsaved);

    if (file.state == FileState::NotHistory)
        history.note = "the file is damaged or too big; the next win moves it aside";

    return history;
}

MissionTimesStore::Saved MissionTimesStore::Save(MissionRun run) {
    std::lock_guard lock(m_Mutex);
    FileRead file = ReadHistory(m_Path);

    if (file.state == FileState::Newer)
        return {false, kNewer};

    AddRun(m_Unsaved, std::move(run));

    if (file.state == FileState::Failed)
        return {false, std::string(kFailed) + "; tried again at the next win"};

    std::string note = BadLinesText(file.badLines);

    if (file.state == FileState::NotHistory) {
        std::error_code error;

        if (MoveUnreadAside(m_Path, error) == UnreadMove::Failed)
            return {false, "the file is damaged or too big and couldn't be moved aside (" + error.message() +
                               "); tried again at the next win"};

        note = "the file there was damaged or too big; it is kept with .unread after its name";
    }

    AddRuns(file.runs, m_Unsaved);

    if (!WriteFileAtomically(m_Path, FormatMissionTimes(file.runs)))
        return {false, "the file couldn't be written; tried again at the next win"};

    m_Unsaved.clear();
    return {true, note};
}

} // namespace fr
