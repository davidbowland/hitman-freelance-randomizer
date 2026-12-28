#include "UnreadFile.h"
#include "doctest.h"
#include "support/TempFilesTestUtil.h"

using fr::UnreadMove;
using fr::test::ReadFile;
using fr::test::TempDir;
using fr::test::WriteFile;

TEST_CASE("unread file: moved aside whole, so its own name is free for a new one") {
    const TempDir dir("fr_unread_moved");
    const std::filesystem::path file = dir.path / "state.txt";
    WriteFile(file, "the original\n");

    std::error_code error;
    CHECK(fr::MoveUnreadAside(file, error) == UnreadMove::Moved);
    WriteFile(file, "a new one\n");

    CHECK(ReadFile(fr::UnreadPath(file)) == "the original\n");
    CHECK(ReadFile(file) == "a new one\n");
}

TEST_CASE("unread file: a later one replaces the one kept earlier") {
    const TempDir dir("fr_unread_replaced");
    const std::filesystem::path file = dir.path / "state.txt";
    std::error_code error;

    for (const char* text : {"first, and longer\n", "second\n"}) {
        WriteFile(file, text);
        CHECK(fr::MoveUnreadAside(file, error) == UnreadMove::Moved);
    }

    CHECK(ReadFile(fr::UnreadPath(file)) == "second\n");
    CHECK(std::distance(std::filesystem::directory_iterator(dir.path), std::filesystem::directory_iterator()) == 1);
}

TEST_CASE("unread file: a file that is gone leaves the one kept earlier alone") {
    const TempDir dir("fr_unread_missing");
    const std::filesystem::path file = dir.path / "state.txt";
    WriteFile(fr::UnreadPath(file), "kept earlier\n");

    std::error_code error;
    CHECK(fr::MoveUnreadAside(file, error) == UnreadMove::Missing);
    CHECK(ReadFile(fr::UnreadPath(file)) == "kept earlier\n");
}

TEST_CASE("unread file: when it can't be moved, it stays as it was") {
    const TempDir dir("fr_unread_failed");
    const std::filesystem::path file = dir.path / "state.txt";
    WriteFile(file, "the original\n");
    // A folder has the name.
    std::filesystem::create_directories(fr::UnreadPath(file) / "inside");

    std::error_code error;
    CHECK(fr::MoveUnreadAside(file, error) == UnreadMove::Failed);
    CHECK(error);
    CHECK(ReadFile(file) == "the original\n");
}
