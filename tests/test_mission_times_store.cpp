#include "MissionTimesStore.h"

#include "MissionTimesFile.h"
#include "UnreadFile.h"
#include "doctest.h"
#include "support/TempFilesTestUtil.h"

#include <string>
#include <vector>

namespace {

using fr::MissionRun;
using fr::MissionTimesStore;
using fr::test::ReadFile;
using fr::test::TempDir;
using fr::test::WriteFile;

const std::string kParis = "assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity";
const std::string kMiami = "assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity";
const MissionRun kFirst {kParis, 119, {558, 169}};
const MissionRun kSecond {kMiami, 117, {1234}};
const MissionRun kThird {kParis, 119, {700, 20, 30}};

using Runs = std::vector<MissionRun>;

Runs InFile(const std::filesystem::path& file) {
    return fr::RunsOf(fr::ParseMissionTimes(ReadFile(file)));
}

const std::string kOnlyFirst = fr::FormatMissionTimes({.runs = {{kFirst}}});

} // namespace

TEST_CASE("mission times store: with no file the history is empty but usable, and a win makes one") {
    const TempDir dir("fr_times_new");
    MissionTimesStore store(dir.path / "times.txt");

    CHECK(store.Load().runs == Runs {});
    CHECK(store.Save(kFirst).saved);
    CHECK(store.Load().runs == Runs {kFirst});
}

TEST_CASE("mission times store: a win the other mod saved meanwhile is kept") {
    const TempDir dir("fr_times_shared");
    const std::filesystem::path file = dir.path / "times.txt";
    MissionTimesStore randomizer(file);
    MissionTimesStore essentials(file);

    CHECK(randomizer.Load().runs == Runs {});
    CHECK(essentials.Save(kFirst).saved);
    CHECK(randomizer.Save(kSecond).saved);
    CHECK(essentials.Save(kThird).saved);
    CHECK(InFile(file) == Runs {kFirst, kSecond, kThird});
    CHECK(randomizer.Load().runs == Runs {kFirst, kSecond, kThird});
}

TEST_CASE("mission times store: bad lines are counted in the note and gone after the next win") {
    const TempDir dir("fr_times_bad_lines");
    const std::filesystem::path file = dir.path / "times.txt";
    WriteFile(file, kOnlyFirst + "garbage\nmore garbage\n");
    MissionTimesStore store(file);

    const MissionTimesStore::History history = store.Load();
    CHECK(history.runs == Runs {kFirst});
    CHECK(history.note.find('2') != std::string::npos);
    CHECK(store.Save(kSecond).saved);
    CHECK(store.Load().note.empty());
    CHECK(InFile(file) == Runs {kFirst, kSecond});
}

TEST_CASE("mission times store: a file that isn't a history is moved aside at the next win, not before") {
    for (const std::string& text :
         {std::string("my own notes\n"), "freelancer-times 1\nmap|objective\n" + kParis + "|119\n",
          kOnlyFirst + std::string(fr::kMaxMissionTimesBytes, 'x')}) {
        const TempDir dir("fr_times_not_ours");
        const std::filesystem::path file = dir.path / "times.txt";
        WriteFile(file, text);
        MissionTimesStore store(file);

        const MissionTimesStore::History history = store.Load();
        CHECK(history.runs == Runs {});
        CHECK_FALSE(history.note.empty());
        CHECK(ReadFile(file) == text);

        const MissionTimesStore::Saved saved = store.Save(kSecond);
        CHECK(saved.saved);
        CHECK_FALSE(saved.note.empty());
        CHECK(ReadFile(fr::UnreadPath(file)) == text);
        CHECK(InFile(file) == Runs {kSecond});
    }
}

TEST_CASE("mission times store: a win saved by an older mod keeps the columns only a newer one knows") {
    const TempDir dir("fr_times_columns");
    const std::filesystem::path file = dir.path / "times.txt";
    WriteFile(file, "freelancer-times 1\nmood|map|objective|times\ncalm|" + kParis + "|119|558,169\n");
    MissionTimesStore store(file);

    CHECK(store.Load().runs == Runs {kFirst});
    CHECK(store.Save(kSecond).saved);
    CHECK(store.Load().runs == Runs {kFirst, kSecond});

    const fr::MissionTimes times = fr::ParseMissionTimes(ReadFile(file));
    CHECK(times.otherColumns == std::vector<std::string> {"mood"});
    REQUIRE(times.runs.size() == 2);
    CHECK(times.runs[0].others == std::vector<std::string> {"calm"});
    CHECK(times.runs[1].others == std::vector<std::string> {""});
}

TEST_CASE("mission times store: a newer version's file is neither used nor changed") {
    for (const size_t more : {size_t {0}, fr::kMaxMissionTimesBytes}) {
        const TempDir dir("fr_times_newer");
        const std::filesystem::path file = dir.path / "times.txt";
        const std::string text =
            "freelancer-times 2\nmap|objective|times\n" + kParis + "|119|558\n" + std::string(more, 'x');
        WriteFile(file, text);
        MissionTimesStore store(file);

        CHECK_FALSE(store.Load().runs);
        CHECK_FALSE(store.Save(kSecond).saved);
        CHECK(ReadFile(file) == text);
        CHECK_FALSE(std::filesystem::exists(fr::UnreadPath(file)));
    }
}

TEST_CASE("mission times store: a win that can't be written counts at once and is saved with the next") {
    const TempDir dir("fr_times_unwritten");
    const std::filesystem::path file = dir.path / "times.txt";
    WriteFile(file, kOnlyFirst);
    // A folder has the temporary file's name.
    std::filesystem::create_directories(dir.path / "times.txt.tmp" / "inside");
    MissionTimesStore store(file);

    CHECK_FALSE(store.Save(kSecond).saved);
    CHECK(InFile(file) == Runs {kFirst});
    CHECK(store.Load().runs == Runs {kFirst, kSecond});

    std::filesystem::remove_all(dir.path / "times.txt.tmp");
    CHECK(store.Save(kThird).saved);
    CHECK(InFile(file) == Runs {kFirst, kSecond, kThird});
    CHECK(store.Load().runs == Runs {kFirst, kSecond, kThird});
}

TEST_CASE("mission times store: a file that can't be read stays, and its win is saved later") {
    const TempDir dir("fr_times_unread");
    const std::filesystem::path file = dir.path / "times.txt";
    // A folder has the name.
    std::filesystem::create_directories(file / "inside");
    MissionTimesStore store(file);

    CHECK_FALSE(store.Load().runs);
    CHECK_FALSE(store.Save(kFirst).saved);
    CHECK(std::filesystem::exists(file / "inside"));

    std::filesystem::remove_all(file);
    CHECK(store.Save(kSecond).saved);
    CHECK(InFile(file) == Runs {kFirst, kSecond});
}
