#include "doctest.h"

#include "FullVariant.h"
#include "Guid.h"
#include "HeroStart.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace {

fr::Guid Id(const char* text) {
    return *fr::ParseGuid(text);
}

const char* const kRestaurant = "be6045fd-26ab-4a3b-a6ce-b1ccdf405d09"; // agencymarkup_snowcrane, deleted by mamushi
const char* const kMamushi = "aca2b971-d13e-4291-9a4d-c48605ad5566";    // scenario_mamushi's own, default
const char* const kMorgue = "bdc80464-31dd-440d-ad79-2767b923a0a4";
const char* const kPatientRoom = "a786fc74-b379-41f4-a4ac-ce970ee88b2c";

// Hokkaido mild under snow_festival, as the bricks have it: snowcrane's other
// spawns (one of them a default too), and HeroSpawn_Mamushi on the
// Restaurant's spot. Mamushi's position is the brick's; the other two are
// made up.
std::vector<fr::HeroSpawnFacts> SnowFestivalSpawns() {
    return {
        {Id(kMorgue), false, fr::StartPoint {-30.0f, 60.0f, -10.0f}, false},
        {Id(kPatientRoom), true, fr::StartPoint {20.0f, -80.0f, 5.0f}, false},
        {Id(kMamushi), true, fr::StartPoint {-117.0f, 34.79f, -0.47f}, true},
    };
}

} // namespace

TEST_CASE("hero start: snow_festival's deleted Restaurant start is taken over by HeroSpawn_Mamushi") {
    const auto spawns = SnowFestivalSpawns();
    const fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kRestaurant));

    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 2);
    CHECK(decision.why == fr::RepointWhy::SameSpot);
    CHECK(decision.matches == 0);
}

TEST_CASE("hero start: without positions, the variant's default spawn is re-pointed") {
    auto spawns = SnowFestivalSpawns();

    for (fr::HeroSpawnFacts& spawn : spawns)
        spawn.where.reset();

    const fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kRestaurant));
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 2);
    CHECK(decision.why == fr::RepointWhy::VariantDefault);
}

TEST_CASE("hero start: a spawn answering the entrance is left alone") {
    const auto spawns = SnowFestivalSpawns();
    const fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kMorgue));

    CHECK(decision.action == fr::StartAction::Matched);
    CHECK(decision.spawn == 0);
    CHECK(decision.matches == 1);
}

TEST_CASE("hero start: no requested entrance, nothing to do") {
    const auto spawns = SnowFestivalSpawns();

    CHECK(fr::DecideHeroStart(spawns, std::nullopt).action == fr::StartAction::NoRequest);
    CHECK(fr::DecideHeroStart(spawns, fr::Guid {}).action == fr::StartAction::NoRequest);
}

TEST_CASE("hero start: an unknown entrance falls to the variant's default, then the scene's, then any spawn") {
    const fr::Guid other = Id("11111111-2222-3333-4444-555555555555");
    auto spawns = SnowFestivalSpawns();

    // Not a known deleted spawn: no same-spot rule, even though Mamushi stands there.
    fr::StartDecision decision = fr::DecideHeroStart(spawns, other);
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 2);
    CHECK(decision.why == fr::RepointWhy::VariantDefault);

    spawns[2].isDefault = false;
    decision = fr::DecideHeroStart(spawns, other);
    CHECK(decision.spawn == 1);
    CHECK(decision.why == fr::RepointWhy::SceneDefault);

    spawns[1].isDefault = false;
    decision = fr::DecideHeroStart(spawns, other);
    CHECK(decision.spawn == 2); // the variant's own first
    CHECK(decision.why == fr::RepointWhy::AnySpawn);
}

TEST_CASE("hero start: a spawn whose entrance id was not read is never re-pointed") {
    std::vector<fr::HeroSpawnFacts> spawns {
        {std::nullopt, true, fr::StartPoint {-117.0f, 34.79f, -0.47f}, true},
        {Id(kMorgue), false, std::nullopt, false},
    };

    fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kRestaurant));
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 1);
    CHECK(decision.why == fr::RepointWhy::AnySpawn);

    spawns.pop_back();
    CHECK(fr::DecideHeroStart(spawns, Id(kRestaurant)).action == fr::StartAction::NoSpawn);
    CHECK(fr::DecideHeroStart({}, Id(kRestaurant)).action == fr::StartAction::NoSpawn);
}

TEST_CASE("hero start: the same-spot rule takes the nearest spawn within kSameSpotMeters only") {
    std::vector<fr::HeroSpawnFacts> spawns {
        {Id(kMorgue), true, fr::StartPoint {-117.0f, 34.79f + 5.0f, -0.47f}, true},        // 5 m off: too far
        {Id(kPatientRoom), false, fr::StartPoint {-117.0f, 34.79f + 2.0f, -0.47f}, false}, // 2 m
        {Id(kMamushi), false, fr::StartPoint {-117.0f, 34.79f + 1.0f, -0.47f}, false},     // 1 m: nearest
    };

    fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kRestaurant));
    CHECK(decision.spawn == 2);
    CHECK(decision.why == fr::RepointWhy::SameSpot);

    spawns.pop_back();
    spawns.pop_back();
    decision = fr::DecideHeroStart(spawns, Id(kRestaurant));
    CHECK(decision.spawn == 0);
    CHECK(decision.why == fr::RepointWhy::VariantDefault);
}

TEST_CASE("hero start: the known deleted spawns parse and the texts are plain") {
    for (const fr::DeletedSpawn& spawn : fr::KnownDeletedSpawns())
        CHECK(fr::ParseGuid(spawn.entrance).has_value());

    CHECK(fr::RepointWhyText(fr::RepointWhy::SameSpot) == "it stands where the deleted spawn stood");
    CHECK(fr::RepointWhyText(fr::RepointWhy::VariantDefault) == "the map variant's default spawn");
}

TEST_CASE("hero start: nearest spawn to 47 skips spawns without a position") {
    const std::vector<std::optional<fr::StartPoint>> points {std::nullopt, fr::StartPoint {0.0f, 0.0f, 0.0f},
                                                             fr::StartPoint {-117.0f, 34.79f, -0.47f}};

    // The broken start: 47 left at location.brick's Agent47_Default, in the sky.
    const auto sky = fr::NearestSpawn(points, fr::StartPoint {-107.6f, -38.6f, 174.2f});
    REQUIRE(sky);
    CHECK(sky->index == 2);
    CHECK(sky->distance > fr::kHeroFarMeters);

    const auto ok = fr::NearestSpawn(points, fr::StartPoint {-116.5f, 35.0f, -0.47f});
    REQUIRE(ok);
    CHECK(ok->index == 2);
    CHECK(ok->distance < 1.0);

    CHECK_FALSE(fr::NearestSpawn(std::vector<std::optional<fr::StartPoint>> {std::nullopt}, {}).has_value());
}

TEST_CASE("hero start: reflection's lone HeroSpawn_Bellini takes the requested entrance") {
    // scenario_bellini deletes all of agencymarkup_snowcrane's spawns
    // (HeroSpawns_Snowcrane) and keeps its own, default, in the Mirror World
    // (Wolverine_DreamFloor_Mirror at z -179.25), where 47 is meant to start.
    const char* const kBellini = "6ad6d556-60dd-4d0b-8d8c-9c64f6265910";
    const std::vector<fr::HeroSpawnFacts> spawns {
        {Id(kBellini), true, fr::StartPoint {0.35f, 4.78f, -179.10f}, true},
    };

    const fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kRestaurant));
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 0);
    CHECK(decision.why == fr::RepointWhy::VariantDefault); // not on the Restaurant's spot

    CHECK(fr::DecideHeroStart(spawns, Id(kBellini)).action == fr::StartAction::Matched);
}

TEST_CASE("hero start: a spawn's position is its own, else its first template mate's that was read") {
    const std::vector<std::optional<fr::StartPoint>> mates {std::nullopt, fr::StartPoint {1.0f, 2.0f, 3.0f},
                                                            fr::StartPoint {4.0f, 5.0f, 6.0f}};

    fr::SpawnPoint point = fr::PickSpawnPoint(fr::StartPoint {7.0f, 8.0f, 9.0f}, mates);
    CHECK(point.source == fr::SpawnPointSource::Own);
    REQUIRE(point.where);
    CHECK(point.where->x == 7.0f);

    point = fr::PickSpawnPoint(std::nullopt, mates);
    CHECK(point.source == fr::SpawnPointSource::TemplateMate);
    CHECK(point.mate == 1);
    REQUIRE(point.where);
    CHECK(point.where->z == 3.0f);

    point = fr::PickSpawnPoint(std::nullopt, {});
    CHECK(point.source == fr::SpawnPointSource::None);
    CHECK_FALSE(point.where);
}

namespace {

const char* const kDartmoorRequested = "0aec817c-738e-4381-bbd4-a13b5d1c6730";
const char* const kDartmoorGarden = "7e17b82c-56a6-4c6c-9666-b4ae2a8c0ac3";
const char* const kSlothStaging = "62b8f500-38df-4fca-9fb8-a485b95e3e3f";
constexpr uint64_t kSlothStagingId = 0x22f118f0776459a5ull;

// dartmoor's showdown scene under the sloth variant: the
// garden brick's spawn (its position made up, on the ground) and the
// variant's default spawn, a staging spot 500 m up.
std::vector<fr::HeroSpawnFacts> SlothSpawns() {
    return {
        {Id(kDartmoorGarden), false, fr::StartPoint {40.0f, -60.0f, 2.0f}, false, 0x44bc69efb5aa958dull},
        {Id(kSlothStaging), true, fr::StartPoint {-509.04f, -0.10f, 499.99f}, true, kSlothStagingId},
    };
}

} // namespace

TEST_CASE("hero start: dartmoor sloth's staging spawn 500 m up is passed over for the spawn on the map") {
    auto spawns = SlothSpawns();
    fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kDartmoorRequested));

    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 0);
    CHECK(decision.why == fr::RepointWhy::AnySpawn);
    CHECK(decision.offMap == 1);

    // Off the map by its height alone (not on the known list).
    decision = fr::DecideHeroStart(spawns, Id(kDartmoorRequested), fr::KnownDeletedSpawns(), {});
    CHECK(decision.spawn == 0);
    CHECK(decision.offMap == 1);

    // No positions read in time: the known list still rules it out; the
    // garden spawn (position unknown) can still take the entrance.
    for (fr::HeroSpawnFacts& spawn : spawns)
        spawn.where.reset();

    decision = fr::DecideHeroStart(spawns, Id(kDartmoorRequested));
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 0);
    CHECK(decision.offMap == 1);

    // Neither a position nor a known id: nothing tells, the old order holds.
    decision = fr::DecideHeroStart(spawns, Id(kDartmoorRequested), fr::KnownDeletedSpawns(), {});
    CHECK(decision.spawn == 1);
    CHECK(decision.why == fr::RepointWhy::VariantDefault);
    CHECK(decision.offMap == 0);
}

TEST_CASE("hero start: a default spawn off the map gives way to another default on it") {
    const std::vector<fr::HeroSpawnFacts> spawns {
        {Id(kMorgue), true, fr::StartPoint {10.0f, 10.0f, 300.0f}, true},      // the variant's default, 300 m up
        {Id(kPatientRoom), true, fr::StartPoint {20.0f, -80.0f, 5.0f}, false}, // another brick's default
    };

    const fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kRestaurant));
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 1);
    CHECK(decision.why == fr::RepointWhy::SceneDefault);
    CHECK(decision.offMap == 1);
}

TEST_CASE("hero start: with only spawns off the map, nothing is re-pointed") {
    auto spawns = SlothSpawns();
    spawns.erase(spawns.begin());

    fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kDartmoorRequested));
    CHECK(decision.action == fr::StartAction::OffMapOnly);
    CHECK(decision.offMap == 1);

    // A spawn whose entrance was not read is not counted: no spawn at all to re-point.
    spawns[0].entrance.reset();
    decision = fr::DecideHeroStart(spawns, Id(kDartmoorRequested));
    CHECK(decision.action == fr::StartAction::NoSpawn);
    CHECK(decision.offMap == 0);
}

TEST_CASE("hero start: a spawn answering the entrance is left alone even off the map") {
    const auto spawns = SlothSpawns();
    const fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kSlothStaging));

    CHECK(decision.action == fr::StartAction::Matched);
    CHECK(decision.spawn == 1);
    CHECK(decision.offMap == 0);
}

TEST_CASE("hero start: reflection's Mirror World start at z -179 is on the map") {
    const std::vector<fr::HeroSpawnFacts> spawns {
        {Id("6ad6d556-60dd-4d0b-8d8c-9c64f6265910"), true, fr::StartPoint {0.35f, 4.78f, -179.10f}, true},
    };

    CHECK(fr::SpawnPlaceOf(spawns, 0) == fr::SpawnPlace::OnMap);

    const fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kRestaurant));
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 0);
    CHECK(decision.offMap == 0);
}

TEST_CASE("hero start: a spawn's place: bounds, unread positions, and height against the other spawns") {
    const auto place = [](const std::vector<fr::HeroSpawnFacts>& spawns, size_t index) {
        return fr::SpawnPlaceOf(spawns, index, {});
    };
    const auto at = [](float x, float y, float z) {
        return fr::HeroSpawnFacts {Id(kMorgue), false, fr::StartPoint {x, y, z}, false};
    };

    CHECK(place({at(0.0f, 0.0f, 249.0f)}, 0) == fr::SpawnPlace::OnMap);
    CHECK(place({at(0.0f, 0.0f, -249.0f)}, 0) == fr::SpawnPlace::OnMap);
    CHECK(place({at(0.0f, 0.0f, 251.0f)}, 0) == fr::SpawnPlace::OffMap);
    CHECK(place({at(0.0f, 0.0f, -251.0f)}, 0) == fr::SpawnPlace::OffMap);
    CHECK(place({at(3001.0f, 0.0f, 1.0f)}, 0) == fr::SpawnPlace::OffMap);
    CHECK(place({at(0.0f, -3001.0f, 1.0f)}, 0) == fr::SpawnPlace::OffMap);

    // (0, 0, 0) is a stale cache, not a position; nor is a NaN.
    CHECK(place({at(0.0f, 0.0f, 0.0f)}, 0) == fr::SpawnPlace::Unknown);
    CHECK(place({at(0.0f, std::numeric_limits<float>::quiet_NaN(), 0.0f)}, 0) == fr::SpawnPlace::Unknown);
    CHECK(place({fr::HeroSpawnFacts {Id(kMorgue), false, std::nullopt, false}}, 0) == fr::SpawnPlace::Unknown);
    CHECK(place({}, 0) == fr::SpawnPlace::Unknown);

    // 180 m up: within the bounds, but far above two spawns on the ground.
    CHECK(place({at(0.0f, 0.0f, 180.0f), at(10.0f, 10.0f, 0.5f), at(-20.0f, 5.0f, 4.0f)}, 0) == fr::SpawnPlace::OffMap);
    CHECK(place({at(0.0f, 0.0f, 180.0f), at(10.0f, 10.0f, 0.5f), at(-20.0f, 5.0f, 4.0f)}, 1) == fr::SpawnPlace::OnMap);
    // One other spawn is not enough to judge by.
    CHECK(place({at(0.0f, 0.0f, 180.0f), at(10.0f, 10.0f, 0.5f)}, 0) == fr::SpawnPlace::OnMap);
    // Spawns off the map, or unread, are not peers.
    CHECK(place({at(0.0f, 0.0f, 180.0f), at(10.0f, 10.0f, 0.5f), at(1.0f, 1.0f, 600.0f)}, 0) == fr::SpawnPlace::OnMap);
    CHECK(place({at(0.0f, 0.0f, 180.0f), at(10.0f, 10.0f, 0.5f), at(0.0f, 0.0f, 0.0f)}, 0) == fr::SpawnPlace::OnMap);

    // A known off-map spawn, by id, with or without a position.
    const std::vector<fr::HeroSpawnFacts> known {{Id(kSlothStaging), true, std::nullopt, true, kSlothStagingId}};
    CHECK(fr::SpawnPlaceOf(known, 0) == fr::SpawnPlace::OffMap);
    CHECK(fr::SpawnPlaceOf(known, 0, {}) == fr::SpawnPlace::Unknown);

    CHECK(fr::SpawnPlaceText(fr::SpawnPlace::OffMap) == "off the map");
}

TEST_CASE("hero start: the known sealed spawns, by option and spawn id") {
    const fr::SealedSpawn* balcony = fr::FindSealedSpawn("garden_show", 0x44bc69efb5aa958dull);
    REQUIRE(balcony != nullptr);
    CHECK(balcony->name == "Start Evergreen_AlexaBalcony");
    CHECK_FALSE(balcony->why.empty());
    // the same spawn is the start Sloth re-points to: open there
    CHECK(fr::FindSealedSpawn("sloth", 0x44bc69efb5aa958dull) == nullptr);
    CHECK(fr::FindSealedSpawn("illusions_of_grandeur", 0x86566aaa4894f5bbull) != nullptr); // HeroSpawn_Barge
    CHECK(fr::FindSealedSpawn("illusions_of_grandeur", 0xc5724fc0bd71ca79ull) != nullptr); // Bollywood_Dancer
    // starts a variant puts off limits with its people beside them
    CHECK(fr::FindSealedSpawn("a_bitter_pill", 0x8c10e5329a36e3f9ull) != nullptr);          // Evergreen_Spawn_House
    CHECK(fr::FindSealedSpawn("the_undying", 0x778eadc343bab4d9ull) != nullptr);            // Start_Kronstad_Engineer
    CHECK(fr::FindSealedSpawn("the_undying_returns", 0x778eadc343bab4d9ull) != nullptr);    // Start_Kronstad_Engineer
    CHECK(fr::FindSealedSpawn("embrace_of_the_serpent", 0xee87db326b6dce06ull) != nullptr); // HeroSpawn_Jungle
    CHECK(fr::FindSealedSpawn("illusions_of_grandeur", 0x033d8b8196931cdfull) != nullptr);  // HeroSpawn_Kashmirian
    // off limits with no one beside it: stays (The Banker's basement, shoot on sight but empty)
    CHECK(fr::FindSealedSpawn("the_banker", 0xbfa4eb62b20579f4ull) == nullptr); // HeroSpawn_Basement_Kitchen
    CHECK(fr::FindSealedSpawn("the_banker", 0x011253c599a25b8aull) == nullptr); // HeroSpawn_Basement_Lockeroom
    // the same house spawn with no variant, or another Whittleton Creek variant: open
    CHECK(fr::FindSealedSpawn("", 0x8c10e5329a36e3f9ull) == nullptr);
    CHECK(fr::FindSealedSpawn("the_bad_boy", 0x8c10e5329a36e3f9ull) == nullptr);
    CHECK(fr::FindSealedSpawn("", 0x86566aaa4894f5bbull) == nullptr);
    CHECK(fr::FindSealedSpawn("illusions_of_grandeur", 0) == nullptr);
}

namespace {

const char* const kBarge = "0e1f2a3b-0000-4000-8000-000000000001";  // made up
const char* const kDancer = "0e1f2a3b-0000-4000-8000-000000000002"; // made up
const char* const kMarket = "0e1f2a3b-0000-4000-8000-000000000003"; // made up
const char* const kChawl = "0e1f2a3b-0000-4000-8000-000000000004";  // made up: the variant's own, default

// Mumbai mild under Illusions of Grandeur: the barge and the dancer sealed,
// another Freelancer start open, and the variant's default spawn.
std::vector<fr::HeroSpawnFacts> IllusionsSpawns() {
    std::vector<fr::HeroSpawnFacts> spawns {
        {Id(kBarge), false, fr::StartPoint {17.6f, -34.1f, -0.8f}, false, 0x86566aaa4894f5bbull},
        {Id(kDancer), false, fr::StartPoint {-17.4f, 8.3f, 9.9f}, false, 0xc5724fc0bd71ca79ull},
        {Id(kMarket), false, fr::StartPoint {40.0f, 10.0f, 0.0f}, false, 0x1111ull},
        {Id(kChawl), true, fr::StartPoint {-85.42f, 43.32f, -0.96f}, true, 0x6fddc61c64dfdaa4ull},
    };

    for (fr::HeroSpawnFacts& spawn : spawns)
        spawn.sealed = fr::FindSealedSpawn("illusions_of_grandeur", spawn.id) != nullptr;

    return spawns;
}

} // namespace

TEST_CASE("hero start: a sealed requested start is never used; another spawn takes its entrance") {
    const auto spawns = IllusionsSpawns();
    REQUIRE(spawns[0].sealed);
    REQUIRE(spawns[1].sealed);
    CHECK_FALSE(spawns[2].sealed);

    fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kBarge));
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 3); // the variant's default, as for a deleted start
    CHECK(decision.why == fr::RepointWhy::VariantDefault);
    CHECK(decision.matches == 0);
    CHECK(decision.sealedRequest);
    CHECK(decision.sealedSpawn == 0);

    decision = fr::DecideHeroStart(spawns, Id(kDancer));
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.sealedSpawn == 1);
    CHECK(decision.spawn != 0);
    CHECK(decision.spawn != 1);

    // An open start is used as it is.
    decision = fr::DecideHeroStart(spawns, Id(kMarket));
    CHECK(decision.action == fr::StartAction::Matched);
    CHECK(decision.spawn == 2);
    CHECK_FALSE(decision.sealedRequest);
}

TEST_CASE("hero start: a sealed spawn is never the one re-pointed") {
    auto spawns = IllusionsSpawns();
    spawns.erase(spawns.begin() + 2, spawns.end()); // only the two sealed spawns left

    const fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kChawl));
    CHECK(decision.action == fr::StartAction::NoSpawn);
}

TEST_CASE("hero start: a sealed requested start with nothing to take over is left as it is") {
    auto spawns = IllusionsSpawns();
    spawns.erase(spawns.begin() + 1, spawns.end()); // the barge alone

    const fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kBarge));
    CHECK(decision.action == fr::StartAction::SealedOnly);
    CHECK(decision.sealedRequest);
    CHECK(decision.sealedSpawn == 0);
}

TEST_CASE("hero start: the garden show's balcony start goes to the variant's start") {
    const char* const kBalcony = "0e1f2a3b-0000-4000-8000-000000000005"; // made up
    const char* const kSnake = "0e1f2a3b-0000-4000-8000-000000000006";   // made up
    std::vector<fr::HeroSpawnFacts> spawns {
        {Id(kBalcony), false, fr::StartPoint {0.0f, 61.1f, 25.0f}, false, 0x44bc69efb5aa958dull},
        {Id(kSnake), true, fr::StartPoint {0.86f, -58.99f, 1.04f}, true, 0x333920730c44aab7ull},
    };

    for (fr::HeroSpawnFacts& spawn : spawns)
        spawn.sealed = fr::FindSealedSpawn("garden_show", spawn.id) != nullptr;

    fr::StartDecision decision = fr::DecideHeroStart(spawns, Id(kBalcony));
    CHECK(decision.action == fr::StartAction::Repoint);
    CHECK(decision.spawn == 1);
    CHECK(decision.sealedRequest);

    // Under Sloth the balcony is open (not sealed): it answers.
    spawns[0].sealed = fr::FindSealedSpawn("sloth", spawns[0].id) != nullptr;
    decision = fr::DecideHeroStart(spawns, Id(kBalcony));
    CHECK(decision.action == fr::StartAction::Matched);
    CHECK(decision.spawn == 0);
}

TEST_CASE("hero start: the full Patient Zero's closed starts go to the variant's start, its open ones stay") {
    struct Start {
        const char* name;
        fr::HeroSpawnFacts facts;
        bool closed;
    };

    // Hokkaido's nine and mission_flu's own. A full variant has no brick of its own to prefer, and mission_flu clears
    // the patient room's default flag. The operating theater's parent entity is deleted: no position.
    const std::vector<Start> starts {
        {"Morgue", {Id(kMorgue), false, fr::StartPoint {-72.56f, 61.83f, -0.47f}, false, 0x07c7453eb5e842faull}, true},
        {"Spa",
         {Id("85ef518f-0e94-4e5e-9fd2-66fb84d2d0bb"), false, fr::StartPoint {-36.63f, 25.28f, -0.45f}, false,
          0x11c4c56c3a255bafull},
         false},
        {"PatientRoom",
         {Id(kPatientRoom), false, fr::StartPoint {-104.36f, -34.75f, -4.87f}, false, 0x31385350009ab916ull},
         false},
        {"Ninja",
         {Id("0e7dd303-c9bb-42cc-aca0-70499931d098"), false, fr::StartPoint {-17.84f, 96.34f, 23.28f}, false,
          0x4cdba5a4bcb9ffc1ull},
         true},
        {"Restaurant",
         {Id(kRestaurant), false, fr::StartPoint {-117.0f, 34.79f, -0.47f}, false, 0x5901c4eb74132892ull},
         false},
        {"Kitchen",
         {Id("74b1ad25-06cd-41a2-9cf5-9dd5dac7345d"), false, fr::StartPoint {-106.18f, 14.59f, -4.85f}, false,
          0x6b2cbf6c68a5bb35ull},
         true},
        {"Sleeping_Quarters",
         {Id("fedf6cd3-d076-4037-b7d8-1449726b4c0a"), false, fr::StartPoint {-79.13f, 26.12f, -4.88f}, false,
          0x7b38d3ef77d58fbeull},
         true},
        {"Flu",
         {Id("faf13436-43ec-4d49-9d6f-decf29011642"), true, fr::StartPoint {-109.0f, 96.0f, -0.5f}, false,
          0x896c372a50983183ull},
         false},
        {"Garden",
         {Id("df752dfa-623d-4750-83a6-8b4aba1d8e08"), false, fr::StartPoint {-80.50f, 47.03f, 1.64f}, false,
          0xb96ba9047d384e00ull},
         true},
        {"OperatingTheater",
         {Id("2fc483c8-500c-4475-ba5d-e2cdd6ccc64c"), false, std::nullopt, false, 0xe44851f374b30e01ull},
         true},
    };
    const size_t flu = 7;

    // The spawns with the closed ones marked, as the start fix does under this option.
    const auto spawnsUnder = [&](const std::string& option) {
        std::vector<fr::HeroSpawnFacts> spawns;

        for (const Start& start : starts) {
            spawns.push_back(start.facts);
            spawns.back().sealed = fr::FindSealedSpawn(option, start.facts.id) != nullptr;
        }

        return spawns;
    };

    // The option as randomizer/mod/Variants.cpp arms the start fix for a full variant.
    const fr::FullVariant* full = fr::FullVariantOfScene(fr::kPatientZeroScene);
    REQUIRE(full != nullptr);
    const auto patientZero = spawnsUnder(std::string(full->key) + " (full version)");
    // Normal Hokkaido (no variant): every start is open.
    const auto normal = spawnsUnder("");

    for (size_t i = 0; i < starts.size(); ++i) {
        CAPTURE(starts[i].name);
        const fr::StartDecision decision = fr::DecideHeroStart(patientZero, starts[i].facts.entrance);
        CHECK(decision.sealedRequest == starts[i].closed);

        if (starts[i].closed) {
            CHECK(decision.action == fr::StartAction::Repoint);
            CHECK(decision.spawn == flu);
            CHECK(decision.sealedSpawn == i);
        }
        else {
            CHECK(decision.action == fr::StartAction::Matched);
            CHECK(decision.spawn == i);
        }

        const fr::StartDecision open = fr::DecideHeroStart(normal, starts[i].facts.entrance);
        CHECK(open.action == fr::StartAction::Matched);
        CHECK(open.spawn == i);
        CHECK_FALSE(open.sealedRequest);
    }
}

namespace {

// Mumbai under illusions_of_grandeur, as the log had it: HeroSpawn_OnTrain
// (bf2450def751e6be) answers the requested entrance; the others are made up,
// on the map.
std::vector<fr::HeroSpawnFacts> MumbaiSpawns() {
    std::vector<fr::HeroSpawnFacts> spawns(3);
    spawns[0].where = fr::StartPoint {120.0f, 40.0f, 12.0f};
    spawns[1].where = fr::StartPoint {-113.44f, -204.92f, -0.88f}; // HeroSpawn_OnTrain
    spawns[2].where = fr::StartPoint {300.0f, -150.0f, 4.0f};
    return spawns;
}

fr::StartCheckInput TrainCheck(const std::vector<fr::HeroSpawnFacts>& spawns, fr::StartPoint hero) {
    fr::StartCheckInput input;
    input.hero = hero;
    input.spawns = spawns;
    input.answering = 1;
    input.locationReported = true;
    return input;
}

} // namespace

TEST_CASE("hero start check: the train start's intro carries 47 55-69 m down the track; not the placeholder") {
    const auto spawns = MumbaiSpawns();

    for (const fr::StartPoint hero :
         {fr::StartPoint {-49.80f, -231.43f, -0.92f}, fr::StartPoint {-60.80f, -222.22f, -0.92f}}) {
        const fr::StartCheck check = fr::JudgeStart(TrainCheck(spawns, hero));
        CHECK(check.verdict == fr::StartVerdict::LeftSpawn);
        CHECK(check.evidence == fr::StartEvidence::LocationReported);
        CHECK(check.spawn == 1);
        CHECK(check.distance > 50.0);
        CHECK(check.distance < 70.0);
    }
}

TEST_CASE("hero start check: far away on the map without HeroSpawn_Location is away, not the placeholder") {
    const auto spawns = MumbaiSpawns();
    fr::StartCheckInput input = TrainCheck(spawns, {-49.80f, -231.43f, -0.92f});
    input.locationReported = false;

    const fr::StartCheck check = fr::JudgeStart(input);
    CHECK(check.verdict == fr::StartVerdict::Away);
    CHECK(check.spawn == 1);
    CHECK(check.nearest == doctest::Approx(69.0).epsilon(0.02));
}

TEST_CASE("hero start check: a level far from the reported spawn's is not taken as its intro") {
    const auto spawns = MumbaiSpawns();
    const fr::StartCheck check = fr::JudgeStart(TrainCheck(spawns, {-49.80f, -231.43f, 15.0f}));
    CHECK(check.verdict == fr::StartVerdict::Away);
}

TEST_CASE("hero start check: first seen at a spawn, he started there") {
    const auto spawns = MumbaiSpawns();
    fr::StartCheckInput input = TrainCheck(spawns, {-49.80f, -231.43f, -0.92f});
    input.locationReported = false;
    input.answering.reset();
    input.firstSeen = fr::StartPoint {-112.0f, -205.0f, -0.9f};

    const fr::StartCheck check = fr::JudgeStart(input);
    CHECK(check.verdict == fr::StartVerdict::LeftSpawn);
    CHECK(check.evidence == fr::StartEvidence::FirstSeen);
    CHECK(check.spawn == 1);
}

TEST_CASE("hero start check: 47 hundreds of meters up is the placeholder, even with the start reported") {
    const auto spawns = MumbaiSpawns();
    const fr::StartCheck high = fr::JudgeStart(TrainCheck(spawns, {-60.0f, -220.0f, 400.0f}));
    CHECK(high.verdict == fr::StartVerdict::Placeholder);
    CHECK(high.offMapHero);

    // Above every spawn by more than the margin, under the off-map height.
    const fr::StartCheck above = fr::JudgeStart(TrainCheck(spawns, {-60.0f, -220.0f, 100.0f}));
    CHECK(above.verdict == fr::StartVerdict::Placeholder);
    CHECK_FALSE(above.offMapHero);
    CHECK(above.aboveTop == doctest::Approx(88.0));

    // First seen at a spawn does not overrule the sky.
    fr::StartCheckInput input = TrainCheck(spawns, {-60.0f, -220.0f, 100.0f});
    input.firstSeen = fr::StartPoint {-113.0f, -205.0f, -0.9f};
    CHECK(fr::JudgeStart(input).verdict == fr::StartVerdict::Placeholder);
}

TEST_CASE("hero start check: a staging spawn off the map does not raise the sky line") {
    auto spawns = MumbaiSpawns();
    fr::HeroSpawnFacts staging;
    staging.where = fr::StartPoint {-509.04f, -0.10f, 499.99f};
    spawns.push_back(staging);

    const fr::StartCheck check = fr::JudgeStart(TrainCheck(spawns, {-60.0f, -220.0f, 200.0f}));
    CHECK(check.verdict == fr::StartVerdict::Placeholder);
    CHECK(check.aboveTop == doctest::Approx(188.0));
}

TEST_CASE("hero start check: at the spawn, he started there; no positions, nothing to judge") {
    const auto spawns = MumbaiSpawns();
    const fr::StartCheck at = fr::JudgeStart(TrainCheck(spawns, {-113.0f, -204.0f, -0.9f}));
    CHECK(at.verdict == fr::StartVerdict::AtSpawn);
    CHECK(at.spawn == 1);
    CHECK(at.distance < 2.0);

    std::vector<fr::HeroSpawnFacts> none(2);
    fr::StartCheckInput input;
    input.hero = {1.0f, 2.0f, 3.0f};
    input.spawns = none;
    CHECK(fr::JudgeStart(input).verdict == fr::StartVerdict::NoSpawnPoint);
}

TEST_CASE("hero start check: 47 at an off-map staging spawn is no start at a spawn") {
    auto spawns = MumbaiSpawns();
    fr::HeroSpawnFacts staging;
    staging.id = 0x22f118f0776459a5ull; // dartmoor sloth's, in KnownOffMapSpawns
    staging.where = fr::StartPoint {-509.04f, -0.10f, 499.99f};
    spawns.push_back(staging);

    fr::StartCheckInput input = TrainCheck(spawns, {-509.0f, -0.1f, 500.0f});
    input.firstSeen = fr::StartPoint {-509.0f, -0.1f, 500.0f};
    const fr::StartCheck check = fr::JudgeStart(input);
    CHECK(check.verdict == fr::StartVerdict::Placeholder);
    CHECK(check.spawn == 3);
}

TEST_CASE("hero start check: a reported start farther than an intro's reach is away") {
    const auto spawns = MumbaiSpawns();
    // Same level as the train spawn, 200 m off horizontally.
    const fr::StartCheck check = fr::JudgeStart(TrainCheck(spawns, {86.56f, -204.92f, -0.9f}));
    CHECK(check.verdict == fr::StartVerdict::Away);
}

TEST_CASE("hero start check: a reported start with no usable answering spawn is away") {
    auto spawns = MumbaiSpawns();
    fr::StartCheckInput input = TrainCheck(spawns, {-49.80f, -231.43f, -0.92f});
    input.answering = 7; // out of range
    CHECK(fr::JudgeStart(input).verdict == fr::StartVerdict::Away);

    spawns[1].where.reset(); // the answering spawn's position unread
    const fr::StartCheckInput unread = TrainCheck(spawns, {-49.80f, -231.43f, -0.92f});
    CHECK(fr::JudgeStart(unread).verdict == fr::StartVerdict::Away);
}

TEST_CASE("hero start check: first seen at a spawn beats the reported one") {
    const auto spawns = MumbaiSpawns();
    // Reported: the train spawn (1); first seen at spawn 0, now 60 m from it.
    fr::StartCheckInput input = TrainCheck(spawns, {120.0f, -20.0f, -0.9f});
    input.firstSeen = fr::StartPoint {120.0f, 40.0f, 12.0f};
    const fr::StartCheck check = fr::JudgeStart(input);
    CHECK(check.verdict == fr::StartVerdict::LeftSpawn);
    CHECK(check.evidence == fr::StartEvidence::FirstSeen);
    CHECK(check.spawn == 0);
}

TEST_CASE("hero start check: with every spawn off the map, the sky line is the highest read spawn") {
    std::vector<fr::HeroSpawnFacts> spawns(2);
    spawns[0].where = fr::StartPoint {10.0f, 10.0f, 300.0f};
    spawns[1].where = fr::StartPoint {-10.0f, 20.0f, 280.0f};

    fr::StartCheckInput input;
    input.spawns = spawns;
    input.hero = {100.0f, 100.0f, 240.0f}; // under both, within the height bound
    const fr::StartCheck below = fr::JudgeStart(input);
    CHECK(below.verdict == fr::StartVerdict::Away);
    CHECK(below.aboveTop == doctest::Approx(-60.0));

    input.hero = {100.0f, 100.0f, 200.0f};
    input.spawns = std::span<const fr::HeroSpawnFacts>(spawns).first(1);
    CHECK(fr::JudgeStart(input).aboveTop == doctest::Approx(-100.0));
}

TEST_CASE("hero start check: HeroSpawn_Location names the answering spawn's authored entrance") {
    const fr::Guid requested = Id(kRestaurant);
    const fr::Guid mamushi = Id(kMamushi);
    const fr::Guid morgue = Id(kMorgue);

    // No rewrite: the answering spawn was authored with the requested entrance.
    const std::vector<std::optional<fr::Guid>> plain {morgue, requested};
    CHECK(fr::LocationNamesStart(requested, plain, 1));
    CHECK_FALSE(fr::LocationNamesStart(morgue, plain, 1));

    // The fix re-pointed HeroSpawn_Mamushi (authored mamushi) to the requested entrance: the event names mamushi.
    const std::vector<std::optional<fr::Guid>> repointed {morgue, mamushi};
    CHECK(fr::LocationNamesStart(mamushi, repointed, 1));
    CHECK_FALSE(fr::LocationNamesStart(requested, repointed, 1));

    // Even's swap: spawn 0 (authored requested) now has morgue's id; spawn 1 (authored morgue) answers the request.
    const std::vector<std::optional<fr::Guid>> swapped {requested, morgue};
    CHECK(fr::LocationNamesStart(morgue, swapped, 1));
    CHECK_FALSE(fr::LocationNamesStart(requested, swapped, 1));

    // Nothing reported, no answering spawn, out of range, or the authored id unread.
    CHECK_FALSE(fr::LocationNamesStart(std::nullopt, plain, 1));
    CHECK_FALSE(fr::LocationNamesStart(requested, plain, std::nullopt));
    CHECK_FALSE(fr::LocationNamesStart(requested, plain, 5));
    const std::vector<std::optional<fr::Guid>> unread {std::nullopt};
    CHECK_FALSE(fr::LocationNamesStart(requested, unread, 0));
}

TEST_CASE("spawn probe: the order is by instance id, then entrance, whatever order the spawns come in") {
    const fr::StartPoint at {1.0f, 2.0f, 3.0f};
    std::vector<fr::HeroSpawnFacts> spawns {
        {Id(kMorgue), false, at, false, 30},
        {Id(kPatientRoom), true, at, false, 10},
        {Id(kMamushi), false, at, true, 20},
        {Id(kRestaurant), false, at, false, 20},
    };
    const auto walk = [&] {
        std::vector<fr::Guid> seen;
        size_t cursor = 0;

        for (size_t load = 0; load < spawns.size(); ++load) {
            const fr::SpawnTurn turn = fr::NextSpawnInTurn(spawns, cursor);
            REQUIRE(turn.spawn);
            CHECK(turn.ordinal == load + 1);
            seen.push_back(*spawns[*turn.spawn].entrance);
            cursor = turn.nextCursor;
        }

        return seen;
    };
    const std::vector<fr::Guid> first = walk();
    CHECK(first.front() == Id(kPatientRoom));
    CHECK(first.back() == Id(kMorgue));

    std::reverse(spawns.begin(), spawns.end());
    CHECK(walk() == first);
    std::rotate(spawns.begin(), spawns.begin() + 1, spawns.end());
    CHECK(walk() == first);
}

TEST_CASE("spawn probe: each load takes the next spawn, then starts over") {
    const std::vector<fr::HeroSpawnFacts> spawns {
        {Id(kMorgue), false, std::nullopt, false, 1},
        {Id(kPatientRoom), false, std::nullopt, false, 2},
        {Id(kMamushi), false, std::nullopt, false, 3},
    };
    std::vector<size_t> taken;
    size_t cursor = 0;

    for (int load = 0; load < 5; ++load) {
        const fr::SpawnTurn turn = fr::NextSpawnInTurn(spawns, cursor);
        REQUIRE(turn.spawn);
        taken.push_back(*turn.spawn);
        cursor = turn.nextCursor;
    }

    CHECK(taken == std::vector<size_t> {0, 1, 2, 0, 1});

    // A cursor past the end (the scene has fewer spawns than it had) still takes one.
    CHECK(fr::NextSpawnInTurn(spawns, 7).spawn == 1u);
}

TEST_CASE("spawn probe: sealed and unplaced spawns are taken, off-map and unreadable ones are not") {
    std::vector<fr::HeroSpawnFacts> spawns {
        {Id(kMorgue), false, fr::StartPoint {1.0f, 2.0f, 3.0f}, false, 5},
        {Id(kPatientRoom), false, fr::StartPoint {1.0f, 2.0f, 3.0f}, false, 4, true}, // sealed
        {Id(kMamushi), false, std::nullopt, false, 3},                                // position unread
        {Id(kRestaurant), true, fr::StartPoint {1.0f, 2.0f, 900.0f}, false, 2},       // in the sky
        {std::nullopt, false, fr::StartPoint {1.0f, 2.0f, 3.0f}, false, 1},           // entrance unread
    };
    CHECK(fr::NextSpawnInTurn(spawns, 0).order == std::vector<size_t> {2, 1, 0});

    // A known off-map spawn goes by its id, its position unread.
    REQUIRE_FALSE(fr::KnownOffMapSpawns().empty());
    spawns[2].id = fr::KnownOffMapSpawns().front().id;
    CHECK(fr::NextSpawnInTurn(spawns, 0).order == std::vector<size_t> {1, 0});
}

TEST_CASE("spawn probe: with no spawn to take, the cursor stays") {
    const std::vector<fr::HeroSpawnFacts> spawns {
        {std::nullopt, false, fr::StartPoint {1.0f, 2.0f, 3.0f}, false, 1},
    };

    for (const size_t count : {size_t {0}, spawns.size()}) {
        const fr::SpawnTurn turn = fr::NextSpawnInTurn(std::span<const fr::HeroSpawnFacts>(spawns).first(count), 2);
        CHECK_FALSE(turn.spawn);
        CHECK(turn.order.empty());
        CHECK(turn.ordinal == 0);
        CHECK(turn.nextCursor == 2);
    }
}
