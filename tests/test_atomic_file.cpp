#include "AtomicFile.h"
#include "doctest.h"
#include "support/TempFilesTestUtil.h"

using fr::test::ReadFile;
using fr::test::TempDir;
using fr::test::WriteFile;

namespace {

auto FilesIn(const std::filesystem::path& p_Folder) {
    return std::distance(std::filesystem::directory_iterator(p_Folder), std::filesystem::directory_iterator());
}

} // namespace

TEST_CASE("atomic file: the whole text replaces the old one, and nothing else is left") {
    const TempDir dir("fr_atomic_replaced");
    const std::filesystem::path file = dir.path / "state.txt";

    CHECK(fr::WriteFileAtomically(file, "first, and longer\r\n"));
    CHECK(ReadFile(file) == "first, and longer\r\n");
    CHECK(fr::WriteFileAtomically(file, "second\n"));
    CHECK(ReadFile(file) == "second\n");
    CHECK(FilesIn(dir.path) == 1);
}

TEST_CASE("atomic file: a failed write leaves the old file as it was") {
    const TempDir dir("fr_atomic_unwritten");
    const std::filesystem::path file = dir.path / "state.txt";
    WriteFile(file, "the original\n");
    // A folder has the temporary file's name.
    std::filesystem::create_directories(dir.path / "state.txt.tmp" / "inside");

    CHECK_FALSE(fr::WriteFileAtomically(file, "a new one\n"));
    CHECK(ReadFile(file) == "the original\n");
}

TEST_CASE("atomic file: a failed rename leaves no temporary file") {
    const TempDir dir("fr_atomic_unrenamed");
    // A folder has the file's name.
    std::filesystem::create_directories(dir.path / "state.txt" / "inside");

    CHECK_FALSE(fr::WriteFileAtomically(dir.path / "state.txt", "a new one\n"));
    CHECK(FilesIn(dir.path) == 1);
}
