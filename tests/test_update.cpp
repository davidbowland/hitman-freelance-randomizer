#include "doctest.h"

#include "Edition.h"
#include "Update.h"
#include "support/TempFilesTestUtil.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>

namespace {

using fr::UpdateNotice;
using fr::UpdateSection;
using fr::UpdateStatus;
using fr::Version;
using fr::test::Bytes;
using fr::test::ReadFile;
using fr::test::TempDir;
using fr::test::WriteFile;

constexpr const char* kSha = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

std::string Manifest(const std::string& p_Version = "1.6.0", const std::string& p_MinSdk = "4.2.1",
                     const std::string& p_Sha = kSha, const std::string& p_Size = "8887808") {
    return "{\"version\":\"" + p_Version + "\",\"min_sdk\":\"" + p_MinSdk + "\",\"sha256\":\"" + p_Sha +
           "\",\"size\":" + p_Size + "}";
}

fr::UpdateManifest Release(Version p_Version, Version p_MinSdk = {4, 2, 1}) {
    fr::UpdateManifest s_Manifest;
    s_Manifest.version = p_Version;
    s_Manifest.minSdk = p_MinSdk;
    s_Manifest.sha256 = kSha;
    s_Manifest.size = 1;
    return s_Manifest;
}

} // namespace

TEST_CASE("update: ParseVersion reads three numbers, an optional v, and ignores a suffix") {
    CHECK(fr::ParseVersion("1.6.0") == Version {1, 6, 0});
    CHECK(fr::ParseVersion("v1.6.0") == Version {1, 6, 0});
    CHECK(fr::ParseVersion("V10.20.30") == Version {10, 20, 30});
    CHECK(fr::ParseVersion("4.2.1-dev") == Version {4, 2, 1});
    CHECK(fr::ParseVersion("4.2.1 (abc)") == Version {4, 2, 1});

    for (const char* s_Bad : {"", "v", "1", "1.6", "1.6.", "a.b.c", "1.x.0", "1..0", "-1.0.0", "1.6.0.1", "1.6.0.",
                              "1000000.0.0", "99999999999999999999.0.0", " 1.6.0"}) {
        CAPTURE(s_Bad);
        CHECK_FALSE(fr::ParseVersion(s_Bad).has_value());
    }
}

TEST_CASE("update: versions order by major, then minor, then patch") {
    CHECK(Version {1, 6, 0} > Version {1, 5, 9});
    CHECK(Version {1, 10, 0} > Version {1, 9, 0});
    CHECK(Version {2, 0, 0} > Version {1, 99, 99});
    CHECK(Version {1, 6, 1} > Version {1, 6, 0});
    CHECK(Version {1, 6, 0} == Version {1, 6, 0});
    CHECK(fr::VersionText({1, 10, 3}) == "1.10.3");
}

TEST_CASE("update: ParseUpdateManifest reads the release's manifest") {
    const auto s_Manifest = fr::ParseUpdateManifest(Manifest());
    REQUIRE(s_Manifest.has_value());
    CHECK(s_Manifest->version == Version {1, 6, 0});
    CHECK(s_Manifest->minSdk == Version {4, 2, 1});
    CHECK(s_Manifest->sha256 == kSha);
    CHECK(s_Manifest->size == 8887808);
}

TEST_CASE("update: ParseUpdateManifest takes whitespace, any key order, extra keys and an upper-case digest") {
    const std::string s_Json = "\n{\n  \"size\" : 12,\n  \"notes\": \"x\",\n  \"sha256\": \"" + std::string(64, 'A') +
                               "\",\n  \"min_sdk\": \"v4.3.0\",\n  \"version\": \"2.0.0\"\n}\n";
    const auto s_Manifest = fr::ParseUpdateManifest(s_Json);
    REQUIRE(s_Manifest.has_value());
    CHECK(s_Manifest->version == Version {2, 0, 0});
    CHECK(s_Manifest->minSdk == Version {4, 3, 0});
    CHECK(s_Manifest->sha256 == std::string(64, 'a'));
    CHECK(s_Manifest->size == 12);
}

TEST_CASE("update: ParseUpdateManifest refuses a manifest it can't trust") {
    const std::array<std::string, 19> s_Bad {
        "",
        "[]",
        "{}",
        "not json",
        Manifest() + "x",
        Manifest("1.6"),
        Manifest("1.6.0", "four"),
        Manifest("1.6.0", "4.2.1", "abc"),
        Manifest("1.6.0", "4.2.1", std::string(63, 'a') + "g"),
        Manifest("1.6.0", "4.2.1", kSha, "0"),
        Manifest("1.6.0", "4.2.1", kSha, "\"12\""),
        Manifest("1.6.0", "4.2.1", kSha, "67108865"),
        Manifest("1.6.0", "4.2.1", kSha, "99999999999999999999999"),
        Manifest("1.6.0", "4.2.1", kSha, "-1"),
        Manifest("1.6.0", "4.2.1", kSha, "1.5"),
        "{\"version\":160,\"min_sdk\":\"4.2.1\",\"sha256\":\"" + std::string(kSha) + "\",\"size\":1}",
        "{\"version\":\"1.6.0\",\"min_sdk\":\"4.2.1\",\"sha256\":\"" + std::string(kSha) + "\"}",
        "{\"version\":\"1.6.0\",\"version\":\"1.7.0\",\"min_sdk\":\"4.2.1\",\"sha256\":\"" + std::string(kSha) +
            "\",\"size\":1}",
        "{\"version\":\"1.6\\u0030.0\",\"min_sdk\":\"4.2.1\",\"sha256\":\"" + std::string(kSha) + "\",\"size\":1}",
    };

    for (const std::string& s_Json : s_Bad) {
        CAPTURE(s_Json);
        std::string s_Error;
        CHECK_FALSE(fr::ParseUpdateManifest(s_Json, &s_Error).has_value());
        CHECK_FALSE(s_Error.empty());
    }

    CHECK_FALSE(fr::ParseUpdateManifest(std::string(fr::kMaxManifestBytes + 1, ' ')).has_value());
}

TEST_CASE("update: ParseUpdateManifest refuses control characters in a string") {
    for (const std::string& s_Version : {std::string("1.6.0\n"), std::string("1.6.0\x01")}) {
        CAPTURE(s_Version);
        std::string s_Error;
        CHECK_FALSE(fr::ParseUpdateManifest(Manifest(s_Version), &s_Error).has_value());
        CHECK(s_Error == "unreadable string value");
    }

    CHECK(fr::ParseUpdateManifest(Manifest()).has_value());
}

TEST_CASE("update: DecideUpdate offers only a newer release the SDK can run") {
    const Version s_Current {1, 5, 0};

    CHECK(fr::DecideUpdate(s_Current, Release({1, 4, 0}), Version {4, 2, 1}) == fr::UpdateOffer::UpToDate);
    CHECK(fr::DecideUpdate(s_Current, Release({1, 5, 0}), Version {4, 2, 1}) == fr::UpdateOffer::UpToDate);
    CHECK(fr::DecideUpdate(s_Current, Release({1, 6, 0}), Version {4, 2, 1}) == fr::UpdateOffer::Available);
    CHECK(fr::DecideUpdate(s_Current, Release({1, 6, 0}, {4, 3, 0}), Version {4, 2, 1}) == fr::UpdateOffer::NeedsSdk);
    CHECK(fr::DecideUpdate(s_Current, Release({1, 6, 0}, {4, 3, 0}), Version {4, 3, 0}) == fr::UpdateOffer::Available);
    // An SDK version that couldn't be read isn't held against the release.
    CHECK(fr::DecideUpdate(s_Current, Release({1, 6, 0}, {4, 3, 0}), std::nullopt) == fr::UpdateOffer::Available);
    // An older release that needs a newer SDK is still just older.
    CHECK(fr::DecideUpdate(s_Current, Release({1, 4, 0}, {9, 0, 0}), Version {4, 2, 1}) == fr::UpdateOffer::UpToDate);
}

TEST_CASE("update: each channel checks its own release's manifest") {
    const std::string s_Stable = fr::ManifestPath(fr::UpdateChannel::Stable, "manifest.json");
    const std::string s_Beta = fr::ManifestPath(fr::UpdateChannel::Beta, "manifest.json");

    CHECK(s_Stable != s_Beta);
    CHECK(s_Stable.ends_with("/manifest.json"));
    CHECK(s_Beta.ends_with("/manifest.json"));
}

TEST_CASE("update: ManifestPath names the edition's manifest") {
    const std::string_view s_Randomizer = fr::EditionOf(fr::Edition::Randomizer).manifestName;
    const std::string_view s_Essentials = fr::EditionOf(fr::Edition::Essentials).manifestName;

    // Every released Randomizer fetches these paths: the Randomizer's must never move.
    CHECK(fr::ManifestPath(fr::UpdateChannel::Stable, s_Randomizer) == "/latest/download/manifest.json");
    CHECK(fr::ManifestPath(fr::UpdateChannel::Beta, s_Randomizer) == "/download/beta-channel/manifest.json");

    CHECK(fr::ManifestPath(fr::UpdateChannel::Stable, s_Essentials) == "/latest/download/essentials-manifest.json");
    CHECK(fr::ManifestPath(fr::UpdateChannel::Beta, s_Essentials) == "/download/beta-channel/essentials-manifest.json");
}

TEST_CASE("update: ParseUpdateChannel reads update_channel's value") {
    CHECK(fr::ParseUpdateChannel("stable") == fr::UpdateChannel::Stable);
    CHECK(fr::ParseUpdateChannel(" Beta\t") == fr::UpdateChannel::Beta);
    CHECK(fr::ParseUpdateChannel("STABLE\r\n") == fr::UpdateChannel::Stable);
    CHECK_FALSE(fr::ParseUpdateChannel("").has_value());
    CHECK_FALSE(fr::ParseUpdateChannel("nightly").has_value());
    CHECK_FALSE(fr::ParseUpdateChannel("beta channel").has_value());
}

TEST_CASE("update: UpdateChannelName round-trips through ParseUpdateChannel") {
    for (const fr::UpdateChannel s_Channel : {fr::UpdateChannel::Stable, fr::UpdateChannel::Beta})
        CHECK(fr::ParseUpdateChannel(fr::UpdateChannelName(s_Channel)) == s_Channel);

    CHECK(fr::UpdateChannelName(fr::UpdateChannel::Stable) != fr::UpdateChannelName(fr::UpdateChannel::Beta));
}

TEST_CASE("update: HexDigest writes lower-case hex") {
    const std::array<uint8_t, 4> s_Digest {0x00, 0x0f, 0xa5, 0xff};
    CHECK(fr::HexDigest(s_Digest) == "000fa5ff");
}

TEST_CASE("update: PreviousVersion") {
    const Version s_Current {1, 6, 0};

    CHECK(fr::PreviousVersion(std::string_view("1.5.0"), true, s_Current) == Version {1, 5, 0});
    CHECK(fr::PreviousVersion(std::string_view("1.6.0"), true, s_Current) == s_Current);
    // A new install has nothing to announce; an install from before the updater does.
    CHECK(fr::PreviousVersion(std::nullopt, false, s_Current) == s_Current);
    CHECK(fr::PreviousVersion(std::nullopt, true, s_Current) == Version {});
    // An unreadable value announces nothing.
    CHECK(fr::PreviousVersion(std::string_view("junk"), true, s_Current) == s_Current);
}

TEST_CASE("update: PickUpdateNotice waits while checking or downloading") {
    for (const bool s_Auto : {false, true}) {
        for (const bool s_Just : {false, true}) {
            CHECK_FALSE(fr::PickUpdateNotice(UpdateStatus::Checking, s_Auto, s_Just).has_value());
            CHECK_FALSE(fr::PickUpdateNotice(UpdateStatus::Downloading, s_Auto, s_Just).has_value());
        }
    }
}

TEST_CASE("update: PickUpdateNotice") {
    CHECK(fr::PickUpdateNotice(UpdateStatus::Available, false, false) == UpdateNotice::Available);
    CHECK(fr::PickUpdateNotice(UpdateStatus::Available, false, true) == UpdateNotice::Available);
    CHECK(fr::PickUpdateNotice(UpdateStatus::Available, true, false) == UpdateNotice::Available);
    CHECK(fr::PickUpdateNotice(UpdateStatus::Installed, true, false) == UpdateNotice::Installed);
    CHECK(fr::PickUpdateNotice(UpdateStatus::Installed, false, true) == UpdateNotice::Installed);

    // A newer SDK is needed, or auto-update couldn't install: the mod's window says why. Without auto-update,
    // an install that failed is still just an update that's available.
    CHECK(fr::PickUpdateNotice(UpdateStatus::NeedsSdk, true, false) == UpdateNotice::Attention);
    CHECK(fr::PickUpdateNotice(UpdateStatus::NeedsSdk, false, false) == UpdateNotice::Attention);
    CHECK(fr::PickUpdateNotice(UpdateStatus::InstallFailed, true, false) == UpdateNotice::Attention);
    CHECK(fr::PickUpdateNotice(UpdateStatus::InstallFailed, false, false) == UpdateNotice::Available);

    for (const UpdateStatus s_Status : {UpdateStatus::Off, UpdateStatus::CheckFailed, UpdateStatus::UpToDate}) {
        CAPTURE(static_cast<int>(s_Status));
        CHECK(fr::PickUpdateNotice(s_Status, false, true) == UpdateNotice::Updated);
        CHECK(fr::PickUpdateNotice(s_Status, true, true) == UpdateNotice::Updated);
        CHECK(fr::PickUpdateNotice(s_Status, false, false) == UpdateNotice::None);
    }
}

TEST_CASE("update: PickUpdateSection") {
    CHECK(fr::PickUpdateSection(UpdateStatus::Available, true) == UpdateSection::Available);
    CHECK(fr::PickUpdateSection(UpdateStatus::NeedsSdk, false) == UpdateSection::NeedsSdk);
    CHECK(fr::PickUpdateSection(UpdateStatus::Downloading, false) == UpdateSection::Downloading);
    CHECK(fr::PickUpdateSection(UpdateStatus::Installed, true) == UpdateSection::Installed);
    CHECK(fr::PickUpdateSection(UpdateStatus::InstallFailed, false) == UpdateSection::Failed);
    // An old release without a manifest (a 404) fails the check: nothing is shown.
    CHECK(fr::PickUpdateSection(UpdateStatus::CheckFailed, false) == UpdateSection::Hidden);

    for (const UpdateStatus s_Status :
         {UpdateStatus::Off, UpdateStatus::Checking, UpdateStatus::CheckFailed, UpdateStatus::UpToDate}) {
        CAPTURE(static_cast<int>(s_Status));
        CHECK(fr::PickUpdateSection(s_Status, true) == UpdateSection::JustUpdated);
        CHECK(fr::PickUpdateSection(s_Status, false) == UpdateSection::Hidden);
    }
}

TEST_CASE("update: InstallUpdate swaps the DLL and keeps the old one as .old") {
    TempDir s_Dir("fr-update-test-install-swaps");
    const auto s_Dll = s_Dir.path / "FreelancerRandomizer.dll";
    WriteFile(s_Dll, "old build");
    // A .old from an earlier update is replaced.
    WriteFile(fr::UpdateOldPath(s_Dll), "older build");

    const fr::InstallResult s_Result = fr::InstallUpdate(s_Dll, Bytes("new build"));

    CHECK(s_Result.ok);
    CHECK(s_Result.error.empty());
    CHECK(ReadFile(s_Dll) == "new build");
    CHECK(ReadFile(fr::UpdateOldPath(s_Dll)) == "old build");
    CHECK_FALSE(std::filesystem::exists(fr::UpdateNewPath(s_Dll)));
    CHECK(fr::UpdateOldPath(s_Dll).filename() == "FreelancerRandomizer.dll.old");
    CHECK(fr::UpdateNewPath(s_Dll).filename() == "FreelancerRandomizer.dll.new");
}

TEST_CASE("update: InstallUpdate changes nothing when the DLL isn't there") {
    TempDir s_Dir("fr-update-test-install-no-dll");
    const auto s_Dll = s_Dir.path / "FreelancerRandomizer.dll";

    const fr::InstallResult s_Result = fr::InstallUpdate(s_Dll, Bytes("new build"));

    CHECK_FALSE(s_Result.ok);
    CHECK_FALSE(s_Result.error.empty());
    CHECK_FALSE(s_Result.dllMissing);
    CHECK_FALSE(std::filesystem::exists(s_Dll));
    CHECK_FALSE(std::filesystem::exists(fr::UpdateNewPath(s_Dll)));
}

TEST_CASE("update: InstallUpdate changes nothing when the .old file can't be replaced") {
    TempDir s_Dir("fr-update-test-install-old-locked");
    const auto s_Dll = s_Dir.path / "FreelancerRandomizer.dll";
    WriteFile(s_Dll, "old build");
    // A non-empty directory in the .old file's place can't be removed as a file.
    std::filesystem::create_directories(fr::UpdateOldPath(s_Dll) / "inside");

    const fr::InstallResult s_Result = fr::InstallUpdate(s_Dll, Bytes("new build"));

    CHECK_FALSE(s_Result.ok);
    CHECK_FALSE(s_Result.dllMissing);
    CHECK(ReadFile(s_Dll) == "old build");
    CHECK_FALSE(std::filesystem::exists(fr::UpdateNewPath(s_Dll)));
}

TEST_CASE("update: RetireDll renames the DLL to .old, replacing an older .old") {
    TempDir s_Dir("fr-update-test-retire-renames");
    const auto s_Dll = s_Dir.path / "FreelancerEssentials.dll";
    WriteFile(s_Dll, "essentials build");
    WriteFile(fr::UpdateOldPath(s_Dll), "older build");

    const fr::InstallResult s_Result = fr::RetireDll(s_Dll);

    CHECK(s_Result.ok);
    CHECK(s_Result.error.empty());
    CHECK_FALSE(std::filesystem::exists(s_Dll));
    CHECK(ReadFile(s_Dir.path / "FreelancerEssentials.dll.old") == "essentials build");
    CHECK_FALSE(std::filesystem::exists(fr::UpdateNewPath(s_Dll)));
}

TEST_CASE("update: RetireDll renames the DLL when no .old is there") {
    TempDir s_Dir("fr-update-test-retire-no-old");
    const auto s_Dll = s_Dir.path / "FreelancerEssentials.dll";
    WriteFile(s_Dll, "essentials build");

    const fr::InstallResult s_Result = fr::RetireDll(s_Dll);

    CHECK(s_Result.ok);
    CHECK_FALSE(std::filesystem::exists(s_Dll));
    CHECK(ReadFile(fr::UpdateOldPath(s_Dll)) == "essentials build");
}

TEST_CASE("update: RetireDll fails and changes nothing when it can't rename") {
    SUBCASE("the DLL is missing") {
        TempDir s_Dir("fr-update-test-retire-missing");
        const auto s_Dll = s_Dir.path / "FreelancerEssentials.dll";
        WriteFile(fr::UpdateOldPath(s_Dll), "older build");

        const fr::InstallResult s_Result = fr::RetireDll(s_Dll);

        CHECK_FALSE(s_Result.ok);
        CHECK(s_Result.error == "couldn't find FreelancerEssentials.dll");
        CHECK_FALSE(s_Result.dllMissing);
        CHECK_FALSE(std::filesystem::exists(s_Dll));
        CHECK(ReadFile(fr::UpdateOldPath(s_Dll)) == "older build");
    }

    SUBCASE("the .old can't be replaced") {
        TempDir s_Dir("fr-update-test-retire-old-locked");
        const auto s_Dll = s_Dir.path / "FreelancerEssentials.dll";
        WriteFile(s_Dll, "essentials build");
        // A non-empty directory in the .old file's place can't be replaced by a file.
        std::filesystem::create_directories(fr::UpdateOldPath(s_Dll) / "inside");
        WriteFile(fr::UpdateOldPath(s_Dll) / "inside" / "kept.txt", "kept");

        const fr::InstallResult s_Result = fr::RetireDll(s_Dll);

        CHECK_FALSE(s_Result.ok);
        CHECK(s_Result.error.find("FreelancerEssentials.dll") != std::string::npos);
        CHECK(ReadFile(s_Dll) == "essentials build");
        CHECK(ReadFile(fr::UpdateOldPath(s_Dll) / "inside" / "kept.txt") == "kept");
    }
}

TEST_CASE("update: RetireDll reports an error checking the DLL, not a missing DLL") {
    TempDir s_Dir("fr-update-test-retire-check-error");
    // A name longer than any file system takes: looking it up fails with an error other than "not found".
    const auto s_Dll = s_Dir.path / (std::string(300, 'x') + ".dll");

    const fr::InstallResult s_Result = fr::RetireDll(s_Dll);

    CHECK_FALSE(s_Result.ok);
    CHECK(s_Result.error.starts_with("couldn't check "));
    CHECK(s_Result.error.find(std::make_error_code(std::errc::filename_too_long).message()) != std::string::npos);
}

TEST_CASE("update: RemoveUpdateLeftovers deletes the .old and .new files only") {
    TempDir s_Dir("fr-update-test-remove-leftovers");
    const auto s_Dll = s_Dir.path / "FreelancerRandomizer.dll";
    WriteFile(s_Dll, "build");
    WriteFile(fr::UpdateOldPath(s_Dll), "old");
    WriteFile(fr::UpdateNewPath(s_Dll), "new");

    CHECK(fr::RemoveUpdateLeftovers(s_Dll) == 2);
    CHECK(std::filesystem::exists(s_Dll));
    CHECK_FALSE(std::filesystem::exists(fr::UpdateOldPath(s_Dll)));
    CHECK_FALSE(std::filesystem::exists(fr::UpdateNewPath(s_Dll)));
    CHECK(fr::RemoveUpdateLeftovers(s_Dll) == 0);
}

TEST_CASE("update: OnDiskName keeps the file's own spelling") {
    TempDir s_Dir("fr-update-test-on-disk-name");
    const auto s_Dll = s_Dir.path / "FreelancerRandomizer.dll";
    WriteFile(s_Dll, "build");

    CHECK(fr::OnDiskName(s_Dir.path / "freelancerrandomizer.dll") == s_Dll);
    CHECK(fr::OnDiskName(s_Dll) == s_Dll);
    CHECK(fr::OnDiskName(s_Dir.path / "Missing.dll") == s_Dir.path / "Missing.dll");
    CHECK(fr::OnDiskName(s_Dir.path / "missing" / "freelancerrandomizer.dll") ==
          s_Dir.path / "missing" / "freelancerrandomizer.dll");

    // A case-sensitive folder holding two spellings: the one given.
    WriteFile(s_Dir.path / "freelancerrandomizer.dll", "other build");
    CHECK(fr::OnDiskName(s_Dir.path / "freelancerrandomizer.dll") == s_Dir.path / "freelancerrandomizer.dll");
    CHECK(fr::OnDiskName(s_Dir.path / "FREELANCERRANDOMIZER.dll") == s_Dir.path / "FREELANCERRANDOMIZER.dll");
}
