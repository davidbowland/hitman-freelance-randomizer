#include "doctest.h"

#include "support/FullVariantTestUtil.h"

#include "Guid.h"
#include "FullVariant.h"
#include "Variants.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr std::string_view kOwnFile = "chunk26patch290.rpkg";

// A resource container with these newest copies (and an optional fault).
struct FakeContainer {
    std::map<uint64_t, fr::ResourceSeen> seen;
    uint64_t faultOn = 0;

    void Add(uint64_t p_Rid, uint32_t p_Size, std::string p_Package) {
        seen[p_Rid] = {0, true, p_Size, "../runtime//" + p_Package};
    }

    fr::ResourceLookup Lookup() const {
        return [this](uint64_t p_Rid) {
            if (p_Rid == faultOn)
                return fr::ResourceSeen {0xC0000005u, false, 0, {}};

            const auto s_It = seen.find(p_Rid);
            return s_It != seen.end() ? s_It->second : fr::ResourceSeen {};
        };
    }
};

constexpr std::array<fr::VariantFingerprint, 2> kPrints = {{
    {0x006026A87FB981F5ull, 3437671, "chunk26patch4.rpkg", "mission_mamba.brick"},
    {0x00FD4FC867F311FEull, 328, "chunk26.rpkg", "_scene_mamba.entity"},
}};

FakeContainer AsBuilt() {
    FakeContainer s_Container;
    s_Container.Add(0x006026A87FB981F5ull, 3437671, "chunk26patch4.rpkg");
    s_Container.Add(0x00FD4FC867F311FEull, 328, "chunk26.rpkg");
    return s_Container;
}

fr::FullGate OpenGate() {
    fr::FullGate s_Gate;
    s_Gate.builtIn = true;
    s_Gate.buildable = true;
    s_Gate.installed = true;
    s_Gate.partitionSeen = true;
    s_Gate.raisedTo = 290;
    s_Gate.target = 290;
    s_Gate.freelancerLayer = true;
    return s_Gate;
}

} // namespace

TEST_CASE("full variants: package names") {
    CHECK(fr::PackageFileName("../runtime//chunk26patch4.rpkg") == "chunk26patch4.rpkg");
    CHECK(fr::PackageFileName("S:\\HITMAN 3\\Runtime\\chunk26.rpkg") == "chunk26.rpkg");
    CHECK(fr::PackageFileName("chunk0.rpkg") == "chunk0.rpkg");
    CHECK(fr::PackagePatchNumber("../runtime//chunk26patch4.rpkg") == 4);
    CHECK(fr::PackagePatchNumber("../runtime//CHUNK26PATCH300.RPKG") == 300);
    CHECK(fr::PackagePatchNumber("../runtime//chunk26.rpkg") == 0);
    CHECK(fr::PackagePatchNumber("../runtime//chunk0patch290.rpkg") == 290);
    CHECK_FALSE(fr::PackagePatchNumber("../runtime//dlc0.rpkg"));
    CHECK_FALSE(fr::PackagePatchNumber("../runtime//chunk26patch.rpkg"));
    CHECK_FALSE(fr::PackagePatchNumber("../runtime//chunkpatch4.rpkg"));
    CHECK_FALSE(fr::PackagePatchNumber("../runtime//chunk26patch4.rpkg.bak"));
    CHECK_FALSE(fr::PackagePatchNumber(""));
}

TEST_CASE("full variants: the gate, in order") {
    CHECK(fr::CheckFullGate(fr::LandslideFull(), OpenGate()).block == fr::FullBlock::None);
    CHECK(fr::CheckFullGate(fr::LandslideFull(), OpenGate()).why.empty());

    // No recipe comes first, then Full map variants off, then a recipe the game's files can't build.
    fr::FullGate s_Gate = OpenGate();
    s_Gate.builtIn = false;
    s_Gate.switchedOff = true;
    s_Gate.buildable = false;
    s_Gate.installed = false;
    s_Gate.turnedOff = true;
    const fr::FullVerdict s_NoRecipe = fr::CheckFullGate(fr::LandslideFull(), s_Gate);
    CHECK(s_NoRecipe.block == fr::FullBlock::NotBuiltIn);
    CHECK(s_NoRecipe.why.find("recipe") != std::string::npos);

    s_Gate.builtIn = true;
    const fr::FullVerdict s_Switched = fr::CheckFullGate(fr::LandslideFull(), s_Gate);
    CHECK(s_Switched.block == fr::FullBlock::SwitchedOff);
    CHECK(s_Switched.why.find("full_map_variants") != std::string::npos);

    s_Gate.switchedOff = false;
    const fr::FullVerdict s_Unbuildable = fr::CheckFullGate(fr::LandslideFull(), s_Gate);
    CHECK(s_Unbuildable.block == fr::FullBlock::NotBuildable);
    CHECK(s_Unbuildable.why.find("game files") != std::string::npos);

    // The crash sentinel's turned-off is its own block, never Full map variants off.
    s_Gate.buildable = true;
    CHECK(fr::CheckFullGate(fr::LandslideFull(), s_Gate).block == fr::FullBlock::TurnedOff);

    s_Gate = OpenGate();
    s_Gate.turnedOff = true;
    s_Gate.installed = false;
    const fr::FullVerdict s_Off = fr::CheckFullGate(fr::LandslideFull(), s_Gate);
    CHECK(s_Off.block == fr::FullBlock::TurnedOff);
    CHECK(s_Off.why.find("did not finish") != std::string::npos);

    s_Gate = OpenGate();
    s_Gate.installed = false;
    CHECK(fr::CheckFullGate(fr::LandslideFull(), s_Gate).block == fr::FullBlock::NotInstalled);

    s_Gate = OpenGate();
    s_Gate.partitionSeen = false;
    const fr::FullVerdict s_Unseen = fr::CheckFullGate(fr::LandslideFull(), s_Gate);
    CHECK(s_Unseen.block == fr::FullBlock::NotRaised);
    CHECK(s_Unseen.why.find("never saw") != std::string::npos);

    s_Gate = OpenGate();
    s_Gate.raisedTo = 4;
    const fr::FullVerdict s_Low = fr::CheckFullGate(fr::LandslideFull(), s_Gate);
    CHECK(s_Low.block == fr::FullBlock::NotRaised);
    CHECK(s_Low.why.find("patch level 4") != std::string::npos);

    // MaxPatchLevel raises the partition itself (after our hook, or before it).
    s_Gate.maxPatchLevel = true;
    CHECK(fr::CheckFullGate(fr::LandslideFull(), s_Gate).block == fr::FullBlock::None);
    s_Gate.partitionSeen = false;
    CHECK(fr::CheckFullGate(fr::LandslideFull(), s_Gate).block == fr::FullBlock::None);

    s_Gate = OpenGate();
    s_Gate.raisedTo = 10000; // a higher level mounts the package too
    CHECK(fr::CheckFullGate(fr::LandslideFull(), s_Gate).block == fr::FullBlock::None);

    // Without the Freelancer layer (the test package) only a forced Landslide swaps.
    s_Gate = OpenGate();
    s_Gate.freelancerLayer = false;
    CHECK(fr::CheckFullGate(fr::LandslideFull(), s_Gate).block == fr::FullBlock::TestOnly);
    s_Gate.forced = true;
    CHECK(fr::CheckFullGate(fr::LandslideFull(), s_Gate).block == fr::FullBlock::None);
}

TEST_CASE("full variants: why a full variant can't be picked, in order") {
    const fr::FullAvailabilityInputs s_Open {true, false, true, false, true};
    CHECK(fr::JudgeFullAvailability(s_Open) == fr::FullAvailability::Available);

    // Full map variants off comes first, then no recipe or a game file that changed, then not installed.
    CHECK(fr::JudgeFullAvailability({false, true, false, false, false}) == fr::FullAvailability::SwitchedOff);
    CHECK(fr::JudgeFullAvailability({false, false, true, false, false}) == fr::FullAvailability::NotBuildable);
    CHECK(fr::JudgeFullAvailability({true, false, false, false, false}) == fr::FullAvailability::NotBuildable);
    CHECK(fr::JudgeFullAvailability({true, false, true, false, false}) == fr::FullAvailability::NotInstalled);

    // A game file that could not be read is no game version problem.
    CHECK(fr::JudgeFullAvailability({true, false, false, true, true}) == fr::FullAvailability::NotInstalled);
    CHECK(fr::JudgeFullAvailability({true, false, false, true, false}) == fr::FullAvailability::NotInstalled);
    CHECK(fr::JudgeFullAvailability({false, false, false, true, false}) == fr::FullAvailability::NotBuildable);
}

TEST_CASE("full variants: an option's availability is its first unavailable full version's") {
    const fr::FullAvailabilityOf s_All = [](const fr::FullVariant&) { return fr::FullAvailability::Available; };
    CHECK(fr::FullOptionAvailability("landslide", s_All) == fr::FullAvailability::Available);

    const fr::FullAvailabilityOf s_Mixed = [](const fr::FullVariant& p_Full) {
        if (p_Full.key == "icon")
            return fr::FullAvailability::NotBuildable;
        return p_Full.partition == 26 ? fr::FullAvailability::NotInstalled : fr::FullAvailability::Available;
    };
    CHECK(fr::FullOptionAvailability("landslide", s_Mixed) == fr::FullAvailability::NotInstalled);
    CHECK(fr::FullOptionAvailability(fr::FullVariantOfKey("icon")->option, s_Mixed) ==
          fr::FullAvailability::NotBuildable);
    CHECK(fr::FullOptionAvailability("no_such_option", s_Mixed) == fr::FullAvailability::Available);
    CHECK(fr::FullOptionAvailability("", s_Mixed) == fr::FullAvailability::Available);
}

TEST_CASE("full variants: the contract's brick list") {
    const std::vector<std::string> s_Vanilla = {"assembly:/_pro/scenes/missions/coastaltown/mission_mild_bingo.brick"};
    CHECK(fr::CheckFullContract(fr::LandslideFull(), s_Vanilla).verdict.block == fr::FullBlock::None);

    const std::vector<std::string> s_Case = {"assembly:/_PRO/Scenes/Missions/CoastalTown/Mission_Mild_Bingo.brick"};
    CHECK(fr::CheckFullContract(fr::LandslideFull(), s_Case).verdict.block == fr::FullBlock::None);

    const std::vector<std::string> s_Extra = {s_Vanilla[0], "assembly:/_pro/scenes/bricks/new.brick"};
    const fr::FullVerdict s_More = fr::CheckFullContract(fr::LandslideFull(), s_Extra).verdict;
    CHECK(s_More.block == fr::FullBlock::Contract);
    CHECK(s_More.why.find("new.brick") != std::string::npos);

    CHECK(fr::CheckFullContract(fr::LandslideFull(), std::vector<std::string> {}).verdict.block ==
          fr::FullBlock::Contract);
    const std::vector<std::string> s_Other = {"assembly:/_pro/scenes/missions/coastaltown/mission_hot_bingo.brick"};
    CHECK(fr::CheckFullContract(fr::LandslideFull(), s_Other).verdict.block == fr::FullBlock::Contract);
}

TEST_CASE("full variants: the package's own resources") {
    FakeContainer s_Container;
    const std::array<uint64_t, 2> s_Own = {0x00D1C948471CA87Full, 0x0011111111111111ull};
    s_Container.Add(s_Own[0], 1989, "chunk26patch290.rpkg");
    s_Container.Add(s_Own[1], 10, "CHUNK26PATCH290.RPKG");
    CHECK(fr::CheckOwnResources(s_Own, s_Container.Lookup(), kOwnFile).block == fr::FullBlock::None);

    // Another package of the same chunk holds a newer copy.
    s_Container.Add(s_Own[1], 10, "chunk26patch300.rpkg");
    const fr::FullVerdict s_Shadowed = fr::CheckOwnResources(s_Own, s_Container.Lookup(), kOwnFile);
    CHECK(s_Shadowed.block == fr::FullBlock::OwnResource);
    CHECK(s_Shadowed.why.find("chunk26patch300.rpkg") != std::string::npos);

    s_Container.seen.erase(s_Own[1]);
    const fr::FullVerdict s_Missing = fr::CheckOwnResources(s_Own, s_Container.Lookup(), kOwnFile);
    CHECK(s_Missing.block == fr::FullBlock::OwnResource);
    CHECK(s_Missing.why.find("0011111111111111") != std::string::npos);

    s_Container.faultOn = s_Own[0];
    CHECK(fr::CheckOwnResources(s_Own, s_Container.Lookup(), kOwnFile).block == fr::FullBlock::ReadFault);
}

TEST_CASE("full variants: dependencies") {
    FakeContainer s_Container = AsBuilt();
    const std::array<uint64_t, 2> s_Deps = {0x006026A87FB981F5ull, 0x00FD4FC867F311FEull};
    CHECK(fr::CheckDependencies(s_Deps, s_Container.Lookup()).block == fr::FullBlock::None);

    const std::array<uint64_t, 4> s_More = {0x006026A87FB981F5ull, 0x0000000000000001ull, 0x00FD4FC867F311FEull,
                                            0x0000000000000002ull};
    const fr::FullVerdict s_Missing = fr::CheckDependencies(s_More, s_Container.Lookup());
    CHECK(s_Missing.block == fr::FullBlock::Dependency);
    // Every missing hash is counted, and named.
    CHECK(s_Missing.why.find("2 of the 4") != std::string::npos);
    CHECK(s_Missing.why.find("0000000000000001") != std::string::npos);
    CHECK(s_Missing.why.find("0000000000000002") != std::string::npos);

    s_Container.faultOn = 0x00FD4FC867F311FEull;
    CHECK(fr::CheckDependencies(s_Deps, s_Container.Lookup()).block == fr::FullBlock::ReadFault);
}

TEST_CASE("full variants: the fingerprint decision table") {
    std::string s_Summary;

    SUBCASE("as built: passes, and the summary lists each") {
        const FakeContainer s_Container = AsBuilt();
        CHECK(fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile, &s_Summary).block == fr::FullBlock::None);
        CHECK(s_Summary == "mission_mamba.brick 3437671 chunk26patch4.rpkg, _scene_mamba.entity 328 chunk26.rpkg");
    }

    SUBCASE("a newer IOI patch with the same size: passes, the move is logged") {
        FakeContainer s_Container = AsBuilt();
        s_Container.Add(0x006026A87FB981F5ull, 3437671, "chunk26patch5.rpkg");
        CHECK(fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile, &s_Summary).block == fr::FullBlock::None);
        CHECK(s_Summary.find("mission_mamba.brick 3437671 chunk26patch5.rpkg (built against chunk26patch4.rpkg)") !=
              std::string::npos);
    }

    SUBCASE("a game update changed the size") {
        FakeContainer s_Container = AsBuilt();
        s_Container.Add(0x006026A87FB981F5ull, 3440012, "chunk26patch5.rpkg");
        const fr::FullVerdict s_Verdict = fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile);
        CHECK(s_Verdict.block == fr::FullBlock::GameChanged);
        CHECK(s_Verdict.why ==
              "a game update changed mission_mamba.brick (3437671 bytes in chunk26patch4.rpkg when this mod was "
              "made, now 3440012 in chunk26patch5.rpkg)");
    }

    SUBCASE("the same package, another size") {
        FakeContainer s_Container = AsBuilt();
        s_Container.Add(0x00FD4FC867F311FEull, 320, "chunk26.rpkg");
        CHECK(fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile).block == fr::FullBlock::GameChanged);
    }

    SUBCASE("removed") {
        FakeContainer s_Container = AsBuilt();
        s_Container.seen.erase(0x00FD4FC867F311FEull);
        const fr::FullVerdict s_Verdict = fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile);
        CHECK(s_Verdict.block == fr::FullBlock::GameChanged);
        CHECK(s_Verdict.why.find("_scene_mamba.entity") != std::string::npos);
        CHECK(s_Verdict.why.find("no longer") != std::string::npos);
    }

    SUBCASE("another mod's package replaces it, even at the same size") {
        FakeContainer s_Container = AsBuilt();
        s_Container.Add(0x00FD4FC867F311FEull, 328, "chunk26patch300.rpkg");
        const fr::FullVerdict s_Verdict = fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile);
        CHECK(s_Verdict.block == fr::FullBlock::OtherMod);
        CHECK(s_Verdict.why.find("chunk26patch300.rpkg") != std::string::npos);
        CHECK(s_Verdict.why.find("another mod") != std::string::npos);
    }

    SUBCASE("a mod's copy of another size names the mod") {
        FakeContainer s_Container = AsBuilt();
        s_Container.Add(0x00FD4FC867F311FEull, 320, "chunk26patch300.rpkg");
        CHECK(fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile).block == fr::FullBlock::OtherMod);
    }

    SUBCASE("a package name the rules do not know passes on its size") {
        FakeContainer s_Container = AsBuilt();
        s_Container.Add(0x00FD4FC867F311FEull, 328, "dlc5.rpkg");
        CHECK(fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile).block == fr::FullBlock::None);
    }

    SUBCASE("the mod's own package may hold one") {
        FakeContainer s_Container = AsBuilt();
        s_Container.Add(0x00FD4FC867F311FEull, 328, "chunk26patch290.rpkg");
        CHECK(fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile).block == fr::FullBlock::None);
    }

    SUBCASE("a read fault") {
        FakeContainer s_Container = AsBuilt();
        s_Container.faultOn = 0x006026A87FB981F5ull;
        CHECK(fr::CheckFingerprints(kPrints, s_Container.Lookup(), kOwnFile).block == fr::FullBlock::ReadFault);
    }
}

TEST_CASE("full variants: overlay text (no simple version: the normal map)") {
    const fr::FullVariant& s_Landslide = fr::LandslideFull();
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::None) == "Landslide");
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::GameChanged) ==
          "normal map (Landslide could not be loaded: the game changed since this mod was made)");
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::Dependency) ==
          fr::FullOverlay(s_Landslide, fr::FullBlock::GameChanged));
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::Contract) ==
          fr::FullOverlay(s_Landslide, fr::FullBlock::GameChanged));
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::TurnedOff) ==
          "normal map (Landslide is off after a load that did not finish; try it again in Settings)");
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::OtherMod) ==
          "normal map (Landslide could not be loaded: another mod changes Sapienza)");
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::NotRaised) == "normal map (Landslide could not be loaded)");
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::NotBuiltIn) ==
          "normal map (Landslide is not in this build of the mod)");
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::TestOnly) ==
          fr::FullOverlay(s_Landslide, fr::FullBlock::NotBuiltIn));
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::NotBuildable) ==
          "normal map (Landslide doesn't work with your version of the game yet)");
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::SwitchedOff) ==
          "normal map (full map variants are off in Settings)");
    CHECK(fr::FullOverlay(s_Landslide, fr::FullBlock::SwitchedOff) !=
          fr::FullOverlay(s_Landslide, fr::FullBlock::TurnedOff));

    // Every full variant, every block: its name when used, the normal map otherwise; never a simple version.
    for (const fr::FullVariant* s_Variant : fr::FullVariants()) {
        CAPTURE(s_Variant->key);
        CHECK(fr::FullOverlay(*s_Variant, fr::FullBlock::None) == s_Variant->display);

        for (const fr::FullBlock s_Block :
             {fr::FullBlock::NotBuiltIn, fr::FullBlock::NotBuildable, fr::FullBlock::TurnedOff,
              fr::FullBlock::NotInstalled, fr::FullBlock::NotRaised, fr::FullBlock::TestOnly, fr::FullBlock::Contract,
              fr::FullBlock::NotMounted, fr::FullBlock::ReadFault, fr::FullBlock::OwnResource,
              fr::FullBlock::Dependency, fr::FullBlock::GameChanged, fr::FullBlock::OtherMod}) {
            const std::string s_Text = fr::FullOverlay(*s_Variant, s_Block);
            CHECK(s_Text.starts_with("normal map (" + std::string(s_Variant->display)));
            CHECK(s_Text.find("simple") == std::string::npos);
            CHECK(s_Text.find("only") == std::string::npos);
        }
    }
}

TEST_CASE("full variants: the crash sentinel") {
    const std::vector<uint8_t> s_Package = {1, 2, 3, 4};
    const std::string s_Build = fr::PackageBuildId("0.1.0", s_Package);
    CHECK(s_Build.rfind("0.1.0+", 0) == 0);
    CHECK(s_Build.size() == 6 + 8);
    CHECK(s_Build == fr::PackageBuildId("0.1.0", s_Package)); // stable
    CHECK(s_Build != fr::PackageBuildId("0.1.1", s_Package));
    const std::vector<uint8_t> s_Other = {1, 2, 3, 5};
    CHECK(s_Build != fr::PackageBuildId("0.1.0", s_Other));

    const std::string s_Text = fr::SentinelText(s_Build, "2026-11-08 12:46:47", fr::kLandslideScene);
    CHECK(s_Text.find("build " + s_Build + "\n") != std::string::npos);
    CHECK(s_Text.find("written 2026-11-08 12:46:47\n") != std::string::npos);
    CHECK(fr::SentinelBuild(s_Text) == s_Build);
    CHECK(fr::SentinelBuild("written x\r\nbuild  abc \r\n") == "abc");
    CHECK(fr::SentinelBuild("").empty());
    CHECK(fr::SentinelBuild("builder x\n").empty());

    CHECK(fr::JudgeSentinel(nullptr, true, s_Build) == fr::SentinelAction::None);
    CHECK(fr::JudgeSentinel(&s_Text, true, s_Build) == fr::SentinelAction::TurnOff);
    CHECK(fr::JudgeSentinel(&s_Text, true, "0.2.0+00000000") == fr::SentinelAction::Discard);
    // Unreadable, empty or damaged: assume the worst.
    const std::string s_Empty;
    CHECK(fr::JudgeSentinel(&s_Empty, true, s_Build) == fr::SentinelAction::TurnOff);
    CHECK(fr::JudgeSentinel(&s_Empty, false, s_Build) == fr::SentinelAction::TurnOff);
}

TEST_CASE("full variants: the never-targets are well formed, a layer's starting with its base's") {
    for (const fr::FullVariant* s_Variant : fr::FullVariants()) {
        CAPTURE(s_Variant->key);
        const std::vector<std::string_view> s_Repos = fr::NeverTargetRepos(*s_Variant);
        CHECK(s_Repos.size() == s_Variant->neverTargets.size());
        std::set<std::string_view> s_Seen;

        for (const fr::NeverTarget& s_Target : s_Variant->neverTargets) {
            CAPTURE(s_Target.name);
            CHECK_FALSE(s_Target.name.empty());
            CHECK(s_Target.entityId != 0);
            CHECK(s_Seen.insert(s_Target.repo).second);
            const auto s_Guid = fr::ParseGuid(s_Target.repo);
            REQUIRE(s_Guid.has_value());
            CHECK_FALSE(s_Guid->IsEmpty());
        }

        if (!s_Variant->layerOf.empty()) {
            const std::vector<std::string_view> s_Base = fr::NeverTargetRepos(fr::test::Full(s_Variant->layerOf));
            REQUIRE(s_Repos.size() >= s_Base.size());
            CHECK(std::equal(s_Base.begin(), s_Base.end(), s_Repos.begin()));
        }
    }
}

// --- The full map variants ---

TEST_CASE("full variants: the registry") {
    REQUIRE(fr::FullVariants().size() >= 19); // the order below; VariantPackage keeps flags for up to 24
    const fr::FullVariant& s_Landslide = fr::LandslideFull();
    const fr::FullVariant& s_Author = fr::test::Full("author");
    const fr::FullVariant& s_Icon = fr::test::Full("icon");
    const fr::FullVariant& s_Marrakesh = fr::test::Full("marrakesh");
    // The packages' order: Sapienza's three (the Icon's resources last), then Marrakesh's.
    CHECK(fr::FullVariants()[0] == &s_Landslide);
    CHECK(fr::FullVariants()[1] == &s_Author);
    CHECK(fr::FullVariants()[2] == &s_Icon);
    CHECK(fr::FullVariants()[3] == &s_Marrakesh);
    CHECK(fr::FullVariants()[4] == &fr::test::Full("badboy"));      // after the others: their sentinel indexes stay
    CHECK(fr::FullVariants()[5] == &fr::test::Full("patientzero")); // likewise
    CHECK(fr::FullVariants()[6] == &fr::test::Full("entertainer")); // likewise
    CHECK(fr::FullVariants()[7] == &fr::test::Full("gluttony"));    // likewise
    // The spot fixes after them, likewise.
    CHECK(fr::FullVariants()[8] == &fr::test::Full("revolutionary"));
    CHECK(fr::FullVariants()[9] == &fr::test::Full("serpent"));
    CHECK(fr::FullVariants()[10] == &fr::test::Full("reflection"));
    CHECK(fr::FullVariants()[11] == &fr::test::Full("gardenshow"));
    CHECK(fr::FullVariants()[12] == &fr::test::Full("sloth"));
    CHECK(fr::FullVariants()[13] == &fr::test::Full("illusions"));
    CHECK(fr::FullVariants()[14] == &fr::test::Full("undying"));
    CHECK(fr::FullVariants()[15] == &fr::test::Full("undyingreturns"));
    CHECK(fr::FullVariants()[16] == &fr::test::Full("banker"));
    CHECK(fr::FullVariants()[17] == &fr::test::Full("bitterpill"));
    CHECK(fr::FullVariants()[18] == &fr::test::Full("mutiny")); // likewise

    // Sapienza's three share partition 26's package; the Marrakesh night has partition 25's.
    for (const fr::FullVariant* s_Sapienza : {&s_Landslide, &s_Author, &s_Icon}) {
        CHECK(fr::FullPackageFileName(s_Sapienza->partition, 290) == "chunk26patch290.rpkg");
    }

    CHECK(fr::FullPackageFileName(s_Marrakesh.partition, 290) == "chunk25patch290.rpkg");
    CHECK(fr::PackageLogName("coastaltown") == "coastaltown package");
    CHECK(fr::PackageLogName("marrakesh") == "marrakesh package");

    // Mild Sapienza only; the option by its name.
    CHECK(fr::FullVariantOf("landslide", "Sapienza mild") == &s_Landslide);
    CHECK(fr::FullVariantOf("tod_ebola_night", "Sapienza mild") == &s_Author);
    CHECK_FALSE(fr::FullVariantOf("landslide", "Sapienza hot"));
    CHECK_FALSE(fr::FullVariantOf("tod_ebola_night", "Sapienza hot"));
    CHECK(fr::FullVariantOf("lighting_copperhead", "Sapienza mild") == &s_Icon);
    CHECK_FALSE(fr::FullVariantOf("lighting_copperhead", "Sapienza hot"));
    CHECK_FALSE(fr::FullVariantOf("tod_summer_night_clear", "Sapienza mild"));
    CHECK_FALSE(fr::FullVariantOf("", "Sapienza mild"));
    // The full Marrakesh night is never picked: the removed option's name (or none) names nothing.
    CHECK_FALSE(fr::FullVariantOf("marrakesh_night", "Marrakesh mild"));
    CHECK_FALSE(fr::FullVariantOf("", "Marrakesh mild"));

    CHECK(fr::FullVariantOfKey("landslide") == &s_Landslide);
    CHECK(fr::FullVariantOfKey("author") == &s_Author);
    CHECK(fr::FullVariantOfKey("icon") == &s_Icon);
    CHECK(fr::FullVariantOfKey("marrakesh") == &s_Marrakesh);
    CHECK_FALSE(fr::FullVariantOfKey("Author"));
    CHECK_FALSE(fr::FullVariantOfKey(""));

    // By the scene it loads, any case.
    CHECK(fr::FullVariantOfScene("ASSEMBLY:/_PRO/Scenes/Missions/CoastalTown/scene_ebola.entity") == &s_Author);
    CHECK(fr::FullVariantOfScene(fr::kLandslideScene) == &s_Landslide);
    CHECK(fr::FullVariantOfScene("assembly:/_pro/scenes/missions/coastaltown/_SCENE_COPPERHEAD.entity") == &s_Icon);
    CHECK_FALSE(
        fr::FullVariantOfScene("assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity"));
    CHECK(fr::FullVariantOfScene("assembly:/_pro/scenes/missions/Marrakesh/_scene_python.entity") == &s_Marrakesh);
    CHECK_FALSE(fr::FullVariantOfScene("assembly:/_pro/scenes/missions/Marrakesh/scene_spider_mild_mancala.entity"));

    // Each its own crash sentinel; Landslide's keeps its file name.
    CHECK(fr::FullSentinelFileName(s_Landslide) == "freelancerrandomizer-landslide-loading.txt");
    CHECK(fr::FullSentinelFileName(s_Author) == "freelancerrandomizer-author-loading.txt");
    CHECK(fr::FullSentinelFileName(s_Icon) == "freelancerrandomizer-icon-loading.txt");
    CHECK(fr::FullSentinelFileName(s_Marrakesh) == "freelancerrandomizer-marrakesh-loading.txt");
}

TEST_CASE("full variants: one per option, on its mild map") {
    // Each full variant is the full version of one option, on its mild map (test_variants checks the hot map does
    // not offer the option at all: there is no simple version to play there). The full Marrakesh night has none:
    // it is only the full Entertainer's base.
    std::set<std::string_view> s_Options;

    for (const fr::FullVariant* s_Variant : fr::FullVariants()) {
        CAPTURE(s_Variant->key);

        if (s_Variant == &fr::test::Full("marrakesh")) {
            CHECK(s_Variant->option.empty());
            continue;
        }

        CHECK(fr::FindVariantOption(s_Variant->option) != nullptr);
        CHECK(s_Variant->map.ends_with(" mild"));
        CHECK(fr::FullVariantOf(s_Variant->option, s_Variant->map) == s_Variant);
        s_Options.insert(s_Variant->option);
    }

    CHECK(s_Options.size() == fr::FullVariants().size() - 1);
}

TEST_CASE("full variants: the Bad Boy, a layer on the Icon") {
    const fr::FullVariant& s_BadBoy = fr::test::Full("badboy");
    const fr::FullVariant& s_Icon = fr::test::Full("icon");
    // The full Icon's scene; a layer on it.
    CHECK(s_BadBoy.scene == s_Icon.scene);

    CHECK(fr::FullVariantOf("the_bad_boy", "Sapienza mild") == &s_BadBoy);
    CHECK_FALSE(fr::FullVariantOf("the_bad_boy", "Sapienza hot"));
    CHECK(fr::FullVariantOfKey("badboy") == &s_BadBoy);
    CHECK(fr::FullSentinelFileName(s_BadBoy) == "freelancerrandomizer-badboy-loading.txt");
    CHECK(fr::FullPackageFileName(s_BadBoy.partition, 290) == "chunk26patch290.rpkg");

    // The two share a scene: the scene alone names the Icon; the alias's key tells them apart.
    CHECK(fr::FullVariantOfScene(fr::kIconScene) == &s_Icon);
    CHECK(fr::FullVariantOfLoad("badboy", fr::kIconScene) == &s_BadBoy);
    CHECK(fr::FullVariantOfLoad("badboy", "assembly:/_pro/scenes/missions/CoastalTown/_Scene_Copperhead.entity") ==
          &s_BadBoy);
    CHECK(fr::FullVariantOfLoad("icon", fr::kIconScene) == &s_Icon);
    CHECK(fr::FullVariantOfLoad("", fr::kIconScene) == &s_Icon);
    CHECK(fr::FullVariantOfLoad("badboy", fr::kLandslideScene) == &fr::LandslideFull()); // a key of another scene
    CHECK(fr::FullVariantOfLoad("nope", fr::kMarrakeshScene) == &fr::test::Full("marrakesh"));
    CHECK_FALSE(fr::FullVariantOfLoad("badboy", "assembly:/_pro/scenes/missions/coastaltown/scene_x.entity"));

    CHECK(fr::FullTurnedOffNote(s_BadBoy) ==
          "The Bad Boy is off: a mission of The Bad Boy did not finish loading last time. Until you try again, "
          "Sapienza missions that pick The Bad Boy play the normal map.");
}

TEST_CASE("full variants: Gluttony appends to the contract's own scene") {
    const fr::FullVariant& s_Gluttony = fr::test::Full("gluttony");
    CHECK(fr::FullPackageFileName(s_Gluttony.partition, 290) == "chunk6patch290.rpkg");
    CHECK(fr::FullSentinelFileName(s_Gluttony) == "freelancerrandomizer-gluttony-loading.txt");
    // Gluttony and the spot fixes (after it in the list) append; the scene swaps before it, and The Mutiny's after
    // them (the last), do not.
    for (size_t i = 0; i < fr::FullVariants().size(); ++i)
        CHECK((fr::FullVariants()[i]->appends == (i >= 7 && i + 1 < fr::FullVariants().size())));

    // Mild Chongqing and its showdown both offer Gluttony: the full version is used on both.
    CHECK(fr::FullVariantOf("gluttony", "Chongqing mild") == &s_Gluttony);
    CHECK(fr::FullVariantOf("gluttony", "Chongqing hot") == &s_Gluttony);
    CHECK_FALSE(fr::FullVariantOf("gluttony", "Marrakesh mild"));
    CHECK_FALSE(fr::FullVariantOf("the_rage", "Chongqing mild"));
    CHECK_FALSE(fr::FullVariantOf("", "Chongqing hot"));
    CHECK(fr::FullVariantOfKey("gluttony") == &s_Gluttony);
    // It swaps in no scene: the contract's own scene is never taken for a full variant's.
    CHECK_FALSE(fr::FullVariantOfScene(fr::kChongqingMildScene));
    CHECK_FALSE(fr::FullVariantOfLoad("gluttony", fr::kChongqingMildScene));
    CHECK_FALSE(fr::FullVariantOfLoad("", "assembly:/_pro/scenes/missions/wet/scene_wet_hot_mahjong.entity"));

    CHECK(fr::CheckFullGate(s_Gluttony, OpenGate()).block == fr::FullBlock::None);
    fr::FullGate s_Gate = OpenGate();
    s_Gate.turnedOff = true;
    CHECK(fr::CheckFullGate(s_Gluttony, s_Gate).why.find("a Gluttony load did not finish") != std::string::npos);
    s_Gate = OpenGate();
    s_Gate.partitionSeen = false;
    CHECK(fr::CheckFullGate(s_Gluttony, s_Gate).why.find("Chongqing's partition 6") != std::string::npos);

    CHECK(fr::FullOverlay(s_Gluttony, fr::FullBlock::None) == "Gluttony");
    CHECK(fr::FullOverlay(s_Gluttony, fr::FullBlock::NotBuiltIn) ==
          "normal map (Gluttony is not in this build of the mod)");
    CHECK(fr::FullOverlay(s_Gluttony, fr::FullBlock::TurnedOff) ==
          "normal map (Gluttony is off after a load that did not finish; try it again in Settings)");
    CHECK(fr::FullTurnedOffNote(s_Gluttony) ==
          "Gluttony is off: a Gluttony mission did not finish loading last time. Until you try again, Chongqing "
          "missions that pick Gluttony play the normal map.");
}

TEST_CASE("full variants: the Bad Boy's gate and overlay") {
    const fr::FullVariant& s_BadBoy = fr::test::Full("badboy");
    CHECK(fr::CheckFullGate(s_BadBoy, OpenGate()).block == fr::FullBlock::None);

    fr::FullGate s_Gate = OpenGate();
    s_Gate.turnedOff = true;
    CHECK(fr::CheckFullGate(s_BadBoy, s_Gate).why.find("a load of The Bad Boy did not finish") != std::string::npos);
    s_Gate = OpenGate();
    s_Gate.freelancerLayer = false;
    CHECK(fr::CheckFullGate(s_BadBoy, s_Gate).why.find("variant_force = the_bad_boy") != std::string::npos);

    CHECK(fr::FullOverlay(s_BadBoy, fr::FullBlock::None) == "The Bad Boy");
    CHECK(fr::FullOverlay(s_BadBoy, fr::FullBlock::NotBuiltIn) ==
          "normal map (The Bad Boy is not in this build of the mod)");
    CHECK(fr::FullOverlay(s_BadBoy, fr::FullBlock::GameChanged) ==
          "normal map (The Bad Boy could not be loaded: the game changed since this mod was made)");
    CHECK(fr::FullOverlay(s_BadBoy, fr::FullBlock::TurnedOff) ==
          "normal map (The Bad Boy is off after a load that did not finish; try it again in Settings)");
}

TEST_CASE("full variants: the spot fixes append to the contract's own scene, as Gluttony") {
    for (const char* s_Key : {"revolutionary", "serpent", "reflection", "gardenshow", "sloth", "illusions", "undying",
                              "undyingreturns", "banker", "bitterpill"}) {
        CAPTURE(s_Key);
        const fr::FullVariant& v = fr::test::Full(s_Key);
        CHECK(fr::FullSentinelFileName(v) == "freelancerrandomizer-" + std::string(v.key) + "-loading.txt");
        // No scene swap: the contract's scene, bricks and crowd stay; no never-target of its own.
        CHECK(v.appends);
        CHECK(v.layerOf.empty());
        CHECK(v.droppable.empty());
        CHECK(v.sharesCrowd);
        CHECK(v.neverTargets.empty());
        CHECK(v.fullName == "the full " + std::string(v.display.starts_with("The ") ? v.display.substr(4) : v.display));
        // Used on its map (and the showdown, where the option is offered), never by scene.
        CHECK(fr::FullVariantOf(v.option, v.map) == &v);
        if (!v.alsoMap.empty())
            CHECK(fr::FullVariantOf(v.option, v.alsoMap) == &v);
        CHECK(fr::FullVariantOfKey(v.key) == &v);
        CHECK_FALSE(fr::FullVariantOfScene(v.scene));
        CHECK_FALSE(fr::FullVariantOfLoad(v.key, v.scene));
        CHECK(fr::CheckFullGate(v, OpenGate()).block == fr::FullBlock::None);
        fr::FullGate s_Gate = OpenGate();
        s_Gate.partitionSeen = false;
        CHECK(fr::CheckFullGate(v, s_Gate).why.find(std::string(v.location) + "'s partition " +
                                                    std::to_string(v.partition)) != std::string::npos);
        CHECK(fr::FullOverlay(v, fr::FullBlock::None) == v.display);
        CHECK(fr::FullTurnedOffNote(v).starts_with(std::string(v.display) + " is off: "));
    }

    // Garden Show and Sloth are mild Dartmoor's only; the others' showdowns offer them.
    CHECK_FALSE(fr::FullVariantOf("garden_show", "Dartmoor hot"));
    CHECK_FALSE(fr::FullVariantOf("sloth", "Dartmoor hot"));
    CHECK_FALSE(fr::FullVariantOf("the_banker", "Miami mild"));
    // The options left plain on these maps have no full version.
    CHECK_FALSE(fr::FullVariantOf("holiday_hoarders", "Paris mild"));
    CHECK_FALSE(fr::FullVariantOf("a_silver_tongue", "Miami mild"));
    CHECK_FALSE(fr::FullVariantOf("snow_festival", "Hokkaido hot"));
    CHECK_FALSE(fr::FullVariantOf("serial_killer", "Whittleton Creek mild"));
    CHECK_FALSE(fr::FullVariantOf("a_bitter_pill", "Paris mild"));
    CHECK(fr::FullTurnedOffNote(fr::test::Full("revolutionary")) ==
          "The Revolutionary is off: a mission of The Revolutionary did not finish loading last time. Until you try "
          "again, Santa Fortuna missions that pick The Revolutionary play the normal map.");
}

// Several full variants on one Freelancer scene (tools/variants/gen_package_inc.py scene_problem): a pick names
// exactly one by its option and map, a swapped load exactly one by its scene (a layer by its alias key), and the
// appending ones that share a contract scene are never taken for each other.
TEST_CASE("full variants: several on one scene, one per pick") {
    const auto s_Lower = [](std::string_view p_Text) {
        std::string s_Out(p_Text);
        for (char& c : s_Out)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s_Out;
    };
    std::set<std::string_view> s_Keys;
    std::map<std::string, const fr::FullVariant*> s_Swapped; // the scenes swaps load (lower case)
    std::map<std::string, std::vector<const fr::FullVariant*>> s_Appended;

    for (const fr::FullVariant* v : fr::FullVariants()) {
        CAPTURE(v->key);
        CHECK(s_Keys.insert(v->key).second);
        CHECK_FALSE((v->appends && !v->layerOf.empty()));
        if (v->appends)
            s_Appended[s_Lower(v->scene)].push_back(v);
        else if (v->layerOf.empty())
            CHECK(s_Swapped.emplace(s_Lower(v->scene), v).second); // a scene names one swap
        // A pick of its option on its map (or alsoMap) names it, and only it (the full Marrakesh night, a base
        // only, has none).
        CHECK(fr::FullVariantOf(v->option, v->map) == (v->option.empty() ? nullptr : v));
        if (!v->alsoMap.empty())
            CHECK(fr::FullVariantOf(v->option, v->alsoMap) == v);
        CHECK(fr::FullVariantOfKey(v->key) == v);
    }

    for (const fr::FullVariant* v : fr::FullVariants()) {
        CAPTURE(v->key);
        if (!v->layerOf.empty()) {
            // A layer shares its base's scene; the scene alone names the base, its key the layer.
            const fr::FullVariant* s_Base = fr::FullVariantOfKey(v->layerOf);
            REQUIRE(s_Base != nullptr);
            CHECK(s_Base->scene == v->scene);
            CHECK(fr::FullVariantOfScene(v->scene) == s_Base);
            CHECK(fr::FullVariantOfLoad(v->key, v->scene) == v);
        }
        else if (v->appends) {
            // No scene swap claims an appending variant's contract scene.
            CHECK_FALSE(s_Swapped.contains(s_Lower(v->scene)));
            CHECK_FALSE(fr::FullVariantOfScene(v->scene));
            CHECK_FALSE(fr::FullVariantOfLoad(v->key, v->scene));
        }
        else {
            CHECK(fr::FullVariantOfScene(v->scene) == v);
        }
    }

    // The shared contract scenes of today's spot fixes: each pick still names its own.
    CHECK(s_Appended[s_Lower(fr::kSantaFortunaMildScene)].size() == 2);
    CHECK(s_Appended[s_Lower(fr::kDartmoorMildScene)].size() == 2);
    CHECK(s_Appended[s_Lower(fr::kMiamiMildScene)].size() == 2);
    CHECK(fr::FullVariantOf("revolutionary", "Santa Fortuna mild") == &fr::test::Full("revolutionary"));
    CHECK(fr::FullVariantOf("embrace_of_the_serpent", "Santa Fortuna mild") == &fr::test::Full("serpent"));
    CHECK(fr::FullVariantOf("garden_show", "Dartmoor mild") == &fr::test::Full("gardenshow"));
    CHECK(fr::FullVariantOf("sloth", "Dartmoor mild") == &fr::test::Full("sloth"));
    CHECK(fr::FullVariantOf("the_undying", "Miami hot") == &fr::test::Full("undying"));
    CHECK(fr::FullVariantOf("the_undying_returns", "Miami hot") == &fr::test::Full("undyingreturns"));
    // Hokkaido: Patient Zero swaps in the outbreak's scene, The Reflection appends to the mild one.
    CHECK(fr::FullVariantOfScene(fr::kPatientZeroScene) == &fr::test::Full("patientzero"));
    CHECK_FALSE(fr::FullVariantOfScene(fr::kHokkaidoMildScene));
    CHECK(fr::FullVariantOf("reflection", "Hokkaido mild") == &fr::test::Full("reflection"));
    CHECK(fr::FullVariantOf("patient_zero", "Hokkaido mild") == &fr::test::Full("patientzero"));
    // Ambrose Island: The Mutiny swaps in its own scene; the contract's mild scene names none.
    CHECK(fr::FullVariantOfScene(fr::kMutinyScene) == &fr::test::Full("mutiny"));
    CHECK_FALSE(fr::FullVariantOfScene("assembly:/_pro/scenes/missions/rocky/scene_rocky_mild_poker.entity"));
    // Their sentinels are their own (by key, never by scene).
    CHECK(fr::FullSentinelFileName(fr::test::Full("revolutionary")) !=
          fr::FullSentinelFileName(fr::test::Full("serpent")));
}

TEST_CASE("full variants: the Settings note of a turned-off one") {
    CHECK(fr::FullTurnedOffNote(fr::LandslideFull()) ==
          "Landslide is off: a Landslide mission did not finish loading last time. Until you try again, "
          "Sapienza missions that pick Landslide play the normal map.");
    CHECK(fr::FullTurnedOffNote(fr::test::Full("author")) ==
          "The Author is off: a mission of The Author did not finish loading last time. Until you try again, "
          "Sapienza missions that pick The Author play the normal map.");
    CHECK(fr::FullTurnedOffNote(fr::test::Full("icon")) ==
          "The Icon is off: a mission of The Icon did not finish loading last time. Until you try again, "
          "Sapienza missions that pick The Icon play the normal map.");
    CHECK(fr::FullTurnedOffNote(fr::test::Full("marrakesh")) ==
          "Marrakesh at night is off: a Marrakesh night mission did not finish loading last time. Until you try "
          "again, Marrakesh missions that pick the night play the normal map.");

    // None of them offers a simple version.
    for (const fr::FullVariant* s_Variant : fr::FullVariants()) {
        CAPTURE(s_Variant->key);
        CHECK(fr::FullTurnedOffNote(*s_Variant).find("the normal map") != std::string_view::npos);
        CHECK(fr::FullTurnedOffNote(*s_Variant).find("simple") == std::string_view::npos);
        CHECK(fr::FullTurnedOffNote(*s_Variant).find("only") == std::string_view::npos);
    }
}

TEST_CASE("full variants: the Author's gate and overlay") {
    const fr::FullVariant& s_Author = fr::test::Full("author");
    CHECK(fr::CheckFullGate(s_Author, OpenGate()).block == fr::FullBlock::None);

    fr::FullGate s_Gate = OpenGate();
    s_Gate.turnedOff = true;
    const fr::FullVerdict s_TurnedOff = fr::CheckFullGate(s_Author, s_Gate);
    CHECK(s_TurnedOff.block == fr::FullBlock::TurnedOff);
    CHECK(s_TurnedOff.why.find("The Author") != std::string::npos);
    CHECK(s_TurnedOff.why.find("Landslide") == std::string::npos);

    s_Gate = OpenGate();
    s_Gate.freelancerLayer = false;
    const fr::FullVerdict s_Test = fr::CheckFullGate(s_Author, s_Gate);
    CHECK(s_Test.block == fr::FullBlock::TestOnly);
    CHECK(s_Test.why.find("variant_force = tod_ebola_night") != std::string::npos);

    // The package's checks name no variant: the same for both.
    s_Gate = OpenGate();
    s_Gate.installed = false;
    CHECK(fr::CheckFullGate(s_Author, s_Gate).block == fr::FullBlock::NotInstalled);

    // What plays instead is the normal map (no night on it).
    CHECK(fr::FullOverlay(s_Author, fr::FullBlock::None) == "The Author");
    CHECK(fr::FullOverlay(s_Author, fr::FullBlock::GameChanged) ==
          "normal map (The Author could not be loaded: the game changed since this mod was made)");
    CHECK(fr::FullOverlay(s_Author, fr::FullBlock::OtherMod) ==
          "normal map (The Author could not be loaded: another mod changes Sapienza)");
    CHECK(fr::FullOverlay(s_Author, fr::FullBlock::ReadFault) == "normal map (The Author could not be loaded)");
}

TEST_CASE("full variants: the Icon's gate and overlay") {
    const fr::FullVariant& s_Icon = fr::test::Full("icon");
    CHECK(fr::CheckFullGate(s_Icon, OpenGate()).block == fr::FullBlock::None);

    fr::FullGate s_Gate = OpenGate();
    s_Gate.turnedOff = true;
    const fr::FullVerdict s_TurnedOff = fr::CheckFullGate(s_Icon, s_Gate);
    CHECK(s_TurnedOff.block == fr::FullBlock::TurnedOff);
    CHECK(s_TurnedOff.why.find("a load of The Icon did not finish") != std::string::npos);

    s_Gate = OpenGate();
    s_Gate.freelancerLayer = false;
    CHECK(fr::CheckFullGate(s_Icon, s_Gate).why.find("variant_force = lighting_copperhead") != std::string::npos);

    // What plays instead is the normal map (no lighting-only Icon).
    CHECK(fr::FullOverlay(s_Icon, fr::FullBlock::None) == "The Icon");
    CHECK(fr::FullOverlay(s_Icon, fr::FullBlock::TurnedOff) ==
          "normal map (The Icon is off after a load that did not finish; try it again in Settings)");
    CHECK(fr::FullOverlay(s_Icon, fr::FullBlock::OtherMod) ==
          "normal map (The Icon could not be loaded: another mod changes Sapienza)");
}

TEST_CASE("full variants: the Marrakesh night's gate and overlay") {
    const fr::FullVariant& s_Marrakesh = fr::test::Full("marrakesh");
    CHECK(fr::CheckFullGate(s_Marrakesh, OpenGate()).block == fr::FullBlock::None);

    fr::FullGate s_Gate = OpenGate();
    s_Gate.turnedOff = true;
    CHECK(fr::CheckFullGate(s_Marrakesh, s_Gate).why.find("a Marrakesh night load did not finish") !=
          std::string::npos);

    // Its own partition in the reasons.
    s_Gate = OpenGate();
    s_Gate.partitionSeen = false;
    const fr::FullVerdict s_Unseen = fr::CheckFullGate(s_Marrakesh, s_Gate);
    CHECK(s_Unseen.block == fr::FullBlock::NotRaised);
    CHECK(s_Unseen.why.find("never saw Marrakesh's partition 25") != std::string::npos);
    s_Gate = OpenGate();
    s_Gate.raisedTo = 4;
    const fr::FullVerdict s_Low = fr::CheckFullGate(s_Marrakesh, s_Gate);
    CHECK(s_Low.why.find("Marrakesh's partition was created with patch level 4") != std::string::npos);
    CHECK(s_Low.why.find("\"marrakesh package: partition 25\"") != std::string::npos);
    // ... and Sapienza's as before.
    CHECK(fr::CheckFullGate(fr::test::Full("icon"), s_Gate).why.find("\"coastaltown package: partition 26\"") !=
          std::string::npos);

    CHECK(fr::FullOverlay(s_Marrakesh, fr::FullBlock::None) == "Marrakesh at night");
    CHECK(fr::FullOverlay(s_Marrakesh, fr::FullBlock::GameChanged) ==
          "normal map (Marrakesh at night could not be loaded: the game changed since this mod was made)");
    CHECK(fr::FullOverlay(s_Marrakesh, fr::FullBlock::OtherMod) ==
          "normal map (Marrakesh at night could not be loaded: another mod changes Marrakesh)");
    CHECK(fr::FullOverlay(s_Marrakesh, fr::FullBlock::NotRaised) ==
          "normal map (Marrakesh at night could not be loaded)");
}

TEST_CASE("full variants: the contract rule (the difficulty brick is left out)") {
    const fr::FullVariant& s_Marrakesh = fr::test::Full("marrakesh");
    const std::string s_Mission = "assembly:/_pro/scenes/missions/marrakesh/mission_mild_mancala.brick";
    const std::string s_Hard = "assembly:/_pro/scenes/missions/marrakesh/difficulty_pro1_marrakesh_spider.brick";
    const std::string s_Easy = "assembly:/_pro/scenes/missions/marrakesh/difficulty_easy_marrakesh_spider.brick";

    // Normal: the mission brick alone.
    fr::ContractVerdict s_Normal = fr::CheckFullContract(s_Marrakesh, std::vector<std::string> {s_Mission});
    CHECK(s_Normal.verdict.block == fr::FullBlock::None);
    CHECK(s_Normal.dropped.empty());

    // Hard (every Marrakesh log so far) and easy: accepted, the difficulty brick left out.
    fr::ContractVerdict s_HardOk = fr::CheckFullContract(s_Marrakesh, std::vector<std::string> {s_Mission, s_Hard});
    CHECK(s_HardOk.verdict.block == fr::FullBlock::None);
    CHECK(s_HardOk.dropped == std::vector<std::string> {s_Hard});
    CHECK(fr::DroppedBrickNote(s_HardOk.dropped[0]) ==
          "the contract's hard-difficulty brick (difficulty_pro1_marrakesh_spider) is left out: it belongs to the "
          "day level");
    const std::vector<std::string> s_EasyCase = {
        "assembly:/_PRO/Scenes/Missions/Marrakesh/Mission_Mild_Mancala.brick",
        "ASSEMBLY:/_pro/scenes/missions/marrakesh/DIFFICULTY_EASY_MARRAKESH_SPIDER.brick"};
    fr::ContractVerdict s_EasyOk = fr::CheckFullContract(s_Marrakesh, s_EasyCase);
    CHECK(s_EasyOk.verdict.block == fr::FullBlock::None);
    CHECK(s_EasyOk.dropped == std::vector<std::string> {s_EasyCase[1]});
    CHECK(fr::DroppedBrickNote(s_Easy).starts_with(
        "the contract's easy-difficulty brick (difficulty_easy_marrakesh_spider)"));

    // Refused: both difficulty bricks, no mission brick, it twice, another brick, nothing.
    for (const std::vector<std::string>& s_Bad :
         {std::vector<std::string> {s_Mission, s_Hard, s_Easy}, std::vector<std::string> {s_Hard},
          std::vector<std::string> {s_Mission, s_Mission},
          std::vector<std::string> {s_Mission, "assembly:/x/new.brick"}, std::vector<std::string> {}}) {
        const fr::ContractVerdict s_Verdict = fr::CheckFullContract(s_Marrakesh, s_Bad);
        CHECK(s_Verdict.verdict.block == fr::FullBlock::Contract);
        CHECK(s_Verdict.dropped.empty());
        CHECK(s_Verdict.verdict.why.find("with at most one of") != std::string::npos);
    }

    // Sapienza's variants drop its own difficulty brick, not Marrakesh's.
    const std::string s_Pro1 = "assembly:/_pro/scenes/missions/coastaltown/octopus_pro1.brick";
    const std::string s_SapEasy = "assembly:/_pro/scenes/missions/coastaltown/difficulty_easy_sapienza_octopus.brick";
    for (const fr::FullVariant* s_Sapienza :
         {&fr::LandslideFull(), &fr::test::Full("author"), &fr::test::Full("icon")}) {
        const fr::ContractVerdict s_Hard2 = fr::CheckFullContract(
            *s_Sapienza, std::vector<std::string> {std::string(fr::kSapienzaContractBrick), s_Pro1});
        CHECK(s_Hard2.verdict.block == fr::FullBlock::None);
        CHECK(s_Hard2.dropped == std::vector<std::string> {s_Pro1});
        CHECK(fr::CheckFullContract(*s_Sapienza,
                                    std::vector<std::string> {std::string(fr::kSapienzaContractBrick), s_SapEasy})
                  .verdict.block == fr::FullBlock::None);
        CHECK(fr::CheckFullContract(*s_Sapienza,
                                    std::vector<std::string> {std::string(fr::kSapienzaContractBrick), s_Hard})
                  .verdict.block == fr::FullBlock::Contract);
    }
    CHECK(fr::DroppedBrickNote(s_Pro1) ==
          "the contract's hard-difficulty brick (octopus_pro1) is left out: it belongs to the day level");
    CHECK(fr::CheckFullContract(fr::test::Full("icon"), std::vector<std::string> {s_Mission}).verdict.block ==
          fr::FullBlock::Contract);
}

// --- The full Patient Zero (Hokkaido's outbreak level, partition 22) ---

TEST_CASE("full variants: Patient Zero") {
    const fr::FullVariant& s_Zero = fr::test::Full("patientzero");
    CHECK(fr::FullPackageFileName(s_Zero.partition, 290) == "chunk22patch290.rpkg");
    CHECK(fr::PackageLogName("hokkaido") == "hokkaido package");
    CHECK(fr::FullSentinelFileName(s_Zero) == "freelancerrandomizer-patientzero-loading.txt");

    // Mild Hokkaido only, by the option's name; by key; by its scene, any case.
    CHECK(fr::FullVariantOf("patient_zero", "Hokkaido mild") == &s_Zero);
    CHECK_FALSE(fr::FullVariantOf("patient_zero", "Hokkaido hot"));
    CHECK_FALSE(fr::FullVariantOf("patient_zero", "Sapienza mild"));
    CHECK_FALSE(fr::FullVariantOf("snow_festival", "Hokkaido mild"));
    CHECK(fr::FullVariantOfKey("patientzero") == &s_Zero);
    CHECK(fr::FullVariantOfScene("assembly:/_PRO/Scenes/Missions/Hokkaido/_scene_flu.entity") == &s_Zero);
    CHECK(fr::FullVariantOfLoad("", fr::kPatientZeroScene) == &s_Zero);
    CHECK_FALSE(fr::FullVariantOfScene("assembly:/_PRO/Scenes/Missions/hokkaido/scene_snowcrane_mild_shogi.entity"));

    CHECK(fr::FullTurnedOffNote(s_Zero) ==
          "Patient Zero is off: a Patient Zero mission did not finish loading last time. Until you try again, "
          "Hokkaido missions that pick Patient Zero play the normal map.");
}

TEST_CASE("full variants: Patient Zero's gate and overlay") {
    const fr::FullVariant& s_Zero = fr::test::Full("patientzero");
    CHECK(fr::CheckFullGate(s_Zero, OpenGate()).block == fr::FullBlock::None);

    // A DLL with no recipe for it: the normal map plays, and the overlay says why.
    fr::FullGate s_Gate = OpenGate();
    s_Gate.builtIn = false;
    CHECK(fr::CheckFullGate(s_Zero, s_Gate).block == fr::FullBlock::NotBuiltIn);
    CHECK(fr::FullOverlay(s_Zero, fr::FullBlock::NotBuiltIn) ==
          "normal map (Patient Zero is not in this build of the mod)");

    s_Gate = OpenGate();
    s_Gate.turnedOff = true;
    CHECK(fr::CheckFullGate(s_Zero, s_Gate).why.find("a Patient Zero load did not finish") != std::string::npos);

    // Its own partition in the reasons.
    s_Gate = OpenGate();
    s_Gate.partitionSeen = false;
    CHECK(fr::CheckFullGate(s_Zero, s_Gate).why.find("never saw Hokkaido's partition 22") != std::string::npos);
    s_Gate = OpenGate();
    s_Gate.raisedTo = 4;
    const fr::FullVerdict s_Low = fr::CheckFullGate(s_Zero, s_Gate);
    CHECK(s_Low.why.find("Hokkaido's partition was created with patch level 4") != std::string::npos);
    CHECK(s_Low.why.find("\"hokkaido package: partition 22\"") != std::string::npos);

    s_Gate = OpenGate();
    s_Gate.freelancerLayer = false;
    CHECK(fr::CheckFullGate(s_Zero, s_Gate).why.find("variant_force = patient_zero") != std::string::npos);

    CHECK(fr::FullOverlay(s_Zero, fr::FullBlock::None) == "Patient Zero");
    CHECK(fr::FullOverlay(s_Zero, fr::FullBlock::OtherMod) ==
          "normal map (Patient Zero could not be loaded: another mod changes Hokkaido)");
}

TEST_CASE("full variants: Patient Zero's contract rule") {
    const fr::FullVariant& s_Zero = fr::test::Full("patientzero");
    const std::string s_Mission = "assembly:/_pro/scenes/missions/hokkaido/mission_mild_shogi.brick";
    const std::string s_Hard = "assembly:/_pro/scenes/missions/hokkaido/difficulty_pro1_hokkaido_snowcrane.brick";
    const std::string s_Easy = "assembly:/_pro/scenes/missions/hokkaido/difficulty_easy_hokkaido_snowcrane.brick";

    const fr::ContractVerdict s_Normal = fr::CheckFullContract(s_Zero, std::vector<std::string> {s_Mission});
    CHECK(s_Normal.verdict.block == fr::FullBlock::None);
    CHECK(s_Normal.dropped.empty());

    // The logs' case (scene_snowcrane_mild_shogi names the mission brick in any case).
    const std::vector<std::string> s_HardCase = {"assembly:/_PRO/Scenes/Missions/hokkaido/mission_mild_shogi.brick",
                                                 s_Hard};
    const fr::ContractVerdict s_HardOk = fr::CheckFullContract(s_Zero, s_HardCase);
    CHECK(s_HardOk.verdict.block == fr::FullBlock::None);
    CHECK(s_HardOk.dropped == std::vector<std::string> {s_Hard});
    CHECK(fr::DroppedBrickNote(s_HardOk.dropped[0], s_Zero.droppedWhy) ==
          "the contract's hard-difficulty brick (difficulty_pro1_hokkaido_snowcrane) is left out: it was made for "
          "the normal hospital, not the outbreak");
    const fr::ContractVerdict s_EasyOk = fr::CheckFullContract(s_Zero, std::vector<std::string> {s_Mission, s_Easy});
    CHECK(s_EasyOk.verdict.block == fr::FullBlock::None);
    CHECK(s_EasyOk.dropped == std::vector<std::string> {s_Easy});

    // Refused: both, Marrakesh's, another map's mission brick.
    CHECK(fr::CheckFullContract(s_Zero, std::vector<std::string> {s_Mission, s_Hard, s_Easy}).verdict.block ==
          fr::FullBlock::Contract);
    CHECK(fr::CheckFullContract(
              s_Zero,
              std::vector<std::string> {
                  s_Mission, "assembly:/_pro/scenes/missions/marrakesh/difficulty_pro1_marrakesh_spider.brick"})
              .verdict.block == fr::FullBlock::Contract);
    CHECK(fr::CheckFullContract(s_Zero, std::vector<std::string> {std::string(fr::kSapienzaContractBrick)})
              .verdict.block == fr::FullBlock::Contract);

    // The other variants keep their reason (the default).
    CHECK(fr::DroppedBrickNote(s_Hard, fr::test::Full("marrakesh").droppedWhy) == fr::DroppedBrickNote(s_Hard));
    CHECK(fr::DroppedBrickNote(s_Hard, fr::LandslideFull().droppedWhy) == fr::DroppedBrickNote(s_Hard));
}

// --- The full Mutiny (Ambrose Island's pirate-era flashback, partition 28) ---

TEST_CASE("full variants: The Mutiny") {
    const fr::FullVariant& s_Mutiny = fr::test::Full("mutiny");
    CHECK(fr::FullPackageFileName(s_Mutiny.partition, 290) == "chunk28patch290.rpkg");
    CHECK(fr::PackageLogName("dugong") == "dugong package");
    CHECK(fr::FullSentinelFileName(s_Mutiny) == "freelancerrandomizer-mutiny-loading.txt");

    // Mild Ambrose Island only, by the option's name; by key; by its scene, any case.
    CHECK(fr::FullVariantOf("the_mutiny", "Ambrose Island mild") == &s_Mutiny);
    CHECK_FALSE(fr::FullVariantOf("the_mutiny", "Ambrose Island hot"));
    CHECK_FALSE(fr::FullVariantOf("the_mutiny", "Hokkaido mild"));
    CHECK(fr::FullVariantOfKey("mutiny") == &s_Mutiny);
    CHECK(fr::FullVariantOfScene("assembly:/_PRO/Scenes/Missions/Rocky/scene_grog.entity") == &s_Mutiny);
    CHECK(fr::FullVariantOfLoad("", fr::kMutinyScene) == &s_Mutiny);
    CHECK(fr::FullVariantOfLoad("mutiny", fr::kMutinyScene) == &s_Mutiny);
    CHECK_FALSE(fr::FullVariantOfScene("assembly:/_pro/scenes/missions/rocky/scene_rocky_hot_poker.entity"));

    CHECK(fr::FullTurnedOffNote(s_Mutiny) ==
          "The Mutiny is off: a mission of The Mutiny did not finish loading last time. Until you try again, "
          "Ambrose Island missions that pick The Mutiny play the normal map.");
}

TEST_CASE("full variants: The Mutiny's gate and overlay") {
    const fr::FullVariant& s_Mutiny = fr::test::Full("mutiny");
    CHECK(fr::CheckFullGate(s_Mutiny, OpenGate()).block == fr::FullBlock::None);

    fr::FullGate s_Gate = OpenGate();
    s_Gate.builtIn = false;
    CHECK(fr::CheckFullGate(s_Mutiny, s_Gate).block == fr::FullBlock::NotBuiltIn);
    CHECK(fr::FullOverlay(s_Mutiny, fr::FullBlock::NotBuiltIn) ==
          "normal map (The Mutiny is not in this build of the mod)");

    s_Gate = OpenGate();
    s_Gate.turnedOff = true;
    CHECK(fr::CheckFullGate(s_Mutiny, s_Gate).why.find("a load of The Mutiny did not finish") != std::string::npos);

    // Its own partition in the reasons.
    s_Gate = OpenGate();
    s_Gate.partitionSeen = false;
    CHECK(fr::CheckFullGate(s_Mutiny, s_Gate).why.find("never saw Ambrose Island's partition 28") != std::string::npos);
    s_Gate = OpenGate();
    s_Gate.raisedTo = 1;
    const fr::FullVerdict s_Low = fr::CheckFullGate(s_Mutiny, s_Gate);
    CHECK(s_Low.why.find("Ambrose Island's partition was created with patch level 1") != std::string::npos);
    CHECK(s_Low.why.find("\"dugong package: partition 28\"") != std::string::npos);

    s_Gate = OpenGate();
    s_Gate.freelancerLayer = false;
    CHECK(fr::CheckFullGate(s_Mutiny, s_Gate).why.find("variant_force = the_mutiny") != std::string::npos);

    CHECK(fr::FullOverlay(s_Mutiny, fr::FullBlock::None) == "The Mutiny");
    CHECK(fr::FullOverlay(s_Mutiny, fr::FullBlock::OtherMod) ==
          "normal map (The Mutiny could not be loaded: another mod changes Ambrose Island)");
}

TEST_CASE("full variants: The Mutiny's contract rule") {
    const fr::FullVariant& s_Mutiny = fr::test::Full("mutiny");
    const std::string s_Mission = "assembly:/_pro/scenes/missions/rocky/mission_mild_poker.brick";
    const std::string s_Hard = "assembly:/_pro/scenes/missions/rocky/difficulty_hard_dugong.brick";

    // Easy and normal add nothing (Peacock SNUG/MILD/POKER.json).
    const fr::ContractVerdict s_Normal = fr::CheckFullContract(s_Mutiny, std::vector<std::string> {s_Mission});
    CHECK(s_Normal.verdict.block == fr::FullBlock::None);
    CHECK(s_Normal.dropped.empty());

    // Hard adds its one brick, which the swap leaves out (any case).
    const std::vector<std::string> s_HardCase = {"assembly:/_PRO/Scenes/Missions/Rocky/mission_mild_poker.brick",
                                                 s_Hard};
    const fr::ContractVerdict s_HardOk = fr::CheckFullContract(s_Mutiny, s_HardCase);
    CHECK(s_HardOk.verdict.block == fr::FullBlock::None);
    CHECK(s_HardOk.dropped == std::vector<std::string> {s_Hard});
    CHECK(fr::DroppedBrickNote(s_HardOk.dropped[0], s_Mutiny.droppedWhy) ==
          "the contract's hard-difficulty brick (difficulty_hard_dugong) is left out: it was made for the normal "
          "island, not the flashback");

    // Refused: the hard brick twice, another map's brick, another map's mission brick.
    CHECK(fr::CheckFullContract(s_Mutiny, std::vector<std::string> {s_Mission, s_Hard, s_Hard}).verdict.block ==
          fr::FullBlock::Contract);
    CHECK(fr::CheckFullContract(
              s_Mutiny,
              std::vector<std::string> {
                  s_Mission, "assembly:/_pro/scenes/missions/hokkaido/difficulty_pro1_hokkaido_snowcrane.brick"})
              .verdict.block == fr::FullBlock::Contract);
    CHECK(fr::CheckFullContract(s_Mutiny, std::vector<std::string> {std::string(fr::kHokkaidoContractBrick)})
              .verdict.block == fr::FullBlock::Contract);
}

// --- The full Entertainer (a layer on the full Marrakesh night, partition 25) ---

TEST_CASE("full variants: the Entertainer, a layer on the Marrakesh night") {
    const fr::FullVariant& s_Entertainer = fr::test::Full("entertainer");
    const fr::FullVariant& s_Night = fr::test::Full("marrakesh");
    // The night's scene and contract (its difficulty bricks left out); a layer on it.
    CHECK(s_Entertainer.scene == s_Night.scene);
    CHECK(s_Entertainer.contractBrick == s_Night.contractBrick);
    CHECK(s_Entertainer.droppedWhy == s_Night.droppedWhy);

    CHECK(fr::FullVariantOf("the_entertainer", "Marrakesh mild") == &s_Entertainer);
    CHECK_FALSE(fr::FullVariantOf("the_entertainer", "Marrakesh hot"));
    CHECK_FALSE(fr::FullVariantOf("marrakesh_night", "Marrakesh mild")); // removed: the night only as a base
    CHECK(fr::FullVariantOfKey("entertainer") == &s_Entertainer);
    CHECK(fr::FullSentinelFileName(s_Entertainer) == "freelancerrandomizer-entertainer-loading.txt");
    CHECK(fr::FullPackageFileName(s_Entertainer.partition, 290) == "chunk25patch290.rpkg");

    // The two share a scene: the scene alone names the night; the alias's key tells them apart.
    CHECK(fr::FullVariantOfScene(fr::kMarrakeshScene) == &s_Night);
    CHECK(fr::FullVariantOfLoad("entertainer", fr::kMarrakeshScene) == &s_Entertainer);
    CHECK(fr::FullVariantOfLoad("entertainer", "assembly:/_pro/scenes/missions/Marrakesh/_scene_python.entity") ==
          &s_Entertainer);
    CHECK(fr::FullVariantOfLoad("marrakesh", fr::kMarrakeshScene) == &s_Night);
    CHECK(fr::FullVariantOfLoad("", fr::kMarrakeshScene) == &s_Night);
    CHECK(fr::FullVariantOfLoad("entertainer", fr::kIconScene) == &fr::test::Full("icon")); // a key of another scene

    CHECK(fr::FullTurnedOffNote(s_Entertainer) ==
          "The Entertainer is off: a mission of The Entertainer did not finish loading last time. Until you try "
          "again, Marrakesh missions that pick The Entertainer play the normal map.");

    // The contract rule is the night's: the hard brick is left out.
    const std::string s_Mission = "assembly:/_pro/scenes/missions/marrakesh/mission_mild_mancala.brick";
    const std::string s_Hard = "assembly:/_pro/scenes/missions/marrakesh/difficulty_pro1_marrakesh_spider.brick";
    const fr::ContractVerdict s_HardOk =
        fr::CheckFullContract(s_Entertainer, std::vector<std::string> {s_Mission, s_Hard});
    CHECK(s_HardOk.verdict.block == fr::FullBlock::None);
    CHECK(s_HardOk.dropped == std::vector<std::string> {s_Hard});
}

TEST_CASE("full variants: the Entertainer's gate and overlay") {
    const fr::FullVariant& s_Entertainer = fr::test::Full("entertainer");
    CHECK(fr::CheckFullGate(s_Entertainer, OpenGate()).block == fr::FullBlock::None);

    fr::FullGate s_Gate = OpenGate();
    s_Gate.turnedOff = true;
    CHECK(fr::CheckFullGate(s_Entertainer, s_Gate).why.find("a load of The Entertainer did not finish") !=
          std::string::npos);
    s_Gate = OpenGate();
    s_Gate.partitionSeen = false;
    CHECK(fr::CheckFullGate(s_Entertainer, s_Gate).why.find("never saw Marrakesh's partition 25") != std::string::npos);
    s_Gate = OpenGate();
    s_Gate.freelancerLayer = false;
    CHECK(fr::CheckFullGate(s_Entertainer, s_Gate).why.find("variant_force = the_entertainer") != std::string::npos);

    CHECK(fr::FullOverlay(s_Entertainer, fr::FullBlock::None) == "The Entertainer");
    CHECK(fr::FullOverlay(s_Entertainer, fr::FullBlock::NotBuiltIn) ==
          "normal map (The Entertainer is not in this build of the mod)");
    CHECK(fr::FullOverlay(s_Entertainer, fr::FullBlock::OtherMod) ==
          "normal map (The Entertainer could not be loaded: another mod changes Marrakesh)");
}
