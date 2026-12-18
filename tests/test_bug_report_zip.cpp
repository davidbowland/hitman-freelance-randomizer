#include "doctest.h"

#include "BugReportZip.h"
#include "support/TempFilesTestUtil.h"

#include <miniz.h>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace {

using fr::ZipError;
using fr::test::ReadFile;
using fr::test::TempDir;
using fr::test::WriteFile;

using Entries = std::vector<std::pair<std::string, std::string>>;

struct ReadEntry {
    std::string name;
    std::string bytes;
    bool deflated = false;
};

// Every entry of the zip file at p_Path, in archive order, read back with miniz's reader. Empty when it isn't a zip.
std::optional<std::vector<ReadEntry>> ReadZip(const std::filesystem::path& p_Path) {
    const std::string s_File = ReadFile(p_Path);
    mz_zip_archive s_Zip {};

    if (!mz_zip_reader_init_mem(&s_Zip, s_File.data(), s_File.size(), 0))
        return std::nullopt;

    std::vector<ReadEntry> s_Entries;
    bool s_Ok = true;

    for (mz_uint s_Index = 0; s_Index < mz_zip_reader_get_num_files(&s_Zip); ++s_Index) {
        mz_zip_archive_file_stat s_Stat {};

        if (!mz_zip_reader_file_stat(&s_Zip, s_Index, &s_Stat)) {
            s_Ok = false;
            break;
        }

        size_t s_Size = 0;
        void* s_Data = mz_zip_reader_extract_to_heap(&s_Zip, s_Index, &s_Size, 0);

        if (s_Data == nullptr && s_Stat.m_uncomp_size != 0) {
            s_Ok = false;
            break;
        }

        ReadEntry s_Entry;
        s_Entry.name = s_Stat.m_filename;
        s_Entry.bytes.assign(static_cast<const char*>(s_Data), s_Size);
        s_Entry.deflated = s_Stat.m_method == MZ_DEFLATED;
        s_Entries.push_back(std::move(s_Entry));
        mz_free(s_Data);
    }

    mz_zip_reader_end(&s_Zip);

    if (!s_Ok)
        return std::nullopt;

    return s_Entries;
}

// The names of everything directly in p_Folder.
std::vector<std::string> Listing(const std::filesystem::path& p_Folder) {
    std::vector<std::string> s_Names;

    for (const auto& s_Item : std::filesystem::directory_iterator(p_Folder))
        s_Names.push_back(s_Item.path().filename().string());

    return s_Names;
}

Entries SampleEntries() {
    return {
        {"report.txt", "What happened: the safe never opened.\n"},
        {"focus.log", std::string(4000, 'x') + "\n[2026-12-18 21:31:00.000] end\n"},
        {"FreelancerRandomizer.log", std::string("binary \0 bytes \xff\x01 kept", 22)},
        {"empty.log", ""},
    };
}

} // namespace

TEST_CASE("bug report zip: the archive reads back with the same names and bytes, in order") {
    TempDir s_Dir("fr-bug-report-zip-test-round-trip");
    const std::filesystem::path s_Zip = s_Dir.path / "report.zip";
    const Entries s_Entries = SampleEntries();

    CHECK_FALSE(fr::WriteZipAtomic(s_Zip, s_Entries, {}, {}).has_value());

    const std::optional<std::vector<ReadEntry>> s_Read = ReadZip(s_Zip);
    REQUIRE(s_Read.has_value());
    REQUIRE(s_Read->size() == s_Entries.size());

    for (size_t s_Index = 0; s_Index < s_Entries.size(); ++s_Index) {
        CHECK((*s_Read)[s_Index].name == s_Entries[s_Index].first);
        CHECK((*s_Read)[s_Index].bytes == s_Entries[s_Index].second);
    }

    // The long, repetitive log is deflated rather than stored.
    CHECK((*s_Read)[1].deflated);
    CHECK(Listing(s_Dir.path) == std::vector<std::string> {"report.zip"});
}

TEST_CASE("bug report zip: a missing folder is created, however deep") {
    TempDir s_Dir("fr-bug-report-zip-test-folder");
    const std::filesystem::path s_Zip = s_Dir.path / "mods" / "bug-reports" / "report.zip";

    CHECK_FALSE(fr::WriteZipAtomic(s_Zip, SampleEntries(), {}, {}).has_value());

    const std::optional<std::vector<ReadEntry>> s_Read = ReadZip(s_Zip);
    REQUIRE(s_Read.has_value());
    CHECK(s_Read->size() == SampleEntries().size());
}

TEST_CASE("bug report zip: a folder name with non-ASCII characters works") {
    TempDir s_Dir("fr-bug-report-zip-test-non-ascii");
    const std::filesystem::path s_Zip = s_Dir.path / std::filesystem::path(u8"Jörg Müller ドキュメント") / "report.zip";

    CHECK_FALSE(fr::WriteZipAtomic(s_Zip, SampleEntries(), {}, {}).has_value());
    CHECK(ReadZip(s_Zip).has_value());
}

TEST_CASE("bug report zip: an existing file is never overwritten, and no temp file is left") {
    TempDir s_Dir("fr-bug-report-zip-test-name-taken");
    const std::filesystem::path s_Zip = s_Dir.path / "report.zip";
    WriteFile(s_Zip, "the earlier report");

    CHECK(fr::WriteZipAtomic(s_Zip, SampleEntries(), {}, {}) == ZipError::NameTaken);

    CHECK(ReadFile(s_Zip) == "the earlier report");
    CHECK(Listing(s_Dir.path) == std::vector<std::string> {"report.zip"});
}

TEST_CASE("bug report zip: a folder that can't be created fails with nothing written") {
    TempDir s_Dir("fr-bug-report-zip-test-folder-create");
    // A file where the folder should be.
    WriteFile(s_Dir.path / "bug-reports", "not a folder");

    CHECK(fr::WriteZipAtomic(s_Dir.path / "bug-reports" / "report.zip", SampleEntries(), {}, {}) ==
          ZipError::FolderCreate);

    CHECK(Listing(s_Dir.path) == std::vector<std::string> {"bug-reports"});
    CHECK(ReadFile(s_Dir.path / "bug-reports") == "not a folder");
}

TEST_CASE("bug report zip: progress is reported after each entry, counting up to the total") {
    TempDir s_Dir("fr-bug-report-zip-test-progress");
    const Entries s_Entries = SampleEntries();
    std::vector<std::pair<size_t, size_t>> s_Calls;

    const auto s_OnProgress = [&](size_t p_Done, size_t p_Total) { s_Calls.emplace_back(p_Done, p_Total); };

    CHECK_FALSE(fr::WriteZipAtomic(s_Dir.path / "report.zip", s_Entries, s_OnProgress, {}).has_value());

    CHECK(s_Calls == std::vector<std::pair<size_t, size_t>> {{1, 4}, {2, 4}, {3, 4}, {4, 4}});
}

TEST_CASE("bug report zip: a progress callback that throws propagates, and no zip or temp file is left") {
    TempDir s_Dir("fr-bug-report-zip-test-progress-throws");
    const std::filesystem::path s_Zip = s_Dir.path / "report.zip";
    const auto s_OnProgress = [](size_t, size_t) { throw std::runtime_error("progress failed"); };

    CHECK_THROWS_AS(fr::WriteZipAtomic(s_Zip, SampleEntries(), s_OnProgress, {}), std::runtime_error);

    CHECK_FALSE(std::filesystem::exists(s_Zip));
    CHECK_FALSE(std::filesystem::exists(s_Dir.path / "report.zip.tmp"));
    CHECK(Listing(s_Dir.path).empty());
}

TEST_CASE("bug report zip: a stop request between entries writes nothing") {
    TempDir s_Dir("fr-bug-report-zip-test-stop");
    std::stop_source s_Stop;
    size_t s_Calls = 0;

    // The stop arrives while the first entry is being reported, as the mod's shutdown would.
    const auto s_OnProgress = [&](size_t, size_t) {
        ++s_Calls;
        s_Stop.request_stop();
    };

    CHECK(fr::WriteZipAtomic(s_Dir.path / "report.zip", SampleEntries(), s_OnProgress, s_Stop.get_token()) ==
          ZipError::Stopped);

    CHECK(s_Calls == 1);
    CHECK(Listing(s_Dir.path).empty());
}

TEST_CASE("bug report zip: a stop requested before the start writes nothing") {
    TempDir s_Dir("fr-bug-report-zip-test-stop-early");
    // The zip's folder doesn't exist yet: a stop must not create it either.
    const std::filesystem::path s_Folder = s_Dir.path / "bug-reports";
    std::stop_source s_Stop;
    s_Stop.request_stop();
    size_t s_Calls = 0;
    const auto s_OnProgress = [&](size_t, size_t) { ++s_Calls; };

    CHECK(fr::WriteZipAtomic(s_Folder / "report.zip", SampleEntries(), s_OnProgress, s_Stop.get_token()) ==
          ZipError::Stopped);

    CHECK(s_Calls == 0);
    CHECK_FALSE(std::filesystem::exists(s_Folder));
    CHECK(Listing(s_Dir.path).empty());
}
