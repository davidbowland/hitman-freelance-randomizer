#include "doctest.h"

#include "BlendStart.h"
#include "BlendStartPlan.h"
#include "FullVariant.h"
#include "Guid.h"
#include "Rng.h"
#include "Seed.h"
#include "Variants.h"
#include "WeaponRarity.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

fr::Guid Id(const char* text) {
    return *fr::ParseGuid(text);
}

constexpr const char* kMumbaiMild = "assembly:/_PRO/Scenes/Missions/Mumbai/scene_mongoose_mild_ludo.entity";
constexpr const char* kMumbaiHot = "assembly:/_PRO/Scenes/Missions/Mumbai/scene_mongoose_hot_ludo.entity";
constexpr const char* kParisMild = "assembly:/_PRO/Scenes/Missions/Paris/scene_peacock_mild_basic.entity";
constexpr const char* kDubaiMild = "assembly:/_PRO/Scenes/Missions/Golden/scene_golden_mild_chess.entity";
constexpr const char* kHavenMild = "assembly:/_PRO/Scenes/Missions/Opulent/scene_opulent_mild_hilo.entity";
// A scene key with no start pool row.
constexpr const char* kNewYorkMild =
    "assembly:/_pro/scenes/missions/greedy/mission_raccoon/scene_raccoon_mild_blackjack.entity";
constexpr const char* kNoRowMild = "assembly:/_PRO/Scenes/Missions/Nowhere/scene_nowhere_mild_none.entity";

const fr::Guid kTaxi = Id("37af536b-3f36-49ed-986a-9d55f4481ed4");
const fr::Guid kOther = Id("11111111-2222-3333-4444-555555555555");

std::optional<fr::SeedResolution> Seed(int32_t seed) {
    return fr::SeedResolution {fr::SeedSource::Live, seed};
}

fr::BlendStartSettings Chance(double chance) {
    return {false, true, chance};
}

// Even starting locations with Start blended in on: the spots count as extra starts.
fr::BlendStartSettings Even() {
    return {true, true, 0.0};
}

// Even starting locations alone: the mod picks among Freelancer's starts only.
fr::BlendStartSettings EvenNoBlend() {
    return {true, false, 0.35};
}

constexpr const char* kBangkokMild = "assembly:/_PRO/Scenes/Missions/Bangkok/scene_tiger_mild_sicbo.entity";

// The scene's table rows (indices into BlendSpots()).
std::vector<size_t> RowsOf(std::string_view key) {
    std::vector<size_t> rows;
    const auto spots = fr::BlendSpots();
    for (size_t i = 0; i < spots.size(); ++i) {
        if (spots[i].sceneKey == key)
            rows.push_back(i);
    }
    return rows;
}

// The rows of a scene key the feature may offer (not probe-only).
std::vector<size_t> FeatureRowsOf(std::string_view key) {
    std::vector<size_t> rows;
    for (const size_t i : RowsOf(key)) {
        if (!fr::BlendGradeProbeOnly(fr::BlendSpots()[i].grade))
            rows.push_back(i);
    }
    return rows;
}

// found flags for EligibleBlendSpots (std::vector<bool> has no span).
class Found {
public:
    explicit Found(size_t size, bool value = true) : m_Size(size), m_Flags(new bool[size]) {
        for (size_t i = 0; i < size; ++i)
            m_Flags[i] = value;
    }
    bool& operator[](size_t i) { return m_Flags[i]; }
    std::span<const bool> Span() const { return {m_Flags.get(), m_Size}; }

private:
    size_t m_Size;
    std::unique_ptr<bool[]> m_Flags;
};

Found AllFound(std::string_view key, bool value = true) {
    return Found(RowsOf(key).size(), value);
}

} // namespace

TEST_CASE("blend start plan: the two switches pick Even, EvenNoBlend, Chance or Off") {
    // Start blended in is the master switch for blend starts; Even starting locations alone picks among Freelancer's
    // starts.
    CHECK(fr::BlendStartModeOf({true, true, 0.35}) == fr::BlendStartMode::Even);
    CHECK(fr::BlendStartModeOf({true, false, 0.35}) == fr::BlendStartMode::EvenNoBlend);
    CHECK(fr::BlendStartModeOf({false, false, 0.35}) == fr::BlendStartMode::Off);
    CHECK(fr::BlendStartModeOf({false, true, 0.35}) == fr::BlendStartMode::Chance);
    CHECK(fr::BlendStartModeOf({}) == fr::BlendStartMode::Even);
}

TEST_CASE("blend start plan: the two checkboxes, from the settings as loaded to the odds") {
    // fr::RandomizerConfig as LoadConfig fills it (even_starting_locations, blend_starts, blend_start_chance), through
    // BlendStartSettingsOf (the mapping FreelancerMod passes to BlendStart::Configure), to the mode and the
    // odds on Mumbai (N 5) with M 14.
    const std::optional<uint32_t> n = fr::BlendStartPoolSize("mongoose");
    REQUIRE(n == 5u);
    constexpr size_t kM = 14;

    const auto oddsOf = [&](bool even, bool on, double chance) {
        fr::RandomizerConfig config;
        config.evenStartingLocations = even;
        config.blendStarts = on;
        config.blendStartChance = chance;
        const fr::BlendStartSettings settings = fr::BlendStartSettingsOf(config);
        CHECK(settings.even == even);
        CHECK(settings.on == on);
        CHECK(settings.chance == chance);
        const fr::BlendStartMode mode = fr::BlendStartModeOf(settings);
        return std::make_pair(mode, fr::BlendStartOdds(mode, n, kM, settings.chance));
    };

    SUBCASE("both off: no blend starts") {
        const auto [mode, odds] = oddsOf(false, false, 0.35);
        CHECK(mode == fr::BlendStartMode::Off);
        CHECK(odds.share == 0.0);
    }

    SUBCASE("Even starting locations alone: no blend starts, even over Freelancer's starts") {
        const auto [mode, odds] = oddsOf(true, false, 0.35);
        CHECK(mode == fr::BlendStartMode::EvenNoBlend);
        CHECK(odds.share == 0.0);
        CHECK(odds.why == "even over Freelancer's 5 starts, 1/5 each (Even starting locations)");
    }

    SUBCASE("Start blended in alone: the chance") {
        const auto [mode, odds] = oddsOf(false, true, 0.35);
        CHECK(mode == fr::BlendStartMode::Chance);
        CHECK(odds.share == doctest::Approx(0.35));
        const auto [mode60, odds60] = oddsOf(false, true, 0.6);
        CHECK(mode60 == fr::BlendStartMode::Chance);
        CHECK(odds60.share == doctest::Approx(0.6));
    }

    SUBCASE("both on: M/(N+M), the chance ignored") {
        for (const double chance : {0.0, 0.35, 1.0}) {
            CAPTURE(chance);
            const auto [mode, odds] = oddsOf(true, true, chance);
            CHECK(mode == fr::BlendStartMode::Even);
            CHECK(odds.share == doctest::Approx(14.0 / 19.0));
        }
    }

    SUBCASE("the defaults: Even starting locations with Start blended in, the chance at 35%") {
        const fr::BlendStartSettings settings = fr::BlendStartSettingsOf(fr::RandomizerConfig {});
        CHECK(settings.chance == doctest::Approx(0.35));
        CHECK(fr::BlendStartModeOf(settings) == fr::BlendStartMode::Even);
        CHECK(fr::BlendStartOdds(fr::BlendStartModeOf(settings), n, kM, settings.chance).share ==
              doctest::Approx(14.0 / 19.0));
    }
}

TEST_CASE("blend start plan: the blend share is blends over all starts when even, else the chance") {
    const fr::BlendOdds even = fr::BlendStartOdds(fr::BlendStartMode::Even, 5u, 14, 0.35);
    CHECK(even.share == doctest::Approx(14.0 / 19.0));
    CHECK(even.why == "14/(5+14) = 74% (Even starting locations, N 5 from the start table)");

    CHECK(fr::BlendStartOdds(fr::BlendStartMode::Even, 3u, 0, 0.35).share == 0.0);

    using fr::BlendStartMode;
    for (const BlendStartMode mode : {BlendStartMode::Off, BlendStartMode::Chance, BlendStartMode::Even})
        CHECK(fr::BlendStartOdds(mode, std::nullopt, 5, 0.35).share == 0.0);

    CHECK(fr::BlendStartOdds(fr::BlendStartMode::Chance, 4u, 5, 0.35).share == doctest::Approx(0.35));
    CHECK(fr::BlendStartOdds(fr::BlendStartMode::Chance, 4u, 0, 0.35).share == 0.0);
    CHECK(fr::BlendStartOdds(fr::BlendStartMode::Chance, 4u, 5, 1.7).share == 1.0);
    CHECK(fr::BlendStartOdds(fr::BlendStartMode::Off, 4u, 5, 0.35).share == 0.0);
}

TEST_CASE("blend start plan: the decision is deterministic") {
    const fr::BlendStartSettings settings = Chance(0.5);
    size_t blends = 0;

    for (int32_t seed = 1; seed <= 200; ++seed) {
        const auto a = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, settings);
        const auto b = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, settings);
        std::string upper = kMumbaiMild;
        for (char& c : upper)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        const auto c = fr::DecideBlendStart(Seed(seed), upper, kTaxi, 14, settings);

        CHECK(a.blend == b.blend);
        CHECK(a.spot == b.spot);
        CHECK(a.roll == b.roll);
        CHECK(a.why == b.why);
        CHECK(a.blend == c.blend);
        CHECK(a.spot == c.spot);
        CHECK(a.roll == c.roll);
        blends += a.blend ? 1 : 0;
    }

    CHECK(blends > 0);
    CHECK(blends < 200);
}

TEST_CASE("blend start plan: mild and hot, or two entrances, roll apart") {
    const fr::BlendStartSettings settings = Chance(0.5);
    size_t sceneAgree = 0;
    size_t entranceAgree = 0;
    constexpr int32_t kSeeds = 10000;

    for (int32_t seed = 1; seed <= kSeeds; ++seed) {
        const auto mild = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, settings);
        // A showdown never blends, so its roll is read under Even starting locations alone.
        const auto mildEven = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 0, EvenNoBlend());
        const auto hotEven = fr::DecideBlendStart(Seed(seed), kMumbaiHot, kTaxi, 0, EvenNoBlend());
        const auto other = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kOther, 14, settings);
        REQUIRE(mildEven.roll);
        REQUIRE(hotEven.roll);
        sceneAgree += (*mildEven.roll < 0.5) == (*hotEven.roll < 0.5) ? 1 : 0;
        entranceAgree += mild.blend == other.blend ? 1 : 0;
    }

    // Independent 50% rolls agree half the time (sd 0.5%).
    CHECK(static_cast<double>(sceneAgree) / kSeeds == doctest::Approx(0.5).epsilon(0.06));
    CHECK(static_cast<double>(entranceAgree) / kSeeds == doctest::Approx(0.5).epsilon(0.06));
}

TEST_CASE("blend start plan: N comes from the scene's key") {
    const auto mumbai = fr::DecideBlendStart(Seed(7), kMumbaiMild, kTaxi, 14, Even());
    CHECK(mumbai.odds.share == doctest::Approx(14.0 / 19.0));

    const auto noRow = fr::DecideBlendStart(Seed(7), kNoRowMild, kTaxi, 14, Even());
    CHECK(noRow.odds.share == 0.0);
    CHECK_FALSE(noRow.blend);
    CHECK(noRow.why == "no start table row (map not surveyed)");

    // Haven and Dubai have rows now: N 3 each.
    const fr::Guid pier = Id("6fbe6552-8e48-4971-824a-62cac516638e");
    const auto haven = fr::DecideBlendStart(Seed(7), kHavenMild, pier, 1, Even());
    CHECK(haven.odds.share == doctest::Approx(1.0 / 4.0));
    const fr::Guid inside = Id("a4e53696-94ca-4eeb-8e82-e235c212897f");
    const auto dubai = fr::DecideBlendStart(Seed(7), kDubaiMild, inside, 1, Even());
    CHECK(dubai.odds.share == doctest::Approx(1.0 / 4.0));
}

TEST_CASE("blend start plan: the share and the spots") {
    constexpr int32_t kSeeds = 20000;
    constexpr size_t kM = 5;
    size_t blends = 0;
    std::vector<size_t> perSpot(kM, 0);

    for (int32_t seed = 1; seed <= kSeeds; ++seed) {
        const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, kM, Chance(0.35));
        if (!d.blend) {
            CHECK_FALSE(d.spot);
            continue;
        }
        REQUIRE(d.spot);
        REQUIRE(*d.spot < kM);
        ++blends;
        ++perSpot[*d.spot];
    }

    const double share = static_cast<double>(blends) / kSeeds;
    CHECK(std::abs(share - 0.35) <= 0.015);

    for (const size_t count : perSpot)
        CHECK(std::abs(static_cast<double>(count) / static_cast<double>(blends) - 0.2) <= 0.015);

    // Even with N 4 (Paris's row) and M 4: half.
    REQUIRE(fr::BlendStartPoolSize("peacock") == 4u);
    size_t evenBlends = 0;
    for (int32_t seed = 1; seed <= kSeeds; ++seed)
        evenBlends += fr::DecideBlendStart(Seed(seed), kParisMild, kTaxi, 4, Even()).blend ? 1 : 0;
    CHECK(std::abs(static_cast<double>(evenBlends) / kSeeds - 0.5) <= 0.015);
}

TEST_CASE("blend start plan: an unknown seed gives no blend start") {
    const std::optional<fr::SeedResolution> unknown[] = {
        std::nullopt,
        fr::SeedResolution {fr::SeedSource::Fallback, 0},
        fr::SeedResolution {fr::SeedSource::Fallback, 1234},
        fr::SeedResolution {fr::SeedSource::Live, 0},
        fr::SeedResolution {fr::SeedSource::Persisted, 0},
    };

    for (const auto& seed : unknown) {
        const auto d = fr::DecideBlendStart(seed, kMumbaiMild, kTaxi, 14, Chance(1.0));
        CHECK_FALSE(d.blend);
        CHECK_FALSE(d.spot);
        CHECK_FALSE(d.roll);
        CHECK(d.why == "seed unknown");
    }

    const auto known = fr::DecideBlendStart(Seed(1234), kMumbaiMild, kTaxi, 14, Chance(1.0));
    CHECK(known.blend);
    CHECK(known.roll);
}

TEST_CASE("blend start plan: a roll above the share names it") {
    bool sawMiss = false;
    for (int32_t seed = 1; seed <= 50 && !sawMiss; ++seed) {
        const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, Chance(0.35));
        if (d.blend)
            continue;
        sawMiss = true;
        REQUIRE(d.roll);
        CHECK(*d.roll >= 0.35);
        CHECK(d.why.rfind("roll 0.", 0) == 0);
        CHECK(d.why.find(" >= 35%") != std::string::npos);
    }
    CHECK(sawMiss);

    const auto off = fr::DecideBlendStart(Seed(3), kMumbaiMild, kTaxi, 14, {false, false, 1.0});
    CHECK_FALSE(off.blend);
    CHECK(off.why == "off");
}

TEST_CASE("blend start plan: the start pool table") {
    // N per map (existing-starts.md's pool; Marrakesh leaves out HeroSpawn_MainEntrance, never seen requested).
    const std::map<std::string_view, uint32_t> counts = {
        {"tiger", 3},    {"snowcrane", 3}, {"costaltown", 6}, {"flamingo", 3},  {"hippo", 4},
        {"mongoose", 5}, {"skunk", 3},     {"magpie", 3},     {"ancestral", 5}, {"elegant", 3},
        {"peacock", 4},  {"spider", 3},    {"bull", 4},       {"edgy", 4},      {"wet", 4},
        {"rocky", 4},    {"opulent", 3},   {"golden", 3},     {"raccoon", 2},
    };
    std::set<std::string> entrances;
    std::set<std::pair<std::string_view, uint64_t>> spawns;

    for (const auto& [key, n] : counts) {
        CHECK(fr::BlendStartPoolSize(key) == n);
        const std::vector<fr::VanillaStart> starts = fr::VanillaStartsOf(key);
        CHECK(starts.size() == n);

        for (const fr::VanillaStart& start : starts) {
            CAPTURE(start.name);
            CHECK(start.sceneKey == key);
            const std::optional<fr::Guid> id = fr::ParseGuid(start.entrance);
            REQUIRE(id);
            CHECK(fr::FormatGuid(*id) == start.entrance);
            // No entrance twice, anywhere; no spawn twice on a map (two maps share one template id).
            CHECK(entrances.insert(std::string(start.entrance)).second);
            CHECK(spawns.insert({start.sceneKey, start.spawn}).second);
            CHECK(start.spawn != 0);
            CHECK_FALSE(start.map.empty());
            CHECK_FALSE(start.name.empty());
            CHECK_FALSE(start.note.empty());
        }
    }

    // Left out: Sapienza's hidden AbandonedShop and Hokkaido's gown start.
    CHECK(entrances.count("c200b5c6-2c14-4602-b22d-3a67b9fb3e3b") == 0);
    CHECK(entrances.count("a786fc74-b379-41f4-a4ac-ce970ee88b2c") == 0);

    // Every entrance seen in the logs on these maps is listed (observed-entrances.txt).
    for (const char* seen : {"37af536b-3f36-49ed-986a-9d55f4481ed4", "9ddbd515-2519-4c16-98aa-0f87af5d8ef5",
                             "a72bd197-f996-4e3b-b494-11f62296a2b3", "f1de2373-eebe-4448-808a-8c2764b2c931",
                             "7e17b82c-56a6-4c6c-9666-b4ae2a8c0ac3", "81370220-1fd2-4c59-9e82-d35f9b975c95"})
        CHECK_MESSAGE(entrances.count(seen) == 1, seen);

    for (const fr::BlendSpot& spot : fr::BlendSpots()) {
        const auto n = fr::BlendStartPoolSize(spot.sceneKey);
        REQUIRE_MESSAGE(n, spot.sceneKey);
        CHECK(*n >= 1);
    }

    CHECK_FALSE(fr::BlendStartPoolSize("nowhere"));
    CHECK(fr::BlendStartPoolSize("mongoose") == 5u);
}

TEST_CASE("blend start plan: Haven's and Dubai's start pool rows") {
    // Haven (spawns.json from the chunk10 copy): Main Pier (the default, seen), 47 HUT and Pool (suit starts).
    const std::vector<fr::VanillaStart> haven = fr::VanillaStartsOf("opulent");
    REQUIRE(haven.size() == 3);
    CHECK(haven[0].entrance == "6fbe6552-8e48-4971-824a-62cac516638e");
    CHECK(haven[0].spawn == 0xd82ece8104b77433);
    CHECK(haven[1].entrance == "59224315-c825-42ce-a121-ee0d09558431");
    CHECK(haven[1].spawn == 0x50cffc7d678846a2);
    CHECK(haven[2].entrance == "7c0ea7df-ea2b-4b10-8398-5f2667dd7c40");
    CHECK(haven[2].spawn == 0xdb2b632aaebaacb7);

    // Dubai (the chunk0 copy; the start fix's spawn list in FreelancerRandomizer-20261202-011943.log): Inside_Default
    // (seen) and Freelancer's own override_chess BehindSun (seen) and OutsideBar.
    const std::vector<fr::VanillaStart> dubai = fr::VanillaStartsOf("golden");
    REQUIRE(dubai.size() == 3);
    CHECK(dubai[0].entrance == "a4e53696-94ca-4eeb-8e82-e235c212897f");
    CHECK(dubai[0].spawn == 0x4dafe16a33fbfe0d);
    CHECK(dubai[1].entrance == "29393ccc-6b84-4f5a-b857-cc8b5fc89860");
    CHECK(dubai[1].spawn == 0xa8f7712a1ee47e9f);
    CHECK(dubai[2].entrance == "34c8a195-8433-4813-aa3d-23a818a9f39a");
    CHECK(dubai[2].spawn == 0x985b15b2a0fde767);

    // Left out: the disguise starts and Dubai's skydiving Outside_Default.
    std::set<std::string_view> entrances;
    for (const std::vector<fr::VanillaStart>* starts : {&haven, &dubai})
        for (const fr::VanillaStart& start : *starts)
            entrances.insert(start.entrance);
    for (const char* out : {"272a52f4-e93e-4d73-8d39-612594bd1013", "0cf9b2b4-e440-40d8-a466-a2e374b9f6af",
                            "544329a2-d961-461d-a254-a1712ecca3bb", "43bed210-4415-40ee-8222-2cefaf4dda87",
                            "72a17d68-42b4-4ecd-8582-5d97bd93851b", "fae63964-9978-4cea-a927-198b4095036c",
                            "fb1a7128-8a90-40fe-94d1-bff2e35ef0f5", "9e981460-9fd0-4703-8369-baa503a5b366"})
        CHECK_MESSAGE(entrances.count(out) == 0, out);

    // Haven's 47 HUT and Pool spawns put 47 on a setpiece themselves: never a carrier.
    const auto known = fr::KnownBlendStartSpawns();
    for (const uint64_t id : {0x50cffc7d678846a2ULL, 0xdb2b632aaebaacb7ULL})
        CHECK(std::find(known.begin(), known.end(), id) != known.end());

    // Dubai's override_chess starts fire no setpiece: not Freelancer's own blend starts.
    CHECK_FALSE(fr::IsFreelancerOwnBlendEntrance("golden", Id("29393ccc-6b84-4f5a-b857-cc8b5fc89860")));
    CHECK_FALSE(fr::IsFreelancerOwnBlendEntrance("golden", Id("34c8a195-8433-4813-aa3d-23a818a9f39a")));
}

TEST_CASE("blend start plan: New York's start pool rows") {
    // New York (spawns.json from the chunk12 copy; allunlockables.json): Start_Entrance_Default (no outfit) and
    // Freelancer's own override_blackjack Start_WaitingHall, an override blend start.
    const std::vector<fr::VanillaStart> newYork = fr::VanillaStartsOf("raccoon");
    REQUIRE(newYork.size() == 2);
    CHECK(newYork[0].entrance == "087cc56d-6317-4ce1-8f6a-bc2798ee4f3a");
    CHECK(newYork[0].spawn == 0xd82ece8104b77433);
    CHECK(newYork[1].entrance == "e0d0e391-a816-48c0-ad62-1fb944e108f4");
    CHECK(newYork[1].spawn == 0xf76a26694bd35bad);
    CHECK(fr::IsFreelancerOwnBlendEntrance("raccoon", Id("e0d0e391-a816-48c0-ad62-1fb944e108f4")));
    CHECK_FALSE(fr::IsFreelancerOwnBlendEntrance("raccoon", Id("087cc56d-6317-4ce1-8f6a-bc2798ee4f3a")));

    // Left out: the disguise starts (garage, deposit box room, maintenance, audit area, investment floor) and
    // mission_mild_blackjack's RogueStartingPoint1_Dummy.
    std::set<std::string_view> entrances;
    for (const fr::VanillaStart& start : newYork)
        entrances.insert(start.entrance);
    for (const char* out : {"8df094e1-e4c9-4673-9341-f18594b31fa7", "6dffa391-45c7-4254-8be5-96908d959023",
                            "735d751e-7c3d-4587-819b-d2d3c3a506f2", "8d92827f-3231-4933-b9cd-130e0e9806f5",
                            "88937389-1e8f-46b7-9fa1-c39ca0aa4349", "d608a422-9ba1-4c1a-b15b-85fc345915e2"})
        CHECK_MESSAGE(entrances.count(out) == 0, out);

    // Even works there: N 2.
    const auto even =
        fr::DecideBlendStart(Seed(7), kNewYorkMild, Id("087cc56d-6317-4ce1-8f6a-bc2798ee4f3a"), 0, Even());
    CHECK(even.why != "no start table row (map not surveyed)");
    CHECK_FALSE(even.blend);
}

TEST_CASE("blend start plan: Haven's and Dubai's variants leave every start open") {
    // build-variants/audit/haven.2026-12-02.txt and dubai.2026-12-02.txt (mild and hot): The Herbalist deletes only
    // stingray_Entrance_Villa Pier (a disguise start, not a row) and brings no NPC within 3 m of a row's spawn (Pool's
    // nearest new one 4.64 m); The Ascensionist deletes and seals nothing.
    for (const auto& [scene, option] :
         {std::pair {"opulent", "herbalist_party"}, std::pair {"golden", "the_ascensionist"}}) {
        const fr::VariantVanillaPool pool = fr::VariantVanillaStarts(scene, option);
        CHECK_MESSAGE(pool.open.size() == 3, option);
        CHECK_MESSAGE(pool.dropped.empty(), option);
    }
}

TEST_CASE("blend start plan: probe-only spots are never eligible") {
    const std::vector<size_t> rows = RowsOf("opulent");
    REQUIRE(rows.size() == 8);
    size_t probeOnly = 0;
    for (const size_t i : rows)
        probeOnly += fr::BlendGradeProbeOnly(fr::BlendSpots()[i].grade) ? 1 : 0;
    CHECK(probeOnly == 3); // the three found bad in game 2026-12-02, also on the skip list

    // Every spot found, no skips: the five clean ones (three promoted after the in-game sweep of 2026-12-02); with
    // the skip list, four (deckchair_b skipped).
    const Found all = AllFound("opulent");
    const std::vector<size_t> eligible = fr::EligibleBlendSpots("opulent", all.Span(), {});
    REQUIRE(eligible.size() == 5);
    for (const size_t i : eligible)
        CHECK_FALSE(fr::BlendGradeProbeOnly(fr::BlendSpots()[i].grade));
    const std::vector<size_t> shipped = fr::EligibleBlendSpots("opulent", all.Span());
    std::set<uint64_t> shippedIds;
    for (const size_t i : shipped)
        shippedIds.insert(fr::BlendSpots()[i].id);
    CHECK(shippedIds ==
          std::set<uint64_t> {0xac7c9f20fb4c2fe3, 0xaba9c61f9c3df057, 0xc2b318ce7dbc93d2, 0xd571cee8b69cbc8e});

    // Over every map: no probe-only spot is ever eligible.
    std::set<std::string_view> keys;
    for (const fr::BlendSpot& spot : fr::BlendSpots())
        keys.insert(spot.sceneKey);
    for (const std::string_view key : keys) {
        const Found found = AllFound(key);
        for (const size_t i : fr::EligibleBlendSpots(key, found.Span(), {}))
            CHECK_FALSE(fr::BlendGradeProbeOnly(fr::BlendSpots()[i].grade));
    }

    // The probe cycles through all 8 of Haven's spots, the probe-only ones included.
    const std::vector<size_t> scene = fr::BlendSpotsOfScene(kHavenMild);
    CHECK(scene == rows);
    const Found probeFound(scene.size());
    std::set<size_t> visited;
    size_t cursor = 0;
    for (size_t load = 0; load < scene.size(); ++load) {
        const fr::BlendSpotPick pick = fr::PickBlendSpot(cursor, probeFound.Span());
        REQUIRE(pick.spot);
        visited.insert(*pick.spot);
        cursor = pick.nextCursor;
    }
    CHECK(visited.size() == scene.size());

    // On a map variant the probe-only spots are not listed as dropped; the feature's are.
    const std::string dropped = fr::BlendVariantDropsText("opulent", "herbalist_party");
    CHECK(dropped.find("aba9c61f9c3df057") == std::string::npos); // kept under herbalist_party
    CHECK(dropped.find("c2b318ce7dbc93d2") != std::string::npos); // Clean now, dropped by the audit
    CHECK(dropped.find("ac7c9f20fb4c2fe3") == std::string::npos); // kept under herbalist_party (audited since)
    const fr::BlendVariantSpot dropProbeOnly[] = {{"opt", 0x2048664394d51a6f, false, "test"}};
    CHECK(fr::BlendVariantDropsText("opulent", "opt", dropProbeOnly).find("2048664394d51a6f") == std::string::npos);

    // New York's 7 spots are all Clean (tested in game 2026-12-02), none skipped: the feature offers all 7.
    const std::vector<size_t> newYork = RowsOf("raccoon");
    REQUIRE(newYork.size() == 7);
    const Found nyFound = AllFound("raccoon");
    CHECK(fr::EligibleBlendSpots("raccoon", nyFound.Span()) == newYork);
}

TEST_CASE("blend start plan: the skip list's in-game entries") {
    CHECK(fr::BlendSpotSkipped("opulent", 0x9f2bd2d70c2557d2));         // Haven deckchair_b: no blend-in point
    CHECK(fr::BlendSpotSkipped("golden", 0x333ef7b58bd92737));          // Dubai bodyguard: trespassing
    CHECK(fr::BlendSpotSkipped("ancestral", 0x18db2c984e7b2562));       // Dartmoor Kneel_Leaves_06: Premises
    CHECK_FALSE(fr::BlendSpotSkipped("ancestral", 0xac5e1c3dd9b2ac29)); // Dartmoor lean _04: fine in game
    CHECK(fr::BlendSpotSkipped("opulent", 0x2048664394d51a6f));         // Haven Sit_Normal_01: 47 can't move
    CHECK(fr::BlendSpotSkipped("opulent", 0x1eed0a0fe1f5c684));         // Haven spa chair: trespassing
    CHECK(fr::BlendSpotSkipped("opulent", 0xddd2c463276a8616));         // Haven massage table: the masseuse
    CHECK_FALSE(fr::BlendSpotSkipped("opulent", 0xaba9c61f9c3df057));   // Haven Meditate_Ground: fine in game
    // The Miami and Dartmoor sweep of 2026-12-02.
    CHECK(fr::BlendSpotSkipped("ancestral", 0xfd37d38b8e28234a));       // Dartmoor Kneel_Leaves_05: spotted
    CHECK(fr::BlendSpotSkipped("ancestral", 0x21509437ce903968));       // Dartmoor Lean_100CM_01: spotted
    CHECK_FALSE(fr::BlendSpotSkipped("ancestral", 0xb174b28577bd1952)); // Dartmoor Lean_100CM: fine in game
    CHECK(fr::BlendSpotSkipped("flamingo", 0xc23bc462631ec027));        // Miami Sit_Normal_01: can't leave
    CHECK(fr::BlendSpotSkipped("flamingo", 0xfebc51102fd78de8));        // Miami Sit_Normal: can't leave
    CHECK_FALSE(fr::BlendSpotSkipped("flamingo", 0xa5a215e82ecbd09b));  // Miami Sit_Normal: fine in game
    // The Dubai, Santa Fortuna, Ambrose Island, Hokkaido and Mendoza sweep of 2026-12-02.
    CHECK(fr::BlendSpotSkipped("golden", 0xa1a02c571217802b));          // Dubai LIP lean: trespassing, no way out
    CHECK(fr::BlendSpotSkipped("golden", 0x41fe459ef46ea959));          // Dubai Sit_Normal_47Ass Sit 2: spotted
    CHECK_FALSE(fr::BlendSpotSkipped("golden", 0x16add73827c3d6bf));    // Dubai Read_Magazine: fine in game
    CHECK(fr::BlendSpotSkipped("elegant", 0x18d8f1d09b0f236a));         // Mendoza Sit_Wait: a guard spots 47
    CHECK(fr::BlendSpotSkipped("elegant", 0x76b82e8d7d9538dc));         // Mendoza DrinkWine: spotted soon
    CHECK_FALSE(fr::BlendSpotSkipped("elegant", 0xfe406c5bf49446ae));   // Mendoza Sit_Wait_01: fine in game
    CHECK_FALSE(fr::BlendSpotSkipped("snowcrane", 0xa5dc66ca4f1e5014)); // Hokkaido Yoga: fine in game
    CHECK_FALSE(fr::BlendSpotSkipped("hippo", 0xc14f26e7bbe14c50));     // Santa Fortuna DrinkBottleTipsy: fine
    CHECK_FALSE(fr::BlendSpotSkipped("rocky", 0x43fb73cd48904ffd));     // Ambrose Island PlayChess: fine in game
    // The Isle of Sgail, Whittleton Creek and Bangkok sweep of 2026-12-02.
    CHECK(fr::BlendSpotSkipped("magpie", 0x3ef75fa640b7f442));       // Sgail LIP lean: spotted
    CHECK_FALSE(fr::BlendSpotSkipped("magpie", 0x5ea8dce28154fca7)); // Sgail Sit_Wait: fine in game
    CHECK(fr::BlendSpotSkipped("skunk", 0x233b5f0947373f0c));        // Whittleton Kneel_Leaves_03: spotted
    CHECK(fr::BlendSpotSkipped("skunk", 0x2a3452b24bb35045));        // Whittleton Kneel_Leaves_02: spotted
    CHECK(fr::BlendSpotSkipped("skunk", 0x4ec010fd5fc8af80));        // Whittleton Kneel_Leaves_01: spotted
    CHECK(fr::BlendSpotSkipped("skunk", 0x7446c37d83290a8e));        // Whittleton Kneel_Leaves_04: spotted
    CHECK(fr::BlendSpotSkipped("skunk", 0xe92c4a47dc2bc8c5));        // Whittleton Kneel_Leaves_05: spotted
    CHECK_FALSE(fr::BlendSpotSkipped("skunk", 0xb6ae81582fa2a601));  // Whittleton Kneel_Leaves_06: good enough
    CHECK_FALSE(fr::BlendSpotSkipped("skunk", 0xedbda306a30e947b));  // Whittleton Sit_Normal: fine in game
    CHECK(fr::BlendSpotSkipped("tiger", 0x156f3f326b3296f6));        // Bangkok lounge LIP lean: spotted
    CHECK(fr::BlendSpotSkipped("tiger", 0xf79123b493252371));        // Bangkok room 205 LIP lean: spotted
    CHECK_FALSE(fr::BlendSpotSkipped("tiger", 0xa25c66c9487d67ad));  // Bangkok DrinkWine: fine in game
}

TEST_CASE("blend start plan: the in-game sweeps of 2026-12-02 skip Bangkok and Mumbai spots") {
    CHECK(fr::BlendSpotSkipped("tiger", 0x5f0b35515945d735));    // restaurant lounge corner: trespassing
    CHECK(fr::BlendSpotSkipped("mongoose", 0x843fdbc3403d8d22)); // first floor: trespassing
    // Isle of Sgail's stand-and-drink spots enter cleanly with the animated entry (in game 2026-12-02).
    CHECK_FALSE(fr::BlendSpotSkipped("magpie", 0x204627eea623a1f1)); // Stand_Table_Drink_05
    CHECK_FALSE(fr::BlendSpotSkipped("magpie", 0x23936501fe52dcc1)); // Stand_Table_Drink_03
    CHECK_FALSE(fr::BlendSpotSkipped("magpie", 0xd2a869b490161c03)); // Stand_Table_Drink_04
    CHECK(fr::BlendSpotSkips().size() == 24);

    // Every spot found: the skip list drops 1 in Bangkok, 1 in Mumbai and none in Isle of Sgail.
    for (const auto& [key, dropped] :
         {std::pair {"tiger", size_t {1}}, std::pair {"mongoose", size_t {1}}, std::pair {"magpie", size_t {0}}}) {
        const Found all = AllFound(key);
        const size_t without = fr::EligibleBlendSpots(key, all.Span(), {}).size();
        const size_t with = fr::EligibleBlendSpots(key, all.Span()).size();
        CHECK_MESSAGE(without - with == dropped, key);
    }
    const Found tiger = AllFound("tiger");
    CHECK(fr::EligibleBlendSpots("tiger", tiger.Span()).size() == 7); // of 8
    const Found mongoose = AllFound("mongoose");
    CHECK(fr::EligibleBlendSpots("mongoose", mongoose.Span()).size() == 22); // of 23
    const Found magpie = AllFound("magpie");
    CHECK(fr::EligibleBlendSpots("magpie", magpie.Span()).size() == 12); // of 12
}

TEST_CASE("blend start plan: no blend spots in a showdown") {
    CHECK(fr::BlendSpotsBarred(kMumbaiHot));
    CHECK(fr::BlendSpotsBarred("assembly:/_pro/scenes/missions/wet/scene_wet_hot_mahjong.entity"));
    CHECK_FALSE(fr::BlendSpotsBarred(kMumbaiMild));
    CHECK_FALSE(fr::BlendSpotsBarred(kHavenMild));

    const uint32_t n = *fr::BlendStartPoolSize("mongoose");
    constexpr int32_t kSeeds = 20000;

    SUBCASE("Chance: never a blend start, even at 100%") {
        for (int32_t seed = 1; seed <= 500; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiHot, kTaxi, 14, Chance(1.0));
            CHECK_FALSE(d.blend);
            CHECK_FALSE(d.spot);
            CHECK_FALSE(d.vanilla);
            CHECK(d.why == "showdown");
            CHECK(d.odds.share == 0.0);
        }
    }

    SUBCASE("Even: only Freelancer's starts, 1/N each") {
        std::vector<size_t> counts(n, 0);
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiHot, kTaxi, 14, Even());
            REQUIRE_FALSE(d.blend);
            REQUIRE(d.vanilla);
            REQUIRE(*d.vanilla < n);
            ++counts[*d.vanilla];
        }
        for (const size_t c : counts)
            CHECK(static_cast<double>(c) / kSeeds == doctest::Approx(1.0 / n).epsilon(0.1));

        const auto d = fr::DecideBlendStart(Seed(7), kMumbaiHot, kTaxi, 14, Even());
        CHECK(d.odds.share == 0.0);
        CHECK(d.odds.why.find("showdown") != std::string::npos);
    }

    SUBCASE("Even on an appended map variant: only the open starts") {
        const fr::VariantVanillaPool pool = fr::VariantVanillaStarts("mongoose", "illusions_of_grandeur");
        for (int32_t seed = 1; seed <= 2000; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiHot, kTaxi, 14, Even(), &pool);
            REQUIRE_FALSE(d.blend);
            REQUIRE(d.vanilla);
            CHECK(std::find(pool.open.begin(), pool.open.end(), *d.vanilla) != pool.open.end());
        }
        const auto chance = fr::DecideBlendStart(Seed(7), kMumbaiHot, kTaxi, 14, Chance(1.0), &pool);
        CHECK_FALSE(chance.blend);
        CHECK(chance.why == "showdown");
    }

    SUBCASE("mild missions are unchanged") {
        size_t blends = 0;
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto even = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, Even());
            blends += even.blend ? 1 : 0;
            CHECK(fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, Chance(1.0)).blend);
        }
        CHECK(static_cast<double>(blends) / kSeeds == doctest::Approx(14.0 / (14.0 + n)).epsilon(0.05));
    }
}

TEST_CASE("blend start plan: the skip list names table spots once") {
    std::set<std::pair<std::string_view, uint64_t>> seen;
    for (const fr::BlendSpotSkip& skip : fr::BlendSpotSkips()) {
        bool inTable = false;
        for (const fr::BlendSpot& spot : fr::BlendSpots())
            inTable = inTable || (spot.sceneKey == skip.sceneKey && spot.id == skip.id);
        CHECK_MESSAGE(inTable, skip.sceneKey);
        CHECK_MESSAGE(seen.insert({skip.sceneKey, skip.id}).second, skip.sceneKey);
        CHECK_FALSE(skip.why.empty());
        CHECK(fr::BlendSpotSkipped(skip.sceneKey, skip.id));
    }
    CHECK_FALSE(fr::BlendSpotSkipped("mongoose", 0));
}

TEST_CASE("blend start plan: the eligible spots") {
    // Mumbai's 23 spots are all the feature's: its 9 candidates of 2026-12-02 tested good in game that day.
    const std::vector<size_t> rows = FeatureRowsOf("mongoose");
    REQUIRE(rows.size() == 23);
    REQUIRE(RowsOf("mongoose").size() == 23);
    CHECK(std::equal(rows.begin(), rows.end(), RowsOf("mongoose").begin()));
    const Found all = AllFound("mongoose");

    SUBCASE("every spot found, no skips: the scene's rows") {
        CHECK(fr::EligibleBlendSpots("mongoose", all.Span(), {}) == rows);
        // Sgail keeps its Stand_Table_Drink spots: there is no briefcase filter.
        const Found sgail = AllFound("magpie");
        CHECK(fr::EligibleBlendSpots("magpie", sgail.Span(), {}) == FeatureRowsOf("magpie"));
        CHECK(FeatureRowsOf("magpie").size() == 12);
    }

    SUBCASE("a skipped spot is dropped and never picked") {
        const uint64_t skippedId = fr::BlendSpots()[rows[3]].id;
        const fr::BlendSpotSkip skips[] = {{"mongoose", skippedId, "test"}};
        const std::vector<size_t> eligible = fr::EligibleBlendSpots("mongoose", all.Span(), skips);
        CHECK(eligible.size() == rows.size() - 1);
        for (const size_t i : eligible)
            CHECK(fr::BlendSpots()[i].id != skippedId);

        for (int32_t seed = 1; seed <= 2000; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, eligible.size(), Chance(1.0));
            REQUIRE(d.blend);
            REQUIRE(d.spot);
            REQUIRE(*d.spot < eligible.size());
            CHECK(fr::BlendSpots()[eligible[*d.spot]].id != skippedId);
        }

        // A skip under another key does not drop it.
        const fr::BlendSpotSkip elsewhere[] = {{"tiger", skippedId, "test"}};
        CHECK(fr::EligibleBlendSpots("mongoose", all.Span(), elsewhere) == rows);
    }

    SUBCASE("a spot not found is dropped") {
        Found found(rows.size());
        found[0] = false;
        found[5] = false;
        const std::vector<size_t> eligible = fr::EligibleBlendSpots("mongoose", found.Span(), {});
        CHECK(eligible.size() == rows.size() - 2);
        CHECK(eligible.front() == rows[1]);

        // A short found span counts the rest as not found.
        const Found shortFound(3);
        CHECK(fr::EligibleBlendSpots("mongoose", shortFound.Span(), {}).size() == 3);
    }

    SUBCASE("none found, or every found spot skipped: M 0") {
        const Found none = AllFound("mongoose", false);
        CHECK(fr::EligibleBlendSpots("mongoose", none.Span(), {}).empty());

        Found two(rows.size(), false);
        two[2] = true;
        two[7] = true;
        const fr::BlendSpotSkip skips[] = {{"mongoose", fr::BlendSpots()[rows[2]].id, "test"},
                                           {"mongoose", fr::BlendSpots()[rows[7]].id, "test"}};
        CHECK(fr::EligibleBlendSpots("mongoose", two.Span(), skips).empty());
        CHECK(fr::EligibleBlendSpots("unknown", all.Span(), {}).empty());
    }
}

TEST_CASE("blend start plan: GuidKey is the FNV-1a hash of the formatted id") {
    const fr::Guid id = Id("719e22d9-4de1-4ab9-be77-fe45c9750fc1");
    CHECK(fr::GuidKey(id) == fr::Fnv1a64(fr::FormatGuid(id)));
    CHECK(fr::GuidKey(id) == 0x6761933aa0987e5dull);
    // WeaponRarityId is the same key, with its value unchanged.
    CHECK(fr::WeaponRarityId(id) == 0x6761933aa0987e5dull);
    CHECK(fr::WeaponRarityId(kTaxi) == fr::GuidKey(kTaxi));
}

TEST_CASE("blend start plan: the briefcase veto") {
    using fr::BriefcaseExpected;
    CHECK(fr::BlendBriefcaseVeto(BriefcaseExpected::Yes, false) == std::string("the spot can't take a briefcase"));
    CHECK(fr::BlendBriefcaseVeto(BriefcaseExpected::Unknown, false) == std::string("the spot can't take a briefcase"));
    CHECK_FALSE(fr::BlendBriefcaseVeto(BriefcaseExpected::No, false));
    CHECK_FALSE(fr::BlendBriefcaseVeto(BriefcaseExpected::No, true));
    CHECK_FALSE(fr::BlendBriefcaseVeto(BriefcaseExpected::Yes, true));
    CHECK_FALSE(fr::BlendBriefcaseVeto(BriefcaseExpected::Unknown, true));

    // Over the feature's spots (not the probe-only ones): exactly the five without the animated entry can be vetoed
    // (Haven's Meditate_Ground, Chongqing's LIP umbrella and Whittleton Creek's Kneel_Leaves_06 among them since the
    // in-game probes of 2026-12-02).
    // Sgail's three and Paris's one Stand_Table_Drink spots are not: their root's one entry,
    // EnterSafeZone_FrenchMartini, is the animated one.
    std::set<uint64_t> vetoable;
    for (const fr::BlendSpot& spot : fr::BlendSpots()) {
        if (fr::BlendGradeProbeOnly(spot.grade))
            continue;
        const std::optional<fr::BlendSpotPins> pins = fr::BlendSpotEntry(spot.name);
        REQUIRE_MESSAGE(pins.has_value(), std::string(spot.name));
        const bool animated = pins->animated != nullptr;
        if (fr::BlendBriefcaseVeto(BriefcaseExpected::Yes, animated))
            vetoable.insert(spot.id);
    }
    const std::set<uint64_t> five = {0xf8ad76c722e1f0dc, 0x18db2c984e7b2562, 0xaba9c61f9c3df057, 0x82c8187e7ee93a70,
                                     0xb6ae81582fa2a601};
    CHECK(vetoable == five);
}

TEST_CASE("blend start plan: Freelancer's own blend entrances") {
    // The entrances as the research and the logs write them.
    const std::pair<std::string_view, const char*> own[] = {
        {"tiger", "719e22d9-4de1-4ab9-be77-fe45c9750fc1"},     // Bangkok HeroSpawn_AtriumBar
        {"edgy", "16e5ab63-330f-48e5-8d7a-f3ff202f521b"},      // Berlin Start_Evergreen_Bar
        {"edgy", "22e52ffa-3c35-4cb4-94a7-2d493e14beb2"},      // Berlin Start_Evergreen_Biker_Rooftop
        {"ancestral", "7e17b82c-56a6-4c6c-9666-b4ae2a8c0ac3"}, // Dartmoor Start Evergreen_AlexaBalcony
        {"elegant", "3d4de881-48fb-4bb8-8121-e4fb2dcd182d"},   // Mendoza Start Evergreen_FermentationOverlook
        {"raccoon", "e0d0e391-a816-48c0-ad62-1fb944e108f4"},   // New York Start_WaitingHall
    };

    for (const auto& [key, entrance] : own) {
        CAPTURE(entrance);
        CHECK(fr::BlendStartPoolSize(key));
        CHECK(fr::IsFreelancerOwnBlendEntrance(key, Id(entrance)));
        const std::string_view otherKey = key == "tiger" ? "mongoose" : "tiger";
        CHECK_FALSE(fr::IsFreelancerOwnBlendEntrance(otherKey, Id(entrance)));
        // A vanilla start too (an even pick may give it).
        const std::vector<fr::VanillaStart> starts = fr::VanillaStartsOf(key);
        CHECK(std::any_of(starts.begin(), starts.end(),
                          [&](const fr::VanillaStart& start) { return start.entrance == entrance; }));
    }

    // Another entrance of the same map: Bangkok's seen default, Dartmoor's default suit start.
    CHECK_FALSE(fr::IsFreelancerOwnBlendEntrance("tiger", Id("9ddbd515-2519-4c16-98aa-0f87af5d8ef5")));
    CHECK_FALSE(fr::IsFreelancerOwnBlendEntrance("ancestral", Id("0aec817c-738e-4381-bbd4-a13b5d1c6730")));
    // Mendoza's Parking Lot is a suit start, not the override blend start.
    CHECK_FALSE(fr::IsFreelancerOwnBlendEntrance("elegant", Id("cef7b74a-bd2c-4ee9-94cd-4af5b4613556")));
}

TEST_CASE("blend start plan: the undo plan") {
    using fr::BlendUndoKind;

    SUBCASE("newest first") {
        fr::BlendUndoPlan plan;
        CHECK(plan.Empty());
        plan.Push({BlendUndoKind::BypassBytes, 0, "bypass 1"});
        plan.Push({BlendUndoKind::BypassBytes, 1, "bypass 2"});
        plan.Push({BlendUndoKind::Transform, 0, "orientation"});
        plan.Push({BlendUndoKind::Entrance, 0, "entrance"});
        CHECK_FALSE(plan.Empty());

        const auto order = plan.RestoreOrder();
        REQUIRE(order.size() == 4);
        CHECK(order[0].kind == BlendUndoKind::Entrance);
        CHECK(order[1].kind == BlendUndoKind::Transform);
        CHECK(order[2].kind == BlendUndoKind::BypassBytes);
        CHECK(order[2].slot == 1);
        CHECK(order[3].kind == BlendUndoKind::BypassBytes);
        CHECK(order[3].slot == 0);
    }

    SUBCASE("a partial unhook restores both, the second first") {
        fr::BlendUndoPlan plan;
        plan.Push({BlendUndoKind::BypassBytes, 0, "bypass 1 (cleared)"});
        plan.Push({BlendUndoKind::BypassBytes, 1, "bypass 2 (not cleared)"});
        const auto order = plan.RestoreOrder();
        REQUIRE(order.size() == 2);
        CHECK(order[0].slot == 1);
        CHECK(order[0].what == "bypass 2 (not cleared)");
        CHECK(order[1].slot == 0);
    }

    SUBCASE("an empty plan restores nothing") {
        const fr::BlendUndoPlan plan;
        CHECK(plan.Empty());
        CHECK(plan.RestoreOrder().empty());
    }
}

TEST_CASE("blend start plan: even picks over the four settings") {
    constexpr int32_t kSeeds = 21000;
    const uint32_t n = *fr::BlendStartPoolSize("mongoose");
    REQUIRE(n == 5);

    SUBCASE("both off: Freelancer's own start, no roll, no pick") {
        for (int32_t seed = 1; seed <= 200; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, {false, false, 0.35});
            CHECK_FALSE(d.blend);
            CHECK_FALSE(d.spot);
            CHECK_FALSE(d.vanilla);
            CHECK_FALSE(d.roll);
        }
    }

    SUBCASE("Start blended in alone: the chance, and never a vanilla pick") {
        size_t blends = 0;
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, Chance(0.35));
            CHECK_FALSE(d.vanilla);
            blends += d.blend ? 1 : 0;
        }
        CHECK(std::abs(static_cast<double>(blends) / kSeeds - 0.35) <= 0.015);
    }

    SUBCASE("Even starting locations alone: 1/N each over Freelancer's starts, never a blend") {
        std::vector<size_t> perStart(n, 0);
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, EvenNoBlend());
            CHECK_FALSE(d.blend);
            CHECK_FALSE(d.spot);
            REQUIRE(d.vanilla);
            REQUIRE(*d.vanilla < n);
            REQUIRE(d.roll);
            ++perStart[*d.vanilla];
        }
        for (const size_t count : perStart)
            CHECK(std::abs(static_cast<double>(count) / kSeeds - 1.0 / n) <= 0.015);

        // M plays no part.
        for (int32_t seed = 1; seed <= 200; ++seed)
            CHECK(fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 0, EvenNoBlend()).vanilla ==
                  fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 14, EvenNoBlend()).vanilla);
    }

    SUBCASE("both on: 1/(N+M) each over the starts and the spots") {
        constexpr size_t kM = 4;
        std::vector<size_t> perStart(n, 0);
        std::vector<size_t> perSpot(kM, 0);
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, kM, Even());
            REQUIRE(d.roll);
            CHECK(d.blend != d.vanilla.has_value());
            if (d.blend) {
                REQUIRE(d.spot);
                REQUIRE(*d.spot < kM);
                CHECK(*d.roll < d.odds.share);
                ++perSpot[*d.spot];
            }
            else {
                REQUIRE(*d.vanilla < n);
                CHECK(*d.roll >= d.odds.share - 1e-12);
                ++perStart[*d.vanilla];
            }
        }
        const double each = 1.0 / static_cast<double>(n + kM);
        for (const size_t count : perStart)
            CHECK(std::abs(static_cast<double>(count) / kSeeds - each) <= 0.015);
        for (const size_t count : perSpot)
            CHECK(std::abs(static_cast<double>(count) / kSeeds - each) <= 0.015);
    }

    SUBCASE("both on, no spots found: even over Freelancer's starts") {
        std::vector<size_t> perStart(n, 0);
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 0, Even());
            CHECK_FALSE(d.blend);
            REQUIRE(d.vanilla);
            ++perStart[*d.vanilla];
        }
        for (const size_t count : perStart)
            CHECK(std::abs(static_cast<double>(count) / kSeeds - 1.0 / n) <= 0.015);
    }
}

TEST_CASE("blend start plan: even picks are deterministic and need a known seed and a table row") {
    for (const fr::BlendStartSettings settings : {Even(), EvenNoBlend()}) {
        for (int32_t seed = 1; seed <= 300; ++seed) {
            const auto a = fr::DecideBlendStart(Seed(seed), kBangkokMild, kTaxi, 6, settings);
            const auto b = fr::DecideBlendStart(Seed(seed), kBangkokMild, kTaxi, 6, settings);
            CHECK(a.blend == b.blend);
            CHECK(a.spot == b.spot);
            CHECK(a.vanilla == b.vanilla);
            CHECK(a.roll == b.roll);
            CHECK(a.why == b.why);
        }

        const auto unknown = fr::DecideBlendStart(std::nullopt, kBangkokMild, kTaxi, 6, settings);
        CHECK_FALSE(unknown.blend);
        CHECK_FALSE(unknown.vanilla);
        CHECK(unknown.why == "seed unknown");

        const auto noRow = fr::DecideBlendStart(Seed(7), kNoRowMild, kTaxi, 2, settings);
        CHECK_FALSE(noRow.blend);
        CHECK_FALSE(noRow.vanilla);
        CHECK(noRow.why == "no start table row (map not surveyed)");
    }

    // A vanilla pick names its place among the N.
    const auto d = fr::DecideBlendStart(Seed(11), kBangkokMild, kTaxi, 6, EvenNoBlend());
    REQUIRE(d.vanilla);
    CHECK(d.why == "vanilla start " + std::to_string(*d.vanilla + 1) + " of 3");
    CHECK(fr::BlendStartModeName(fr::BlendStartMode::EvenNoBlend) == std::string("even over Freelancer's starts"));
}

namespace {

constexpr const char* kHokkaidoMild = "assembly:/_PRO/Scenes/Missions/Hokkaido/scene_snowcrane_mild_shogi.entity";
constexpr const char* kMendozaMild = "assembly:/_PRO/Scenes/Missions/Elegant/scene_elegant_mild_llama.entity";
constexpr const char* kBerlinMild = "assembly:/_PRO/Scenes/Missions/Edgy/scene_edgy_mild_fox.entity";
constexpr const char* kDartmoorMild = "assembly:/_PRO/Scenes/Missions/Ancestral/scene_ancestral_mild_bridge.entity";

const fr::Guid kKashmirian = Id("5e6a6e2c-ee2c-40a7-9de5-d7fb8fbd8dcd");
const fr::Guid kSpa = Id("85ef518f-0e94-4e5e-9fd2-66fb84d2d0bb");
const fr::Guid kDartmoorDefault = Id("0aec817c-738e-4381-bbd4-a13b5d1c6730");

// The names of the open starts.
std::vector<std::string> OpenNames(std::string_view key, const fr::VariantVanillaPool& pool) {
    const auto starts = fr::VanillaStartsOf(key, pool.option);
    std::vector<std::string> names;
    for (const size_t i : pool.open)
        names.emplace_back(starts.at(i).name);
    return names;
}

std::optional<fr::VanillaDropWhy> DropOf(std::string_view key, const fr::VariantVanillaPool& pool,
                                         std::string_view name) {
    const auto starts = fr::VanillaStartsOf(key, pool.option);
    for (const fr::VanillaDrop& drop : pool.dropped) {
        if (starts.at(drop.start).name == name)
            return drop.why;
    }
    return std::nullopt;
}

} // namespace

TEST_CASE("blend start plan: the vanilla starts open under a map variant") {
    SUBCASE("Illusions of Grandeur seals the chawl: HeroSpawn_Kashmirian is dropped") {
        const auto pool = fr::VariantVanillaStarts("mongoose", "illusions_of_grandeur");
        CHECK(pool.option == "illusions_of_grandeur");
        CHECK(OpenNames("mongoose", pool) == std::vector<std::string> {"HeroSpawn_Taxi", "HeroSpawn_OnTrain",
                                                                       "HeroSpawn_Slums_Skywalk", "HeroSpawn_Boat"});
        REQUIRE(pool.dropped.size() == 1);
        CHECK(DropOf("mongoose", pool, "HeroSpawn_Kashmirian") == fr::VanillaDropWhy::Sealed);
        CHECK(fr::VanillaDropsText("mongoose", pool.dropped) == "HeroSpawn_Kashmirian (sealed)");
    }

    SUBCASE("the Garden Show seals Evergreen_AlexaBalcony and deletes the scenario's four starts: none is open") {
        const auto pool = fr::VariantVanillaStarts("ancestral", "garden_show");
        CHECK(DropOf("ancestral", pool, "Start Evergreen_AlexaBalcony") == fr::VanillaDropWhy::Sealed);
        CHECK(DropOf("ancestral", pool, "Default start") == fr::VanillaDropWhy::Deleted);
        CHECK(DropOf("ancestral", pool, "Default start with secondary loops") == fr::VanillaDropWhy::Deleted);
        CHECK(pool.open.empty());
        CHECK(pool.dropped.size() == 5);
    }

    SUBCASE("the Snow Festival deletes HeroSpawn_Restaurant") {
        const auto pool = fr::VariantVanillaStarts("snowcrane", "snow_festival");
        CHECK(OpenNames("snowcrane", pool) == std::vector<std::string> {"HeroSpawn_Spa", "HeroSpawn_Morgue"});
        REQUIRE(pool.dropped.size() == 1);
        CHECK(DropOf("snowcrane", pool, "HeroSpawn_Restaurant") == fr::VanillaDropWhy::Deleted);
        CHECK(fr::VanillaDropsText("snowcrane", pool.dropped) == "HeroSpawn_Restaurant (deleted by the variant)");
    }

    SUBCASE("the Reflection deletes every Hokkaido start: none is open") {
        const auto pool = fr::VariantVanillaStarts("snowcrane", "reflection");
        CHECK(pool.open.empty());
        CHECK(pool.dropped.size() == 3);
    }

    SUBCASE("Mendoza under Envy: only Start Evergreen_FermentationOverlook") {
        const auto pool = fr::VariantVanillaStarts("elegant", "envy");
        CHECK(OpenNames("elegant", pool) == std::vector<std::string> {"Start Evergreen_FermentationOverlook"});
        CHECK(DropOf("elegant", pool, "Parking Lot") == fr::VanillaDropWhy::Deleted);
        CHECK(DropOf("elegant", pool, "Shrine") == fr::VanillaDropWhy::Deleted);
    }

    SUBCASE("Berlin under Lust: the bar and the rooftop") {
        const auto pool = fr::VariantVanillaStarts("edgy", "lust");
        CHECK(OpenNames("edgy", pool) ==
              std::vector<std::string> {"Start_Evergreen_Bar", "Start_Evergreen_Biker_Rooftop"});
    }

    SUBCASE("found: a start whose spawn is not in the loaded bricks is dropped; past the end counts as found") {
        Found found(2, true);
        found[1] = false; // HeroSpawn_OnTrain
        const auto pool = fr::VariantVanillaStarts("mongoose", "the_other_option", found.Span());
        CHECK(OpenNames("mongoose", pool) == std::vector<std::string> {"HeroSpawn_Taxi", "HeroSpawn_Kashmirian",
                                                                       "HeroSpawn_Slums_Skywalk", "HeroSpawn_Boat"});
        CHECK(DropOf("mongoose", pool, "HeroSpawn_OnTrain") == fr::VanillaDropWhy::NotFound);

        Found notFound(5, false);
        const auto none = fr::VariantVanillaStarts("mongoose", "illusions_of_grandeur", notFound.Span());
        CHECK(none.open.empty());
        CHECK(DropOf("mongoose", none, "HeroSpawn_Kashmirian") == fr::VanillaDropWhy::Sealed);
        CHECK(DropOf("mongoose", none, "HeroSpawn_Boat") == fr::VanillaDropWhy::NotFound);
    }

    SUBCASE("a sealed or deleted spawn of another option, or another map, stays open") {
        CHECK(fr::VariantVanillaStarts("mongoose", "snow_festival").open.size() == 5);
        CHECK(fr::VariantVanillaStarts("snowcrane", "illusions_of_grandeur").open.size() == 3);
        // gluttony deletes Chongqing's Rat_Entrance_Default, whose spawn id Ambrose's Dugong_Entrance_Default shares.
        CHECK(fr::VariantVanillaStarts("rocky", "gluttony").open.size() == 4);
        CHECK(fr::VariantVanillaStarts("wet", "gluttony").open.size() == 3);
    }

    SUBCASE("the starts decided fine stay open: the_splitter, the_prince and the_surgeons") {
        CHECK(fr::VariantVanillaStarts("wet", "the_splitter").dropped.empty());
        CHECK(fr::VariantVanillaStarts("costaltown", "the_prince").dropped.empty());
        CHECK(fr::VariantVanillaStarts("snowcrane", "the_surgeons").dropped.empty());
    }

    SUBCASE("every deleted-start row names a start of the pool table") {
        for (const fr::VariantDeletedStart& gone : fr::VariantDeletedStarts()) {
            const auto starts = fr::VanillaStartsOf(gone.sceneKey);
            const bool listed = std::any_of(starts.begin(), starts.end(), [&](const fr::VanillaStart& s) {
                return s.spawn == gone.spawn && s.name == gone.name;
            });
            CHECK_MESSAGE(listed, gone.option, " ", gone.name);
        }
    }
}

TEST_CASE("blend start plan: which map-variant loads get a Starting locations pick") {
    // No variant, or an appended one: the gate never skips (every mode goes on, over the open starts and the
    // allowed spots).
    CHECK_FALSE(fr::BlendStartVariantSkip("", false));
    CHECK_FALSE(fr::BlendStartVariantSkip("snow_festival", false));
    CHECK_FALSE(fr::BlendStartVariantSkip("illusions_of_grandeur", false));

    // A full version replaces the map: skipped, unless it has a start table of its own.
    CHECK(fr::BlendStartVariantSkip("reflection", true) == "map variant reflection (replaces the map)");
    CHECK(fr::BlendStartVariantSkip("landslide", true) == "map variant landslide (replaces the map)");
    CHECK_FALSE(fr::BlendStartVariantSkip("patientzero", true));

    for (const fr::FullVariant* full : fr::FullVariants()) {
        if (full->key != "patientzero")
            CHECK_MESSAGE(fr::BlendStartVariantSkip(full->key, true), full->key);
    }
}

TEST_CASE("blend start plan: the full Patient Zero's own starts") {
    constexpr int32_t kSeeds = 21000;
    const std::string option = fr::VariantOptionName("patientzero", true);
    const auto starts = fr::VanillaStartsOf("snowcrane", option);
    const auto pool = fr::VariantVanillaStarts("snowcrane", option);
    const std::vector<std::string> good {"HeroSpawn_Spa", "HeroSpawn_PatientRoom", "HeroSpawn_Restaurant",
                                         "HeroSpawn_Flu"};
    const fr::Guid ninja = Id("0e7dd303-c9bb-42cc-aca0-70499931d098");  // closed, not in the table
    const fr::Guid morgue = Id("bdc80464-31dd-440d-ad79-2767b923a0a4"); // closed, in the table
    const auto names = [&](const std::map<size_t, size_t>& perStart) {
        std::set<std::string> out;
        for (const auto& [start, count] : perStart)
            out.emplace(starts.at(start).name);
        return out;
    };
    const std::set<std::string> goodSet(good.begin(), good.end());

    SUBCASE("open: the four good ones; the morgue is sealed; the normal map and other variants keep the map's table") {
        CHECK(OpenNames("snowcrane", pool) == good);
        CHECK(DropOf("snowcrane", pool, "HeroSpawn_Morgue") == fr::VanillaDropWhy::Sealed);
        CHECK(fr::VanillaDropsText("snowcrane", pool.dropped, option) == "HeroSpawn_Morgue (sealed)");

        const auto hasFlu = [](const std::vector<fr::VanillaStart>& rows) {
            return std::any_of(rows.begin(), rows.end(),
                               [](const fr::VanillaStart& s) { return s.name == "HeroSpawn_Flu"; });
        };
        CHECK_FALSE(hasFlu(fr::VanillaStartsOf("snowcrane")));
        CHECK_FALSE(hasFlu(fr::VanillaStartsOf("snowcrane", "the_surgeons")));
        CHECK(fr::VanillaStartsOf("mongoose", option).empty());
    }

    SUBCASE("Even on: 1/4 each over the good starts, whatever was requested, the same pick on a restart") {
        for (const fr::Guid& requested : {ninja, morgue, kSpa}) {
            std::map<size_t, size_t> perStart;
            for (int32_t seed = 1; seed <= kSeeds; ++seed) {
                const auto d = fr::DecideBlendStart(Seed(seed), kHokkaidoMild, requested, 0, EvenNoBlend(), &pool);
                REQUIRE(d.vanilla);
                CHECK_FALSE(d.blend);
                ++perStart[*d.vanilla];
            }
            CHECK(names(perStart) == goodSet);
            for (const auto& [start, count] : perStart)
                CHECK(std::abs(static_cast<double>(count) / kSeeds - 0.25) <= 0.015);
        }
    }

    SUBCASE("Even off: an open requested start is kept, seed or no seed") {
        for (const size_t i : pool.open) {
            const fr::Guid requested = Id(std::string(starts[i].entrance).c_str());
            for (int32_t seed = 1; seed <= 50; ++seed) {
                const auto d = fr::DecideClosedStart(Seed(seed), kHokkaidoMild, requested, pool);
                CHECK_FALSE(d.vanilla);
                CHECK_FALSE(d.roll);
                CHECK_FALSE(d.blend);
            }
            CHECK_FALSE(fr::DecideClosedStart(std::nullopt, kHokkaidoMild, requested, pool).vanilla);
        }
    }

    SUBCASE("Even off: a closed requested start spreads evenly over the good ones, the same one on a restart") {
        for (const fr::Guid& requested : {ninja, morgue}) {
            std::map<size_t, size_t> perStart;
            for (int32_t seed = 1; seed <= kSeeds; ++seed) {
                const auto d = fr::DecideClosedStart(Seed(seed), kHokkaidoMild, requested, pool);
                REQUIRE(d.vanilla);
                CHECK_FALSE(d.blend);
                CHECK(d.vanilla == fr::DecideClosedStart(Seed(seed), kHokkaidoMild, requested, pool).vanilla);
                ++perStart[*d.vanilla];
            }
            CHECK(names(perStart) == goodSet);
            for (const auto& [start, count] : perStart)
                CHECK(std::abs(static_cast<double>(count) / kSeeds - 0.25) <= 0.015);
        }
    }

    SUBCASE("Even off: a good start missing from the bricks is never picked, and is closed when requested") {
        Found found(starts.size());
        found[0] = false; // HeroSpawn_Spa
        const auto three = fr::VariantVanillaStarts("snowcrane", option, found.Span());
        REQUIRE(three.open.size() == 3);
        CHECK(DropOf("snowcrane", three, "HeroSpawn_Spa") == fr::VanillaDropWhy::NotFound);
        std::map<size_t, size_t> perStart;
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideClosedStart(Seed(seed), kHokkaidoMild, kSpa, three);
            REQUIRE(d.vanilla);
            ++perStart[*d.vanilla];
        }
        CHECK(perStart.size() == 3);
        CHECK(perStart.count(0) == 0);
        for (const auto& [start, count] : perStart)
            CHECK(std::abs(static_cast<double>(count) / kSeeds - 1.0 / 3.0) <= 0.015);
    }

    SUBCASE("Even off: no pick for a closed start with no usable seed, or with nothing open") {
        CHECK_FALSE(fr::DecideClosedStart(std::nullopt, kHokkaidoMild, ninja, pool).vanilla);
        const Found none(starts.size(), false);
        const auto empty = fr::VariantVanillaStarts("snowcrane", option, none.Span());
        CHECK(empty.open.empty());
        CHECK_FALSE(fr::DecideClosedStart(Seed(5), kHokkaidoMild, ninja, empty).vanilla);
    }

    SUBCASE("the start blends to restore: each at a start of the table, with the no-animation entry") {
        const auto blends = fr::VariantStartBlendsOf(option);
        std::set<std::string> at;
        for (const fr::VariantStartBlend& blend : blends) {
            CHECK_MESSAGE(
                std::any_of(starts.begin(), starts.end(),
                            [&](const fr::VanillaStart& s) { return s.spawn == blend.spawn && s.name == blend.start; }),
                blend.start);
            const auto pins = fr::BlendSpotEntry(blend.name);
            REQUIRE(pins);
            CHECK(std::string(fr::BlendSpotEntryPin(*pins, fr::BlendEntry::NoAnim)) == "EnterSafeZoneNoAnim");
            at.emplace(blend.start);
        }
        CHECK(at == std::set<std::string> {"HeroSpawn_Morgue", "HeroSpawn_Spa"});
        CHECK(fr::VariantStartBlendsOf("").empty());
        CHECK(fr::VariantStartBlendsOf("the_surgeons").empty());
        CHECK(fr::VariantStartBlendsOf(fr::VariantOptionName("landslide", true)).empty());
    }
}

TEST_CASE("blend start plan: even picks on a map variant") {
    constexpr int32_t kSeeds = 21000;
    const auto pool = fr::VariantVanillaStarts("mongoose", "illusions_of_grandeur");
    REQUIRE(pool.open.size() == 4);

    SUBCASE("1/4 each over the open starts, never the sealed one, never a blend, with no spot allowed") {
        for (const fr::BlendStartSettings settings : {Even(), EvenNoBlend()}) {
            std::map<size_t, size_t> perStart;
            for (int32_t seed = 1; seed <= kSeeds; ++seed) {
                // EvenNoBlend ignores M; Even with M 0.
                const size_t m = settings.on ? 0 : 14;
                const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, m, settings, &pool);
                CHECK_FALSE(d.blend);
                CHECK_FALSE(d.spot);
                REQUIRE(d.vanilla);
                REQUIRE(d.roll);
                ++perStart[*d.vanilla];
            }
            REQUIRE(perStart.size() == 4);
            CHECK(perStart.count(2) == 0); // HeroSpawn_Kashmirian
            for (const auto& [start, count] : perStart)
                CHECK(std::abs(static_cast<double>(count) / kSeeds - 0.25) <= 0.015);
        }
    }

    SUBCASE("the odds line names the variant and the open count") {
        const auto d = fr::DecideBlendStart(Seed(3), kMumbaiMild, kTaxi, 0, EvenNoBlend(), &pool);
        CHECK(d.odds.why == "even over Freelancer's 4 starts open under illusions_of_grandeur, 1/4 each (Even "
                            "starting locations)");
        CHECK(d.odds.share == 0.0);

        const auto even = fr::DecideBlendStart(Seed(3), kMumbaiMild, kTaxi, 0, Even(), &pool);
        CHECK(even.odds.why == "no blend spot allowed under illusions_of_grandeur (M 0): even over Freelancer's 4 "
                               "starts open under it, 1/4 each (Even starting locations)");
        CHECK(even.vanilla == d.vanilla); // M 0: the same pick as EvenNoBlend
        CHECK(d.why.find(" of 4 open") != std::string::npos);

        const auto spots = fr::DecideBlendStart(Seed(3), kMumbaiMild, kTaxi, 10, Even(), &pool);
        CHECK(spots.odds.why == "10/(4+10) = 71% (Even starting locations under illusions_of_grandeur: N 4 open of "
                                "the start table's 5, M 10 allowed)");
        CHECK(spots.odds.share == doctest::Approx(10.0 / 14.0));
    }

    SUBCASE("deterministic: the same seed, scene and entrance give the same pick; the roll is the non-variant one") {
        for (int32_t seed = 1; seed <= 300; ++seed) {
            const auto a = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 0, EvenNoBlend(), &pool);
            const auto b = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 0, EvenNoBlend(), &pool);
            CHECK(a.vanilla == b.vanilla);
            CHECK(a.roll == b.roll);
            CHECK(a.why == b.why);
            CHECK(a.roll == fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 0, EvenNoBlend()).roll);
        }
    }

    SUBCASE("Illusions of Grandeur with HeroSpawn_Kashmirian requested: 1/4 each over the four open starts") {
        std::map<size_t, size_t> perStart;
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kKashmirian, 0, EvenNoBlend(), &pool);
            REQUIRE(d.vanilla);
            ++perStart[*d.vanilla];
        }
        REQUIRE(perStart.size() == 4);
        CHECK(perStart.count(2) == 0);
        for (const auto& [start, count] : perStart)
            CHECK(std::abs(static_cast<double>(count) / kSeeds - 0.25) <= 0.015);
    }

    SUBCASE("Mendoza under Envy, Parking Lot requested: FermentationOverlook only, never the closed request") {
        const auto envy = fr::VariantVanillaStarts("elegant", "envy");
        const fr::Guid parking = Id("cef7b74a-bd2c-4ee9-94cd-4af5b4613556");
        for (int32_t seed = 1; seed <= 300; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMendozaMild, parking, 0, EvenNoBlend(), &envy);
            REQUIRE(d.vanilla);
            CHECK(fr::VanillaStartsOf("elegant")[*d.vanilla].name == "Start Evergreen_FermentationOverlook");
        }
    }

    SUBCASE("Berlin under Lust, Start_Club_Entrance requested: 1/2 each over the bar and the rooftop") {
        const auto lust = fr::VariantVanillaStarts("edgy", "lust");
        const fr::Guid club = Id("0523519e-608e-49fd-bdda-3edc75fd1f77");
        std::map<size_t, size_t> perStart;
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kBerlinMild, club, 0, Even(), &lust);
            REQUIRE(d.vanilla);
            ++perStart[*d.vanilla];
        }
        REQUIRE(perStart.size() == 2);
        CHECK(perStart.count(0) == 1); // Start_Evergreen_Bar
        CHECK(perStart.count(1) == 1); // Start_Evergreen_Biker_Rooftop
        for (const auto& [start, count] : perStart)
            CHECK(std::abs(static_cast<double>(count) / kSeeds - 0.5) <= 0.015);
    }

    SUBCASE("nothing open, Chance, Off, an unknown seed, no table row") {
        const auto none = fr::VariantVanillaStarts("snowcrane", "reflection");
        const auto empty = fr::DecideBlendStart(Seed(5), kHokkaidoMild, kSpa, 0, EvenNoBlend(), &none);
        CHECK_FALSE(empty.vanilla);
        CHECK(empty.why ==
              "none of Freelancer's starts is open under reflection (47 starts where the map variant's start fix "
              "puts him)");

        // Chance with no spot allowed: no blend start, no roll.
        const auto chance = fr::DecideBlendStart(Seed(5), kMumbaiMild, kTaxi, 0, Chance(1.0), &pool);
        CHECK_FALSE(chance.blend);
        CHECK_FALSE(chance.vanilla);
        CHECK_FALSE(chance.roll);
        CHECK(chance.why == "map variant illusions_of_grandeur: no blend spot allowed under it (M 0)");

        // Even with neither an open start nor an allowed spot.
        const auto bare = fr::DecideBlendStart(Seed(5), kHokkaidoMild, kSpa, 0, Even(), &none);
        CHECK_FALSE(bare.vanilla);
        CHECK_FALSE(bare.blend);
        CHECK(bare.why == "none of Freelancer's starts is open under reflection and no blend spot is allowed under "
                          "it (47 starts where the map variant's start fix puts him)");

        const auto off = fr::DecideBlendStart(Seed(5), kMumbaiMild, kTaxi, 9, {false, false, 0.35}, &pool);
        CHECK_FALSE(off.vanilla);
        CHECK(off.why == "off");

        const auto unknown = fr::DecideBlendStart(std::nullopt, kMumbaiMild, kTaxi, 0, EvenNoBlend(), &pool);
        CHECK_FALSE(unknown.vanilla);
        CHECK(unknown.why == "seed unknown");

        const auto noRow = fr::DecideBlendStart(Seed(5), kNoRowMild, kTaxi, 0, EvenNoBlend(), &pool);
        CHECK_FALSE(noRow.vanilla);
        CHECK(noRow.why == "no start table row (map not surveyed)");
    }

    SUBCASE("Dartmoor under the Garden Show: no start is open, Freelancer's own start") {
        const auto garden = fr::VariantVanillaStarts("ancestral", "garden_show");
        const auto d = fr::DecideBlendStart(Seed(8), kDartmoorMild, kDartmoorDefault, 0, Even(), &garden);
        CHECK_FALSE(d.vanilla);
        CHECK_FALSE(d.blend);
    }
}

TEST_CASE("blend start plan: non-variant even picks are unchanged by the variant form") {
    // Null variant: the same pick and line as the five-argument call, for every setting.
    for (const fr::BlendStartSettings settings : {Even(), EvenNoBlend(), Chance(0.35)}) {
        for (int32_t seed = 1; seed <= 300; ++seed) {
            const auto a = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 4, settings);
            const auto b = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, 4, settings, nullptr);
            CHECK(a.vanilla == b.vanilla);
            CHECK(a.spot == b.spot);
            CHECK(a.roll == b.roll);
            CHECK(a.odds.why == b.odds.why);
        }
    }

    // The old odds line and pick: floor(u * N) over the whole table.
    const auto d = fr::DecideBlendStart(Seed(11), kMumbaiMild, kTaxi, 0, EvenNoBlend());
    REQUIRE(d.roll);
    CHECK(d.vanilla == static_cast<size_t>(std::floor(*d.roll * 5.0)));
    CHECK(d.odds.why == "even over Freelancer's 5 starts, 1/5 each (Even starting locations)");
}

namespace {

// The mild scene of each map with both blend spots and map variants (Variants.cpp's Maps()).
const std::map<std::string, std::string> kVariantMildScenes {
    {"costaltown", "assembly:/_PRO/Scenes/Missions/CoastalTown/scene_costaltown_mild_bingo.entity"},
    {"tiger", "assembly:/_pro/scenes/missions/Bangkok/scene_tiger_mild_sicbo.entity"},
    {"snowcrane", "assembly:/_PRO/Scenes/Missions/hokkaido/scene_snowcrane_mild_shogi.entity"},
    {"flamingo", "assembly:/_pro/scenes/missions/miami/scene_flamingo_mild_pinochle.entity"},
    {"hippo", "assembly:/_pro/scenes/missions/colombia/scene_hippo_mild_trompo.entity"},
    {"mongoose", "assembly:/_pro/scenes/missions/mumbai/scene_mongoose_mild_ludo.entity"},
    {"skunk", "assembly:/_pro/scenes/missions/skunk/scene_skunk_mild_solitaire.entity"},
    {"magpie", "assembly:/_pro/scenes/missions/theark/scene_magpie_mild_whist.entity"},
    {"ancestral", "assembly:/_pro/scenes/missions/ancestral/scene_ancestral_mild_bridge.entity"},
    {"elegant", "assembly:/_pro/scenes/missions/elegant/scene_elegant_mild_sapo.entity"},
    {"opulent", "assembly:/_pro/scenes/missions/opulent/mission_stingray/scene_opulent_mild_hilo.entity"},
    {"golden", "assembly:/_pro/scenes/missions/golden/mission_gecko/scene_golden_mild_chess.entity"},
    {"peacock", "assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity"},
    {"spider", "assembly:/_pro/scenes/missions/Marrakesh/scene_spider_mild_mancala.entity"},
    {"edgy", "assembly:/_pro/scenes/missions/edgy/mission_fox/scene_edgy_mild_meyer.entity"},
    {"wet", "assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity"},
};

// The scene key whose spots hold the setpiece id, or empty.
std::string KeyOfSpot(uint64_t id) {
    for (const fr::BlendSpot& spot : fr::BlendSpots()) {
        if (spot.id == id)
            return std::string(spot.sceneKey);
    }
    return {};
}

} // namespace

TEST_CASE("blend start plan: the blend spot table on map variants") {
    const auto rows = fr::BlendVariantSpots();
    REQUIRE_FALSE(rows.empty());
    std::set<std::pair<std::string, uint64_t>> seen;
    std::map<std::string, std::set<uint64_t>> perOption;

    for (const fr::BlendVariantSpot& row : rows) {
        INFO(row.option, " ", row.setpiece);
        // A known option, not the Reflection, not a full scene swap.
        CHECK(fr::FindVariantOption(row.option) != nullptr);
        CHECK(row.option != "reflection");
        for (const char* full : {"tod_ebola_night", "landslide", "lighting_copperhead", "the_bad_boy", "patient_zero",
                                 "the_entertainer", "the_mutiny"})
            CHECK(row.option != full);
        CHECK_FALSE(row.why.empty());
        // The why is the generator's: a kept row says "kept ...", a dropped row says why not.
        CHECK((row.allowed == row.why.starts_with("kept")));

        // The setpiece is one of BlendSpots.inc's, on a map that offers the option.
        const std::string key = KeyOfSpot(row.setpiece);
        REQUIRE_FALSE(key.empty());
        REQUIRE(kVariantMildScenes.count(key) == 1);
        const fr::VariantMap* map = fr::FindVariantMap(kVariantMildScenes.at(key));
        REQUIRE(map != nullptr);
        CHECK(std::any_of(map->options.begin(), map->options.end(),
                          [&](const fr::VariantOption* o) { return o->name == row.option; }));

        // One row per (option, spot).
        CHECK(seen.insert({std::string(row.option), row.setpiece}).second);
        perOption[std::string(row.option)].insert(row.setpiece);
    }

    // An option with rows has a row for every spot of its map the feature offers (probe-only spots added after the
    // audit, the 2026-12-02 candidates, have none: the probe passes them over on a variant).
    for (const auto& [option, ids] : perOption) {
        const std::string key = KeyOfSpot(*ids.begin());
        for (const size_t i : RowsOf(key)) {
            if (!fr::BlendGradeProbeOnly(fr::BlendSpots()[i].grade))
                CHECK_MESSAGE(ids.count(fr::BlendSpots()[i].id) == 1, option);
        }
    }

    // The research's strict-rule counts (summary.txt).
    const auto allowedOf = [&](std::string_view option) {
        return std::count_if(rows.begin(), rows.end(),
                             [&](const fr::BlendVariantSpot& r) { return r.option == option && r.allowed; });
    };
    CHECK(allowedOf("the_veteran") == 7);
    CHECK(allowedOf("garden_show") == 0);
    CHECK(allowedOf("reflection") == 0);
    // Paris, Marrakesh, Berlin and Chongqing (audited 2026-12-02): The Banker scripts Paris's Stand_Table_Drink
    // (DEBUG_ExitSafeZone); every other option keeps its map's spots, Gluttony's umbrella included.
    CHECK(allowedOf("the_banker") == 0);
    CHECK(allowedOf("the_forger") == 1);
    CHECK(allowedOf("the_fixer") == 2);
    CHECK(allowedOf("the_drop") == 1);
    CHECK(allowedOf("liability") == 1);
    CHECK(allowedOf("lust") == 1);
    CHECK(allowedOf("gluttony") == 1);
    // Miami and Dartmoor (audited again 2026-12-02, with their candidates): Miami's options keep all 12 spots.
    // Dartmoor's Lean_100CM b174b28577bd1952 (Clean since the sweep) is kept by Collector and Sloth, dropped by
    // the Garden Show (sealed), Harbinger (a guard 0.84 m away) and Procurers (an NPC in a trespassing area).
    CHECK(allowedOf("the_undying") == 12);
    CHECK(allowedOf("the_undying_returns") == 12);
    CHECK(allowedOf("a_silver_tongue") == 12);
    CHECK(allowedOf("collector") == 5);
    CHECK(allowedOf("sloth") == 5);
    CHECK(allowedOf("harbinger") == 3);
    CHECK(allowedOf("procurers") == 3);
    // Dubai, Santa Fortuna, Hokkaido and Mendoza (audited again 2026-12-02, with their candidates; Ambrose Island's
    // only option, The Mutiny, is a full scene swap). The Ascensionist moves Dubai's Read_Magazine 16add73827c3d6bf;
    // Santa Fortuna's DrinkBottleTipsy c14f26e7bbe14c50 gets a new NPC within 3 m under Revolutionary and Embrace of
    // the Serpent, Hokkaido's Yoga a5dc66ca4f1e5014 one under The Controller.
    CHECK(allowedOf("the_ascensionist") == 5);
    CHECK(allowedOf("revolutionary") == 7);
    CHECK(allowedOf("embrace_of_the_serpent") == 8);
    CHECK(allowedOf("snow_festival") == 6);
    CHECK(allowedOf("the_surgeons") == 6);
    CHECK(allowedOf("the_fugitive") == 6);
    CHECK(allowedOf("the_controller") == 5);
    CHECK(allowedOf("heartbreaker") == 7);
    CHECK(allowedOf("iconoclast") == 7);
    CHECK(allowedOf("envy") == 9);
    // Isle of Sgail, Whittleton Creek and Bangkok (audited again 2026-12-02, with their candidates). Bangkok's
    // DrinkWine a25c66c9487d67ad is dropped under The Ex-Dictator (deleted), The Food Critic, The Infiltrator, The
    // Source and The Veteran (a new NPC within 3 m); Whittleton Creek's Sit_Normal edbda306a30e947b under The Serial
    // Killer (scripted by it, a new NPC on it).
    CHECK(allowedOf("the_wizard") == 13);
    CHECK(allowedOf("appraiser") == 13);
    CHECK(allowedOf("stowaway") == 12);
    CHECK(allowedOf("a_bitter_pill") == 8);
    CHECK(allowedOf("serial_killer") == 7);
    CHECK(allowedOf("the_warlord") == 10);
    CHECK(allowedOf("the_food_critic") == 9);
    CHECK(allowedOf("the_infiltrator") == 9);
    CHECK(allowedOf("the_ex_dictator") == 7);
    CHECK(allowedOf("the_source") == 7);
    // Sapienza and Mumbai (audited again 2026-12-02, with their candidates). The Prince drops Sapienza's Read
    // Newspaper10 2834326f948a3c13 (a new NPC within 3 m), Sit_Wait 6f62c87054ded1d8 and Stand_Pray03, _02 and _01 (a
    // new NPC in a trespassing area); The Twin its Read Newspaper daa4d35be2ff1459 (a new NPC within 3 m). Illusions of
    // Grandeur keeps all nine of Mumbai's.
    CHECK(allowedOf("illusions_of_grandeur") == 19);
    CHECK(allowedOf("the_congressman") == 20);
    CHECK(allowedOf("the_deceivers") == 19);
    CHECK(allowedOf("the_enforcer") == 20);
    CHECK(allowedOf("the_guru") == 19);
    CHECK(allowedOf("the_prince") == 14);
    CHECK(allowedOf("the_twin") == 18);
    CHECK(allowedOf("the_wildcard") == 19);
}

TEST_CASE("blend start plan: FindBlendVariantSpot") {
    const fr::BlendVariantSpot* sealed = fr::FindBlendVariantSpot("illusions_of_grandeur", 0x843fdbc3403d8d22ULL);
    REQUIRE(sealed != nullptr);
    CHECK_FALSE(sealed->allowed);
    CHECK(sealed->why.find("sealed") != std::string_view::npos);

    const fr::BlendVariantSpot* kept = fr::FindBlendVariantSpot("illusions_of_grandeur", 0x0f5f6873ac219970ULL);
    REQUIRE(kept != nullptr);
    CHECK(kept->allowed);

    const fr::BlendVariantSpot* guru = fr::FindBlendVariantSpot("the_guru", 0x66a9bcdbade1dc01ULL);
    REQUIRE(guru != nullptr);
    CHECK_FALSE(guru->allowed);
    CHECK(guru->why.find("1.58 m") != std::string_view::npos);
    CHECK(guru->why.find("Catherine D. Feller") != std::string_view::npos);
    // The same spot under another Sapienza option is kept.
    CHECK(fr::FindBlendVariantSpot("the_congressman", 0x66a9bcdbade1dc01ULL)->allowed);

    // No row: the Reflection, an unknown option, a spot of another map.
    CHECK(fr::FindBlendVariantSpot("reflection", 0xecae06be807807beULL) == nullptr);
    CHECK(fr::FindBlendVariantSpot("no_such_option", 0x0f5f6873ac219970ULL) == nullptr);
    CHECK(fr::FindBlendVariantSpot("the_guru", 0x0f5f6873ac219970ULL) == nullptr);

    // A custom table.
    const fr::BlendVariantSpot custom[] = {{"opt", 7, true, "kept"}};
    CHECK(fr::FindBlendVariantSpot("opt", 7, custom) == &custom[0]);
    CHECK(fr::FindBlendVariantSpot("opt", 8, custom) == nullptr);
}

TEST_CASE("blend start plan: the eligible spots on a map variant") {
    const std::vector<size_t> rows = RowsOf("mongoose");
    const Found all = AllFound("mongoose");

    SUBCASE("no option: unchanged, for every scene key") {
        std::set<std::string> keys;
        for (const fr::BlendSpot& spot : fr::BlendSpots())
            keys.emplace(spot.sceneKey);
        for (const std::string& key : keys) {
            const Found found = AllFound(key);
            CHECK(fr::EligibleBlendSpots(key, found.Span()) ==
                  fr::EligibleBlendSpots(key, found.Span(), fr::BlendSpotSkips(), ""));
        }
    }

    SUBCASE("Illusions of Grandeur: the 19 allowed spots, never a dropped one") {
        const auto eligible = fr::EligibleBlendSpots("mongoose", all.Span(), {}, "illusions_of_grandeur");
        CHECK(eligible.size() == 19);
        for (const size_t i : eligible) {
            const fr::BlendVariantSpot* row = fr::FindBlendVariantSpot("illusions_of_grandeur", fr::BlendSpots()[i].id);
            REQUIRE(row != nullptr);
            CHECK(row->allowed);
        }
        CHECK(std::is_sorted(eligible.begin(), eligible.end()));
    }

    SUBCASE("not found and skipped still drop an allowed spot") {
        Found found(rows.size());
        found[1] = false;                                      // 0f5f6873ac219970, allowed
        const uint64_t skipped = fr::BlendSpots()[rows[2]].id; // 1b9edb7cd1de322d, allowed
        const fr::BlendSpotSkip skips[] = {{"mongoose", skipped, "test"}};
        CHECK(fr::EligibleBlendSpots("mongoose", found.Span(), skips, "illusions_of_grandeur").size() == 17);
    }

    SUBCASE(
        "an option's rows decide M: 0 under the Reflection and an unknown option; Haven's herbalist_party audited") {
        const Found hokkaido = AllFound("snowcrane");
        CHECK(fr::EligibleBlendSpots("snowcrane", hokkaido.Span(), {}, "reflection").empty());
        CHECK(fr::EligibleBlendSpots("snowcrane", hokkaido.Span(), {}, "snow_festival").size() == 6);
        CHECK(fr::EligibleBlendSpots("mongoose", all.Span(), {}, "no_such_option").empty());
        const Found haven = AllFound("opulent");
        CHECK(fr::EligibleBlendSpots("opulent", haven.Span(), {}, "herbalist_party").size() == 4); // audited now
        // The Garden Show drops both Dartmoor spots.
        const Found dartmoor = AllFound("ancestral");
        CHECK(fr::EligibleBlendSpots("ancestral", dartmoor.Span(), {}, "garden_show").empty());
    }

    SUBCASE("a custom table") {
        const uint64_t id = fr::BlendSpots()[rows[4]].id;
        const fr::BlendVariantSpot custom[] = {{"opt", id, true, "kept"},
                                               {"opt", fr::BlendSpots()[rows[5]].id, false, "test"}};
        CHECK(fr::EligibleBlendSpots("mongoose", all.Span(), {}, "opt", custom) == std::vector<size_t> {rows[4]});
    }

    SUBCASE("the dropped spots, for the log") {
        // The 4 dropped spots in BlendSpots.inc's order, each with its row's why.
        const std::pair<const char*, uint64_t> drops[] = {
            {"Setpiece_Hips_Sit_Read Newspaper 0697635c20aa1634", 0x0697635c20aa1634ULL},
            {"Setpiece_LIP_Roleplay_Lean_01 49bf2de9ae7115e6", 0x49bf2de9ae7115e6ULL},
            {"Setpiece_LIP_Roleplay_Lean efd4628d18f08668", 0xefd4628d18f08668ULL},
            {"Setpiece_LIP_Roleplay_Lean_02 843fdbc3403d8d22", 0x843fdbc3403d8d22ULL}};
        std::string expected;
        for (const auto& [label, id] : drops) {
            const fr::BlendVariantSpot* row = fr::FindBlendVariantSpot("illusions_of_grandeur", id);
            REQUIRE(row != nullptr);
            CHECK_FALSE(row->allowed);
            expected += (expected.empty() ? "" : ", ") + std::string(label) + " (" + std::string(row->why) + ")";
        }
        CHECK(fr::BlendVariantDropsText("mongoose", "illusions_of_grandeur") == expected);
        CHECK(fr::BlendVariantDropsText("costaltown", "the_enforcer").empty());
        CHECK(fr::BlendVariantDropsText("mongoose", "").empty());
        CHECK(
            fr::BlendVariantDropsText("snowcrane", "reflection") ==
            "Setpiece_Hips_Lie_Morgue_Table_A_00 ecae06be807807be (no row under reflection (excluded or not audited)), "
            "Setpiece_LIP_Roleplay_Lean_01 30d7ea3c347b8095 (no row under reflection (excluded or not audited)), "
            "Setpiece_Hips_Lie_Morgue_Table_B 0ca98a8e6f3f5e06 (no row under reflection (excluded or not audited)), "
            "Setpiece_Hips_Stand_Pray 610a2f7365e6fa7e (no row under reflection (excluded or not audited)), "
            "Setpiece_Hokaido_HIPS_Yoga a5dc66ca4f1e5014 (no row under reflection (excluded or not audited)), "
            "Setpiece_LIP_Roleplay_Lean 651e0e37b07f6262 (no row under reflection (excluded or not audited))");
    }
}

TEST_CASE("blend start plan: spots on a map variant") {
    constexpr int32_t kSeeds = 28000;
    const auto pool = fr::VariantVanillaStarts("mongoose", "illusions_of_grandeur");
    const Found all = AllFound("mongoose");
    const size_t m = fr::EligibleBlendSpots("mongoose", all.Span(), {}, "illusions_of_grandeur").size();
    REQUIRE(pool.open.size() == 4);
    REQUIRE(m == 19);

    SUBCASE("Even on Illusions of Grandeur: 1/23 each over the 19 allowed spots and the 4 open starts") {
        std::map<size_t, size_t> perSpot;
        std::map<size_t, size_t> perStart;
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, m, Even(), &pool);
            REQUIRE(d.roll);
            REQUIRE(d.blend != d.vanilla.has_value());
            if (d.blend) {
                REQUIRE(d.spot);
                REQUIRE(*d.spot < m);
                ++perSpot[*d.spot];
            }
            else {
                ++perStart[*d.vanilla];
            }
        }
        REQUIRE(perSpot.size() == 19);
        REQUIRE(perStart.size() == 4);
        CHECK(perStart.count(2) == 0); // HeroSpawn_Kashmirian, sealed
        for (const auto& [spot, count] : perSpot)
            CHECK(std::abs(static_cast<double>(count) / kSeeds - 1.0 / 23.0) <= 0.01);
        for (const auto& [start, count] : perStart)
            CHECK(std::abs(static_cast<double>(count) / kSeeds - 1.0 / 23.0) <= 0.01);
    }

    SUBCASE("EvenNoBlend ignores the spots") {
        for (int32_t seed = 1; seed <= 300; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, m, EvenNoBlend(), &pool);
            CHECK_FALSE(d.blend);
            CHECK(d.vanilla);
        }
    }

    SUBCASE("Chance on a variant: the chance over the allowed spots, the non-variant rolls") {
        size_t blends = 0;
        for (int32_t seed = 1; seed <= kSeeds; ++seed) {
            const auto d = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, m, Chance(0.35), &pool);
            const auto plain = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, m, Chance(0.35));
            REQUIRE(d.roll);
            CHECK(d.roll == plain.roll);
            CHECK(d.blend == plain.blend);
            CHECK(d.spot == plain.spot);
            CHECK_FALSE(d.vanilla);
            if (d.blend) {
                REQUIRE(*d.spot < m);
                ++blends;
            }
        }
        CHECK(std::abs(static_cast<double>(blends) / kSeeds - 0.35) <= 0.015);

        const auto d = fr::DecideBlendStart(Seed(3), kMumbaiMild, kTaxi, m, Chance(0.35), &pool);
        CHECK(d.odds.why == "chance 35% (Start blended in, M 19 allowed under illusions_of_grandeur)");
        CHECK(d.odds.share == doctest::Approx(0.35));

        const auto unknown = fr::DecideBlendStart(std::nullopt, kMumbaiMild, kTaxi, m, Chance(1.0), &pool);
        CHECK_FALSE(unknown.blend);
        CHECK(unknown.why == "seed unknown");

        const auto zero = fr::DecideBlendStart(Seed(3), kMumbaiMild, kTaxi, m, Chance(0.0), &pool);
        CHECK_FALSE(zero.blend);
        CHECK(zero.roll);
    }

    SUBCASE("the Reflection: M 0, so Chance gives no blend start and Even none of the spots") {
        const auto reflection = fr::VariantVanillaStarts("snowcrane", "reflection");
        const Found hokkaido = AllFound("snowcrane");
        const size_t none = fr::EligibleBlendSpots("snowcrane", hokkaido.Span(), {}, "reflection").size();
        CHECK(none == 0);
        const auto chance = fr::DecideBlendStart(Seed(9), kHokkaidoMild, kSpa, none, Chance(1.0), &reflection);
        CHECK_FALSE(chance.blend);
        CHECK(chance.why == "map variant reflection: no blend spot allowed under it (M 0)");
    }

    SUBCASE("deterministic") {
        for (int32_t seed = 1; seed <= 300; ++seed) {
            for (const fr::BlendStartSettings settings : {Even(), Chance(0.5)}) {
                const auto a = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, m, settings, &pool);
                const auto b = fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, m, settings, &pool);
                CHECK(a.blend == b.blend);
                CHECK(a.spot == b.spot);
                CHECK(a.vanilla == b.vanilla);
                CHECK(a.roll == b.roll);
                CHECK(a.why == b.why);
            }
            // The Even roll is the non-variant one.
            CHECK(fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, m, Even(), &pool).roll ==
                  fr::DecideBlendStart(Seed(seed), kMumbaiMild, kTaxi, m, Even()).roll);
        }
    }
}

TEST_CASE("blend start plan: the blend carrier after a variant's start fix re-pointed a spawn") {
    // The start fix ran first: spawn 2 (the variant's default) now answers the requested entrance, and the sealed
    // spawn 0 took spawn 2's old entrance.
    const fr::Guid requested = kTaxi;
    const fr::Guid old = kOther;
    const fr::Guid third = Id("22222222-3333-4444-5555-666666666666");
    std::vector<fr::CarrierFacts> spawns(3);
    for (size_t i = 0; i < spawns.size(); ++i) {
        spawns[i].id = 100 + i;
        spawns[i].orientation = true;
        spawns[i].directors = 1; // the same tier: directors without a sequence
    }
    spawns[0].entrance = old;
    spawns[1].entrance = third;
    spawns[2].entrance = requested;
    const auto answering = [&](const std::vector<std::optional<fr::Guid>>& entrances) {
        return std::count(entrances.begin(), entrances.end(), std::optional<fr::Guid>(requested));
    };

    SUBCASE("within a tier, the re-pointed spawn carries: no swap, still exactly one answering") {
        const fr::CarrierChoice choice = fr::ChooseBlendCarrier(spawns, requested, {});
        REQUIRE(choice.spawn);
        CHECK(*choice.spawn == 2);
        std::vector<std::optional<fr::Guid>> entrances {old, third, requested};
        CHECK(fr::PlanCarrierSwap(entrances, 2, requested).empty());
        CHECK(answering(entrances) == 1);
    }

    SUBCASE("a better tier wins; the swap leaves exactly one spawn answering") {
        spawns[1].directors = 0; // bare
        const fr::CarrierChoice choice = fr::ChooseBlendCarrier(spawns, requested, {});
        REQUIRE(choice.spawn);
        CHECK(*choice.spawn == 1);
        std::vector<std::optional<fr::Guid>> entrances {old, third, requested};
        for (const fr::EntranceWrite& write : fr::PlanCarrierSwap(entrances, 1, requested))
            entrances[write.spawn] = write.entrance;
        CHECK(answering(entrances) == 1);
        CHECK(entrances[1] == requested);
        CHECK(entrances[2] == third);
    }
}

TEST_CASE("blend start plan: the vanilla carrier") {
    const fr::Guid picked = Id("aaaaaaaa-0000-0000-0000-000000000001");
    const fr::Guid requested = Id("aaaaaaaa-0000-0000-0000-000000000002");
    const fr::Guid other = Id("aaaaaaaa-0000-0000-0000-000000000003");
    constexpr uint64_t kTable = 0x1234;

    SUBCASE("by id, even when another spawn answers the picked entrance first") {
        const std::vector<fr::VanillaSpawnFacts> spawns {{0x99, picked, false}, {kTable, picked, false}};
        const auto c = fr::ChooseVanillaCarrier(spawns, kTable, picked, requested);
        CHECK(c.spawn == size_t {1});
        CHECK(c.how == fr::VanillaCarrierHow::ById);
        CHECK_FALSE(c.answersRequested);
    }

    SUBCASE("a table-id spawn answering neither entrance (another brick's: ids are shared) is not taken") {
        const std::vector<fr::VanillaSpawnFacts> spawns {
            {kTable, other, false}, {0x99, picked, true}, {0x9a, picked, false}};
        const auto c = fr::ChooseVanillaCarrier(spawns, kTable, picked, requested);
        CHECK(c.spawn == size_t {2});
        CHECK(c.how == fr::VanillaCarrierHow::ByEntrance);

        // No unsealed spawn answers the picked entrance either: none.
        const std::vector<fr::VanillaSpawnFacts> alone {{kTable, other, false}, {0x99, picked, true}};
        CHECK_FALSE(fr::ChooseVanillaCarrier(alone, kTable, picked, requested).spawn);
    }

    SUBCASE("of two table-id spawns, the one answering the picked entrance") {
        const std::vector<fr::VanillaSpawnFacts> spawns {{kTable, other, false}, {kTable, picked, false}};
        const auto c = fr::ChooseVanillaCarrier(spawns, kTable, picked, requested);
        CHECK(c.spawn == size_t {1});
        CHECK(c.how == fr::VanillaCarrierHow::ById);
    }

    SUBCASE("of two table-id spawns, the picked-answering one wins over a requested-answering one listed first") {
        const std::vector<fr::VanillaSpawnFacts> spawns {{kTable, requested, false}, {kTable, picked, false}};
        const auto c = fr::ChooseVanillaCarrier(spawns, kTable, picked, requested);
        CHECK(c.spawn == size_t {1});
        CHECK(c.how == fr::VanillaCarrierHow::ById);
        CHECK_FALSE(c.answersRequested);
    }

    SUBCASE("the table's spawn answers the requested entrance already: nothing to write") {
        const std::vector<fr::VanillaSpawnFacts> spawns {{kTable, other, false}, {kTable, requested, false}};
        const auto c = fr::ChooseVanillaCarrier(spawns, kTable, picked, requested);
        CHECK(c.spawn == size_t {1});
        CHECK(c.answersRequested);
    }

    SUBCASE("the id not found: the first unsealed spawn answering the picked entrance") {
        const std::vector<fr::VanillaSpawnFacts> spawns {
            {0x98, other, false}, {0x99, picked, true}, {0x9a, picked, false}};
        const auto c = fr::ChooseVanillaCarrier(spawns, kTable, picked, requested);
        CHECK(c.spawn == size_t {2});
        CHECK(c.how == fr::VanillaCarrierHow::ByEntrance);
    }

    SUBCASE("a sealed table spawn never carries, and no entrance search follows") {
        const std::vector<fr::VanillaSpawnFacts> spawns {{kTable, picked, true}, {0x9a, picked, false}};
        const auto c = fr::ChooseVanillaCarrier(spawns, kTable, picked, requested);
        CHECK_FALSE(c.spawn);
        CHECK(c.how == fr::VanillaCarrierHow::None);
        CHECK(c.sealedById);
    }

    SUBCASE("none") {
        const std::vector<fr::VanillaSpawnFacts> spawns {{0x98, other, false}, {0x99, std::nullopt, false}};
        const auto c = fr::ChooseVanillaCarrier(spawns, kTable, picked, requested);
        CHECK_FALSE(c.spawn);
        CHECK_FALSE(c.sealedById);
    }
}
