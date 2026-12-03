#include "doctest.h"

#include "BlendStart.h"
#include "BlendStartPlan.h" // BlendSpotSkipped
#include "Collections.h"
#include "Guid.h"
#include "Loadout.h"
#include "PinIds.h"
#include "Scene.h" // ToLower
#include "TextNoCase.h"

#include <Glacier/Hash.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace {

fr::Guid Id(const char* text) {
    return *fr::ParseGuid(text);
}

const char* const kA = "11111111-1111-1111-1111-111111111111";
const char* const kB = "22222222-2222-2222-2222-222222222222";
const char* const kC = "33333333-3333-3333-3333-333333333333";

fr::CarrierFacts Spawn(uint64_t id, const char* entrance, size_t directors = 0, size_t withIntro = 0) {
    fr::CarrierFacts facts;
    facts.id = id;
    facts.entrance = Id(entrance);
    facts.orientation = true;
    facts.directors = directors;
    facts.directorsWithIntro = withIntro;
    return facts;
}

} // namespace

TEST_CASE("blend start: the table holds the 147 spots, 19 of them probe-only, unique per map, scene keys known") {
    const auto spots = fr::BlendSpots();
    CHECK(spots.size() == 147);
    std::set<std::pair<std::string, uint64_t>> seen;
    size_t clean = 0;
    size_t probeOnly = 0;
    size_t untested = 0;

    for (const fr::BlendSpot& spot : spots) {
        CAPTURE(spot.name);
        CHECK(!spot.map.empty());
        CHECK(!spot.sceneKey.empty());
        CHECK(spot.id != 0);
        // Haven has "setpiece_hips_lie_deckchair_b".
        CHECK(fr::StartsWithNoCase(spot.name, "Setpiece_"));
        CHECK(seen.insert({std::string(spot.map), spot.id}).second);
        clean += spot.grade == fr::BlendGrade::Clean ? 1 : 0;

        // The probe-only spots, none named a start location: the ones found bad in game (on the skip list: Haven's
        // three, Dartmoor's two, Miami's two, Dubai's two, Mendoza's two, Isle of Sgail's one, Whittleton Creek's
        // five and Bangkok's two of the 2026-12-02 sweeps), and the rest of the 78 candidates of 2026-12-02
        // (NpcProbeOnly with an NPC within 3 m, else UntestedProbeOnly), not on it; 62 of those (Miami's five,
        // Dartmoor's Lean_100CM, Dubai's four, Santa Fortuna's six, Ambrose Island's two, Hokkaido's four, Mendoza's
        // four, Isle of Sgail's seven, Whittleton Creek's two, Bangkok's two, Sapienza's sixteen and Mumbai's nine)
        // tested good in game 2026-12-02, now Clean.
        if (fr::BlendGradeProbeOnly(spot.grade)) {
            ++probeOnly;
            if (spot.map == "Haven" || spot.id == 0xfd37d38b8e28234a || spot.id == 0x21509437ce903968 ||
                spot.id == 0xc23bc462631ec027 || spot.id == 0xfebc51102fd78de8 || spot.id == 0xa1a02c571217802b ||
                spot.id == 0x41fe459ef46ea959 || spot.id == 0x18d8f1d09b0f236a || spot.id == 0x76b82e8d7d9538dc ||
                spot.id == 0x3ef75fa640b7f442 || spot.id == 0x233b5f0947373f0c || spot.id == 0x2a3452b24bb35045 ||
                spot.id == 0x4ec010fd5fc8af80 || spot.id == 0x7446c37d83290a8e || spot.id == 0xe92c4a47dc2bc8c5 ||
                spot.id == 0x156f3f326b3296f6 || spot.id == 0xf79123b493252371)
                CHECK(fr::BlendSpotSkipped(spot.sceneKey, spot.id));
            else
                CHECK_FALSE(fr::BlendSpotSkipped(spot.sceneKey, spot.id));
            untested += spot.grade == fr::BlendGrade::UntestedProbeOnly ? 1 : 0;
            std::string upper(spot.name);
            for (char& c : upper)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            CHECK(upper.find("START LOCATION") == std::string::npos);
            CHECK(upper.find("STARTLOCATION") == std::string::npos);
        }
    }

    CHECK(clean == 119);
    CHECK(probeOnly == 19);
    CHECK(untested == 6);
    // The probe-only grades stay for maps not yet swept: both are probe-only, and named by why.
    CHECK(fr::BlendGradeName(fr::BlendGrade::Clean) == "clean");
    CHECK(fr::BlendGradeName(fr::BlendGrade::TrespassOk) == "trespass-ok");
    CHECK(fr::BlendGradeName(fr::BlendGrade::NpcProbeOnly) == "probe only (NPC within 3 m)");
    CHECK(fr::BlendGradeName(fr::BlendGrade::UntestedProbeOnly) == "probe only (map not tested in game)");
    CHECK(fr::BlendGradeProbeOnly(fr::BlendGrade::NpcProbeOnly));
    CHECK(fr::BlendGradeProbeOnly(fr::BlendGrade::UntestedProbeOnly));
    CHECK_FALSE(fr::BlendGradeProbeOnly(fr::BlendGrade::Clean));
    CHECK_FALSE(fr::BlendGradeProbeOnly(fr::BlendGrade::TrespassOk));
}

TEST_CASE("blend start: the spots a game start or a story drives are left out") {
    const auto spots = fr::BlendSpots();
    const auto has = [&](uint64_t id) {
        return std::any_of(spots.begin(), spots.end(), [id](const fr::BlendSpot& spot) { return spot.id == id; });
    };

    // Game starts (vanilla_start / nearest_start).
    for (const uint64_t id :
         {0xf3346f9d048f4d97ULL, 0xb05e0714d585b552ULL, 0xd59e08d749b48ba6ULL, 0x84a24b73cbe611eaULL,
          0x2b66f0f07a6a81d7ULL, 0x269c396bae35d708ULL, 0x4b23f0585d7a8614ULL, 0xbaef894c53bccde3ULL,
          0xbc2ed84a2c7e5d51ULL, 0x7aff73a073118920ULL, 0x34fc19e4954b6c60ULL, 0x759f0ada87ea52abULL}) {
        CAPTURE(id);
        CHECK_FALSE(has(id));
    }

    // A start sends DEBUG_EnterSafeZone to these (2026-12-02 candidates left out): Hokkaido Lie_Bed_Sleep, Mendoza
    // Kneel_Work and Stand_Bodyguard, Ambrose Island DrinkBottleTipsy_05, Mumbai's three 'Enter HIPS 1' leans.
    // And these templates' roots take no entry input: Hokkaido's LIP_Roleplay_Meditate, Mendoza's Stand_Table_120cm.
    for (const uint64_t id :
         {0x7128489be44daa9cULL, 0x1b51b1cf4babeaddULL, 0x824b8de5ce92229aULL, 0x8d4a4b90aea4fc0cULL,
          0x16ad9803a42f87fcULL, 0x199ca29f56e559e3ULL, 0x1e0e12cbe6b4d94eULL, 0x2bf6bbfffcb8ca99ULL,
          0x3227ece360df571dULL, 0x4df88b2ebe40db4fULL, 0x2503b1f410b43257ULL, 0x28f1714f8de9d4cbULL,
          0x909b870a76bb5fcfULL, 0xc9df49be8c1500b3ULL}) {
        CAPTURE(id);
        CHECK_FALSE(has(id));
    }

    CHECK_FALSE(has(0x5eaa958e480121cf)); // Hokkaido Ninja_Pose (_Vintor_A cinematic)
    CHECK_FALSE(has(0x00ed2af11f71241c)); // Mendoza railing (Diana briefing)
    CHECK(has(0xecae06be807807be));       // Hokkaido morgue table stays
}

TEST_CASE("blend start: the visibility-condition properties and the conditions that take SetTrue") {
    const auto names = fr::BlendVisibilityProperties();
    REQUIRE(names.size() == 3);
    const uint32_t ids[] = {fr::kPropConditionsVisible, fr::kPropOtherCond, fr::kPropVisibilityConditions};

    for (size_t i = 0; i < names.size(); ++i)
        CHECK(Hash::Crc32(names[i].data(), names[i].size()) == ids[i]);

    CHECK(fr::BlendConditionTakesSetTrue("ZValueBool_Basic"));
    CHECK(fr::BlendConditionTakesSetTrue("ZValueBoolBasic"));
    CHECK(fr::BlendConditionTakesSetTrue("zvaluebool"));
    CHECK(fr::BlendConditionTakesSetTrue("ZValueBool_Set"));
    CHECK_FALSE(fr::BlendConditionTakesSetTrue("ZValueBool_Operation_Signal"));
    CHECK_FALSE(fr::BlendConditionTakesSetTrue("ZValueBool_Poll"));
    CHECK_FALSE(fr::BlendConditionTakesSetTrue("ZInvertedCondition"));
    CHECK_FALSE(fr::BlendConditionTakesSetTrue("ZEntity"));
    CHECK_FALSE(fr::BlendConditionTakesSetTrue(""));
}

TEST_CASE("blend start: a scene's key and spots, mild and showdown alike") {
    CHECK(fr::BlendSceneKey("assembly:/_pro/scenes/missions/mumbai/scene_mongoose_mild_ludo.entity") == "mongoose");
    CHECK(fr::BlendSceneKey("assembly:/_PRO/Scenes/Missions/CoastalTown/scene_costaltown_mild_bingo.entity") ==
          "costaltown");
    CHECK(fr::BlendSceneKey("assembly:/_pro/scenes/missions/wet/scene_wet_hot_mahjong.entity") == "wet");
    CHECK(fr::BlendSceneKey("assembly:/_pro/scenes/missions/snug/scene_snug_vanilla.entity").empty());
    CHECK(fr::BlendSceneKey("").empty());

    const auto mumbai = fr::BlendSpotsOfScene("assembly:/_pro/scenes/missions/mumbai/scene_mongoose_mild_ludo.entity");
    const auto showdown = fr::BlendSpotsOfScene("assembly:/_pro/scenes/missions/mumbai/scene_mongoose_hot_ludo.entity");
    CHECK(mumbai.size() == 23); // 14 the feature's, 9 probe-only
    CHECK(showdown == mumbai);

    for (const size_t i : mumbai)
        CHECK(fr::BlendSpots()[i].map == "Mumbai");

    // Paris, Marrakesh, Berlin and Chongqing: their spots (an NPC within 3 m) tested in game 2026-12-02, now Clean,
    // all the feature's (no map variant).
    for (const auto& [scene, key, count] : std::initializer_list<std::tuple<const char*, const char*, size_t>> {
             {"assembly:/_pro/scenes/missions/paris/scene_peacock_mild_craps.entity", "peacock", 1},
             {"assembly:/_pro/scenes/missions/marrakesh/scene_spider_mild_poker.entity", "spider", 2},
             {"assembly:/_pro/scenes/missions/edgy/scene_edgy_mild_fox.entity", "edgy", 1},
             {"assembly:/_pro/scenes/missions/wet/scene_wet_mild_mahjong.entity", "wet", 1}}) {
        CAPTURE(scene);
        const auto sceneSpots = fr::BlendSpotsOfScene(scene);
        CHECK(sceneSpots.size() == count);
        for (const size_t i : sceneSpots)
            CHECK(fr::BlendSpots()[i].grade == fr::BlendGrade::Clean);
        const bool found[2] = {true, true};
        CHECK(fr::EligibleBlendSpots(key, std::span<const bool>(found, count), fr::BlendSpotSkips()) == sceneSpots);
    }

    // New York (mild only): 7, all Clean (tested in game 2026-12-02); the waiting hall's newspaper sofa (Freelancer's
    // Start_WaitingHall NoAnims 47 onto it) is not one.
    const auto newYork = fr::BlendSpotsOfScene(
        "assembly:/_pro/scenes/missions/greedy/mission_raccoon/scene_raccoon_mild_blackjack.entity");
    CHECK(newYork.size() == 7);

    for (const size_t i : newYork) {
        CHECK(fr::BlendSpots()[i].map == "New York");
        CHECK(fr::BlendSpots()[i].grade == fr::BlendGrade::Clean);
        CHECK(fr::BlendSpots()[i].id != 0x81e6714c2c47ac8fULL);
    }

    // Haven and Dubai, mild and showdown.
    const auto haven =
        fr::BlendSpotsOfScene("assembly:/_pro/scenes/missions/opulent/mission_stingray/scene_opulent_mild_hilo.entity");
    CHECK(haven.size() == 8); // 5 clean, 3 probe-only
    CHECK(fr::BlendSpotsOfScene(
              "assembly:/_pro/scenes/missions/opulent/mission_stingray/scene_opulent_hot_hilo.entity") == haven);
    const auto dubai =
        fr::BlendSpotsOfScene("assembly:/_pro/scenes/missions/golden/mission_gecko/scene_golden_mild_chess.entity");
    CHECK(dubai.size() == 8); // 2 the feature's, 6 probe-only
    CHECK(fr::BlendSpotsOfScene("assembly:/_pro/scenes/missions/golden/mission_gecko/scene_golden_hot_chess.entity") ==
          dubai);

    for (const size_t i : haven)
        CHECK(fr::BlendSpots()[i].map == "Haven");

    for (const size_t i : dubai)
        CHECK(fr::BlendSpots()[i].map == "Dubai");
}

TEST_CASE("blend start: spots cycle load by load, skipping the ones not found") {
    bool flags[3] = {true, true, true};

    fr::BlendSpotPick pick = fr::PickBlendSpot(0, flags);
    CHECK(pick.spot == 0u);
    CHECK(pick.skipped.empty());
    pick = fr::PickBlendSpot(pick.nextCursor, flags);
    CHECK(pick.spot == 1u);
    pick = fr::PickBlendSpot(pick.nextCursor, flags);
    CHECK(pick.spot == 2u);
    pick = fr::PickBlendSpot(pick.nextCursor, flags);
    CHECK(pick.spot == 0u); // wraps

    bool missing[3] = {true, false, false};
    pick = fr::PickBlendSpot(1, missing);
    CHECK(pick.spot == 0u);
    CHECK(pick.skipped == std::vector<size_t> {1, 2});
    CHECK(pick.nextCursor == 1);

    bool none[2] = {false, false};
    pick = fr::PickBlendSpot(4, none);
    CHECK_FALSE(pick.spot.has_value());
    CHECK(pick.skipped == std::vector<size_t> {0, 1});
    CHECK(pick.nextCursor == 1);

    pick = fr::PickBlendSpot(7, std::span<const bool> {});
    CHECK_FALSE(pick.spot.has_value());
    CHECK(pick.nextCursor == 7);
}

TEST_CASE("blend start: the carrier is a spawn without an intro, a bare one first") {
    const std::vector<fr::CarrierFacts> spawns {
        Spawn(1, kA, 2, 2),
        Spawn(2, kB, 1, 0),
        Spawn(3, kC, 0, 0),
    };
    fr::CarrierChoice choice = fr::ChooseBlendCarrier(spawns, Id(kA));
    REQUIRE(choice.spawn.has_value());
    CHECK(*choice.spawn == 2);
    CHECK(choice.kind == fr::CarrierKind::Bare);

    // Without the bare one: the director without a sequence.
    choice = fr::ChooseBlendCarrier(std::span(spawns).first(2), Id(kA));
    REQUIRE(choice.spawn.has_value());
    CHECK(*choice.spawn == 1);
    CHECK(choice.kind == fr::CarrierKind::NoSequence);
    CHECK(fr::CarrierKindText(choice.kind) == "a director without a spawn sequence");
}

TEST_CASE("blend start: among equals, the spawn answering the request carries (no swap)") {
    const std::vector<fr::CarrierFacts> spawns {Spawn(1, kA), Spawn(2, kB)};
    const fr::CarrierChoice choice = fr::ChooseBlendCarrier(spawns, Id(kB));
    REQUIRE(choice.spawn.has_value());
    CHECK(*choice.spawn == 1);

    // No request: the first.
    CHECK(fr::ChooseBlendCarrier(spawns, std::nullopt).spawn == 0u);
}

TEST_CASE("blend start: the third tier: a spawn whose director has a sequence, read; tiers 1 > 2 > 3") {
    const std::vector<fr::CarrierFacts> spawns {Spawn(1, kA, 1, 1), Spawn(2, kB, 2, 1)};
    fr::CarrierChoice choice = fr::ChooseBlendCarrier(spawns, Id(kB));
    REQUIRE(choice.spawn.has_value());
    CHECK(*choice.spawn == 1); // answers the request
    CHECK(choice.kind == fr::CarrierKind::WithSequence);
    CHECK(fr::CarrierKindText(choice.kind) == "a director with a spawn sequence (unhooked)");

    // Any lower tier wins over it.
    std::vector<fr::CarrierFacts> more = spawns;
    more.push_back(Spawn(3, kC, 1, 0));
    choice = fr::ChooseBlendCarrier(more, Id(kB));
    CHECK(choice.spawn == 2u);
    CHECK(choice.kind == fr::CarrierKind::NoSequence);
    more.push_back(Spawn(4, kC));
    choice = fr::ChooseBlendCarrier(more, Id(kB));
    CHECK(choice.spawn == 3u);
    CHECK(choice.kind == fr::CarrierKind::Bare);
}

TEST_CASE("blend start: a director belongs to the spawn its bypass's m_rSpawner names") {
    // Spawn 0 in a template (owner 0x100), spawn 1 straight in a brick (owner: the brick root 0x900), spawns 2 and 3
    // under one entity 0x300.
    const std::vector<fr::SpawnLinks> spawns {{0x10, 0x100}, {0x20, 0x900}, {0x30, 0x300}, {0x40, 0x300}};
    const std::vector<uintptr_t> roots {0x900};

    fr::BypassMatch match = fr::MatchBypassSpawner(0x20, spawns, roots);
    CHECK(match.spawn == 1u);
    CHECK_FALSE(match.viaTemplate);

    match = fr::MatchBypassSpawner(0x100, spawns, roots);
    CHECK(match.spawn == 0u);
    CHECK(match.viaTemplate);

    // A brick root is no spawn's template (other entities in the brick name it too).
    match = fr::MatchBypassSpawner(0x900, spawns, roots);
    CHECK_FALSE(match.spawn.has_value());
    CHECK(match.why == "m_rSpawner names a brick root");

    match = fr::MatchBypassSpawner(0x300, spawns, roots);
    CHECK_FALSE(match.spawn.has_value());
    CHECK(match.why.find("holding 2 hero spawns") != std::string::npos);

    CHECK(fr::MatchBypassSpawner(0, spawns, roots).why == "m_rSpawner is empty");
    CHECK(fr::MatchBypassSpawner(0x777, spawns, roots).why == "m_rSpawner names no hero spawn");
}

TEST_CASE("blend start: a bypass's m_rSpawner is a 16-byte TEntityRef<ZHeroSpawn>, cleared whole") {
    // Miami's bypass e1dae4b1bbe5fa39: "TEntityRef<ZHeroSpawn>", 16 bytes (the ZEntityRef, then the interface).
    CHECK(fr::EntityRefSize("TEntityRef<ZHeroSpawn>") == 16u);
    CHECK(fr::EntityRefSize("ZEntityRef") == 8u);
    CHECK_FALSE(fr::EntityRefSize("ZGuid").has_value());
}

TEST_CASE("blend start: setpiece starts and unread spawns never carry, whatever the tier") {
    std::vector<fr::CarrierFacts> spawns {Spawn(0x74260f3fe59b4bfe, kA), Spawn(2, kB, 1, 1), Spawn(3, kC), Spawn(4, kC),
                                          Spawn(5, kB, 1, 1)};
    spawns[1].parentedToSetpiece = true;
    spawns[2].parentOfSetpiece = true;
    spawns[3].entrance.reset();
    spawns[4].orientation = false;

    const fr::CarrierChoice choice = fr::ChooseBlendCarrier(spawns, Id(kA));
    CHECK_FALSE(choice.spawn.has_value());
    CAPTURE(choice.why);
    CHECK(choice.why.find("5 hero spawns, none can carry") == 0);
    CHECK(choice.why.find("1 vanilla blend start") != std::string::npos);
    CHECK(choice.why.find("1 hanging off a setpiece") != std::string::npos);
    CHECK(choice.why.find("1 holding the setpiece") != std::string::npos);
    CHECK(choice.why.find("1 with an unreadable entrance") != std::string::npos);
    CHECK(choice.why.find("1 without an Orientation") != std::string::npos);

    CHECK(fr::ChooseBlendCarrier({}, Id(kA)).why == "no hero spawn in the scene");
    CHECK(fr::KnownBlendStartSpawns().size() == 21);
}

TEST_CASE("blend start: the never-carrier list holds the vanilla and the Freelancer override blend starts") {
    const auto never = fr::KnownBlendStartSpawns();
    const std::set<uint64_t> ids(never.begin(), never.end());
    CHECK(ids.size() == never.size());

    // The vanilla blend starts: Chongqing Rat_Entrance_Sign, Sgail Default Effigy, Miami Start_Main Expo Entrance,
    // Sapienza MainSquare_HeroSpawn (its own director enters the newspaper bench 0.2 m away).
    for (const uint64_t id :
         {0x0749b33fc8a0fc80ull, 0xc1cee9e6d641dc98ull, 0x74260f3fe59b4bfeull, 0xeb8f4e1b6d88c341ull})
        CHECK(ids.contains(id));

    // Haven's stingray_Entrance_47 HUT and stingray_Entrance_Pool ('47 Spawned in hut' / 'in Pool').
    CHECK(ids.contains(0x50cffc7d678846a2ull));
    CHECK(ids.contains(0xdb2b632aaebaacb7ull));

    // Haven's stingray_Entrance_Kitchen and stingray_Entrance_GYM ('47 Spawned in Kitchen' / 'at Gym').
    CHECK(ids.contains(0xc4ed968345c5ab0eull));
    CHECK(ids.contains(0xd8364ebbb8c66a06ull));

    // New York's disguise starts parented to their own start setpieces: Start_DepositBoxRoom,
    // Start_MaintenanceWorker, Start_Audit Area, Start_Investment Floor; and Freelancer's override Start_WaitingHall.
    CHECK(ids.contains(0xd4d374a577ea25a0ull));
    CHECK(ids.contains(0x3e7a7974c06f8992ull));
    CHECK(ids.contains(0x82523850614bac29ull));
    CHECK(ids.contains(0xa957a6d98912d9b7ull));
    CHECK(ids.contains(0xf76a26694bd35badull));

    // Suit starts whose NoAnim intro enters an adjacent setpiece: Hokkaido HeroSpawn_Morgue, Mumbai
    // HeroSpawn_Slums_Skywalk, Miami Start_Marina.
    CHECK(ids.contains(0x07c7453eb5e842faull));
    CHECK(ids.contains(0x7be9d6ecd16ab447ull));
    CHECK(ids.contains(0xcf7ea24eb0b830f3ull));

    // Freelancer's override NoAnim blend starts' spawns: Bangkok HeroSpawn_AtriumBar, Berlin Start_Evergreen_Bar and
    // Start_Evergreen_Biker_Rooftop, Dartmoor Start Evergreen_AlexaBalcony, Mendoza Start
    // Evergreen_FermentationOverlook.
    for (const uint64_t id : {0x374edce527bb4a3cull, 0xd6715c8b07f43110ull, 0x54bf6839c38f68a8ull,
                              0x44bc69efb5aa958dull, 0x1bccee36c144c619ull})
        CHECK(ids.contains(id));

    // Never the carrier, even as the only spawn otherwise fit (Mendoza's overlook spawn, no director).
    std::vector<fr::CarrierFacts> spawns(1);
    spawns[0].id = 0x1bccee36c144c619;
    spawns[0].entrance = Id(kA);
    spawns[0].orientation = true;
    CHECK_FALSE(fr::ChooseBlendCarrier(spawns, Id(kA)).spawn.has_value());
    spawns[0].id = 0x1234;
    CHECK(fr::ChooseBlendCarrier(spawns, Id(kA)).spawn == 0u);
}

TEST_CASE("blend start: the swap makes the carrier the only spawn answering the request") {
    const std::vector<std::optional<fr::Guid>> entrances {Id(kA), Id(kB), Id(kA), std::nullopt};

    // Spawns 0 and 2 answer A; spawn 1 carries: it takes A, they take B.
    const auto writes = fr::PlanCarrierSwap(entrances, 1, Id(kA));
    REQUIRE(writes.size() == 3);
    CHECK(writes[0].spawn == 1);
    CHECK(writes[0].entrance == Id(kA));
    CHECK(writes[1].spawn == 0);
    CHECK(writes[1].entrance == Id(kB));
    CHECK(writes[2].spawn == 2);
    CHECK(writes[2].entrance == Id(kB));

    CHECK(fr::OnlyCarrierAnswersAfter(entrances, writes, 1, Id(kA)));
    CHECK(fr::AnsweringAfter(entrances, writes, Id(kA)) == 1);

    // The carrier's entrance is unread, or it is out of range: nothing.
    CHECK(fr::PlanCarrierSwap(entrances, 3, Id(kA)).empty());
    CHECK(fr::PlanCarrierSwap(entrances, 9, Id(kA)).empty());
    CHECK_FALSE(fr::OnlyCarrierAnswersAfter(entrances, {}, 3, Id(kA)));

    // Nobody answers the request: only the carrier is written.
    const auto alone = fr::PlanCarrierSwap(entrances, 1, Id(kC));
    REQUIRE(alone.size() == 1);
    CHECK(alone[0].entrance == Id(kC));
    CHECK(fr::OnlyCarrierAnswersAfter(entrances, alone, 1, Id(kC)));

    // Without a variant: one spawn answers, the carrier is another; the same writes as ever.
    const std::vector<std::optional<fr::Guid>> single {Id(kB), Id(kA), Id(kC)};
    const auto plain = fr::PlanCarrierSwap(single, 0, Id(kA));
    REQUIRE(plain.size() == 2);
    CHECK(plain[0].spawn == 0);
    CHECK(plain[0].entrance == Id(kA));
    CHECK(plain[1].spawn == 1);
    CHECK(plain[1].entrance == Id(kB));
    CHECK(fr::OnlyCarrierAnswersAfter(single, plain, 0, Id(kA)));

    // The carrier alone answers already: nothing.
    CHECK(fr::PlanCarrierSwap(single, 1, Id(kA)).empty());
    CHECK(fr::OnlyCarrierAnswersAfter(single, {}, 1, Id(kA)));
}

TEST_CASE("blend start: after a map variant's start fix, two answering spawns become one") {
    SUBCASE("two unsealed spawns answer (the fix matched more than one); a third carries") {
        const std::vector<std::optional<fr::Guid>> entrances {Id(kA), Id(kA), Id(kB)};
        const auto writes = fr::PlanCarrierSwap(entrances, 2, Id(kA));
        REQUIRE(writes.size() == 3);
        CHECK(writes[0].spawn == 2);
        CHECK(writes[1].entrance == Id(kB));
        CHECK(writes[2].entrance == Id(kB));
        CHECK(fr::OnlyCarrierAnswersAfter(entrances, writes, 2, Id(kA)));
    }

    SUBCASE("the carrier answers already, and so does a sealed duplicate the fix did not switch off") {
        // Spawn 0: the re-pointed carrier; spawn 1: the sealed duplicate; spawn 2: another start.
        const std::vector<std::optional<fr::Guid>> entrances {Id(kA), Id(kA), Id(kC)};
        CHECK_FALSE(fr::OnlyCarrierAnswersAfter(entrances, {}, 0, Id(kA)));
        const auto writes = fr::PlanCarrierSwap(entrances, 0, Id(kA));
        REQUIRE(writes.size() == 1);
        CHECK(writes[0].spawn == 1);
        CHECK(writes[0].entrance == Id(kC)); // the first other entrance read
        CHECK(fr::OnlyCarrierAnswersAfter(entrances, writes, 0, Id(kA)));
        CHECK(fr::AnsweringAfter(entrances, writes, Id(kA)) == 1);
    }

    SUBCASE("the carrier answers already, another answers too, the rest answer it as well or are unread") {
        const std::vector<std::optional<fr::Guid>> entrances {Id(kA), std::nullopt, Id(kA), Id(kA)};
        const auto writes = fr::PlanCarrierSwap(entrances, 2, Id(kA));
        REQUIRE(writes.size() == 2);
        CHECK(writes[0].spawn == 0);
        CHECK(writes[0].entrance == fr::kParkedEntrance);
        CHECK(writes[1].spawn == 3);
        CHECK(writes[1].entrance == fr::kParkedEntrance);
        CHECK(fr::OnlyCarrierAnswersAfter(entrances, writes, 2, Id(kA)));
        CHECK(fr::kParkedEntrance != Id(kA));
    }

    SUBCASE("a plan that leaves two answering is caught") {
        const std::vector<std::optional<fr::Guid>> entrances {Id(kA), Id(kA), Id(kB)};
        const std::vector<fr::EntranceWrite> partial {{2, Id(kA)}};
        CHECK_FALSE(fr::OnlyCarrierAnswersAfter(entrances, partial, 2, Id(kA)));
        CHECK(fr::AnsweringAfter(entrances, partial, Id(kA)) == 3);
        // The carrier not answering is caught too.
        const std::vector<fr::EntranceWrite> wrong {{0, Id(kB)}};
        CHECK_FALSE(fr::OnlyCarrierAnswersAfter(entrances, wrong, 2, Id(kA)));
    }
}

namespace {

// Frames of dt until the step matches (at most p_Max frames); the frames' steps before it are collected.
template <typename Pred>
fr::BlendStartStep RunUntil(fr::BlendStartClock& clock, double dt, Pred until, bool spawnEvent, bool readable,
                            bool intro, bool entered, fr::HeroBriefcase briefcase = fr::HeroBriefcase::No,
                            int max = 1000) {
    fr::BlendStartStep step;

    for (int i = 0; i < max; ++i) {
        step = clock.Advance(dt, spawnEvent, readable, intro, entered, briefcase);

        if (until(step))
            return step;
    }

    return step;
}

} // namespace

TEST_CASE("blend start clock: spawn, settle, conditions, one signal, reports") {
    fr::BlendStartClock clock;

    // 47 not there yet.
    fr::BlendStartStep step = clock.Advance(0.1, false, false, false, false);
    CHECK_FALSE(step.spawned);

    // HeroSpawn_Location and 47 readable: spawned at once, but no conditions before 1 s readable.
    step = clock.Advance(0.1, true, true, false, false);
    CHECK(step.spawned);
    CHECK_FALSE(step.conditions);
    CHECK_FALSE(step.signal);

    step = clock.Advance(0.5, true, true, false, false);
    CHECK_FALSE(step.conditions);
    step = clock.Advance(0.5, true, true, false, false);
    CHECK(step.conditions);
    CHECK_FALSE(step.signal);

    // The conditions settle, then the signal.
    step = clock.Advance(0.3, true, true, false, false);
    CHECK_FALSE(step.signal);
    step = clock.Advance(0.3, true, true, false, false);
    CHECK(step.signal);
    CHECK(clock.Signalled());
    CHECK_FALSE(clock.EnteredByConditions());

    step = clock.Advance(1.0, true, true, false, true);
    REQUIRE(step.report.has_value());
    CHECK(*step.report == doctest::Approx(1.0));
    CHECK_FALSE(step.signal);

    step = clock.Advance(2.0, true, true, false, true);
    REQUIRE(step.report.has_value());
    CHECK(*step.report == doctest::Approx(3.0));
    CHECK_FALSE(step.last);

    step = clock.Advance(7.0, true, true, false, true);
    REQUIRE(step.report.has_value());
    CHECK(*step.report == doctest::Approx(10.0));
    CHECK(step.last);
    CHECK(clock.Done());

    step = clock.Advance(1.0, true, true, false, true);
    CHECK_FALSE(step.report.has_value());
}

TEST_CASE("blend start clock: not entered 3 s after the signal: the result, never a second signal") {
    fr::BlendStartClock clock;
    int signals = 0;
    fr::BlendStartStep step;

    for (int i = 0; i < 200 && !clock.Done(); ++i) {
        step = clock.Advance(0.1, true, true, false, false);
        signals += step.signal ? 1 : 0;
    }

    CHECK(signals == 1);
    CHECK(clock.Done());
    CHECK(step.last);
    REQUIRE(step.report.has_value());
    CHECK(*step.report == doctest::Approx(3.0));
}

TEST_CASE("blend start clock: the conditions entered the setpiece: no signal") {
    fr::BlendStartClock clock;
    fr::BlendStartStep step =
        RunUntil(clock, 0.1, [](const fr::BlendStartStep& s) { return s.conditions; }, true, true, false, false);
    REQUIRE(step.conditions);

    // OnEntering came from the SetTrue.
    step = clock.Advance(0.1, true, true, false, true);
    CHECK(step.enteredByConditions);
    CHECK_FALSE(step.signal);
    CHECK(clock.EnteredByConditions());
    CHECK_FALSE(clock.Signalled());

    int signals = 0;

    for (int i = 0; i < 200 && !clock.Done(); ++i)
        signals += clock.Advance(0.1, true, true, false, true).signal ? 1 : 0;

    CHECK(signals == 0);
    CHECK(clock.Done());
}

TEST_CASE("blend start clock: without HeroSpawn_Location, 47 readable for a moment counts as spawned") {
    fr::BlendStartClock clock;
    CHECK_FALSE(clock.Advance(0.2, false, true, false, false).spawned);
    CHECK_FALSE(clock.Advance(0.2, false, false, false, false).spawned); // unreadable again: starts over
    CHECK_FALSE(clock.Advance(0.3, false, true, false, false).spawned);
    const fr::BlendStartStep step = clock.Advance(0.3, false, true, false, false);
    CHECK(step.spawned);
    CHECK_FALSE(step.conditions); // readable 0.6 s: not yet
}

TEST_CASE("blend start clock: the sequence bit set a moment after 47 is readable delays the signal") {
    // Miami: readable at 6.4 s, eHGS_InSequence ON at 6.6 s.
    fr::BlendStartClock clock;
    fr::BlendStartStep step = clock.Advance(0.1, true, true, false, false);
    CHECK(step.spawned);
    step = clock.Advance(0.2, true, true, true, false);
    CHECK_FALSE(step.conditions);

    for (int i = 0; i < 50; ++i)
        CHECK_FALSE(clock.Advance(0.1, true, true, true, false).conditions);

    step = clock.Advance(0.1, true, true, false, false);
    CHECK(step.conditions);
}

TEST_CASE("blend start clock: waits for an intro to end, gives up after 30 s") {
    fr::BlendStartClock clock;
    fr::BlendStartStep step = clock.Advance(0.1, true, true, true, false);
    CHECK(step.spawned);
    CHECK_FALSE(step.conditions);

    step = clock.Advance(5.0, true, true, true, false);
    CHECK_FALSE(step.conditions);
    step = clock.Advance(0.1, true, true, false, false);
    CHECK(step.conditions);

    fr::BlendStartClock stuck;
    stuck.Advance(0.1, true, true, true, false);
    step = stuck.Advance(31.0, true, true, true, false);
    REQUIRE(step.giveUp.has_value());
    CHECK(step.giveUpKind == fr::BlendGiveUp::SequenceStayed);
    CHECK(stuck.Done());
    CHECK_FALSE(stuck.Signalled());

    fr::BlendStartClock never;
    step = never.Advance(31.0, false, false, false, false);
    REQUIRE(step.giveUp.has_value());
    CHECK(step.giveUpKind == fr::BlendGiveUp::NeverReadable);
    CHECK(never.Done());
}

TEST_CASE("blend start clock: the give-up kind tells never readable from a sequence that stayed") {
    // Never readable for 30 s of 0.1 s frames.
    {
        fr::BlendStartClock clock;
        std::optional<fr::BlendStartStep> last;

        for (int frame = 0; frame < 400 && !clock.Done(); ++frame) {
            const fr::BlendStartStep step = clock.Advance(0.1, false, false, false, false);

            if (step.giveUp)
                last = step;
        }

        REQUIRE(last.has_value());
        CHECK(last->giveUpKind == fr::BlendGiveUp::NeverReadable);
    }

    // Spawned, then readable only in flashes shorter than a second: never readable for a second in a row.
    {
        fr::BlendStartClock clock;
        std::optional<fr::BlendStartStep> last;

        for (int frame = 0; frame < 600 && !clock.Done(); ++frame) {
            const fr::BlendStartStep step = clock.Advance(0.1, true, frame % 5 != 4, false, false);

            if (step.giveUp)
                last = step;
        }

        REQUIRE(last.has_value());
        CHECK(last->giveUpKind == fr::BlendGiveUp::NeverReadable);
    }

    // Readable all along, a sequence on him for 30 s.
    {
        fr::BlendStartClock clock;
        std::optional<fr::BlendStartStep> last;

        for (int frame = 0; frame < 600 && !clock.Done(); ++frame) {
            const fr::BlendStartStep step = clock.Advance(0.1, true, true, true, false);

            if (step.giveUp)
                last = step;
        }

        REQUIRE(last.has_value());
        CHECK(last->giveUpKind == fr::BlendGiveUp::SequenceStayed);
        CHECK_FALSE(clock.Signalled());
    }
}

TEST_CASE("blend start clock: the third tier traces, stops a sequence once, and signals once it ends") {
    fr::BlendStartClock clock(true);
    size_t traces = 0;
    int signals = 0;
    int stops = 0;
    double played = 0.0;

    // A sequence plays on 47 for the first 6 s; frames of 0.1 s.
    for (int frame = 0; frame < 200; ++frame) {
        played += 0.1;
        const bool intro = played < 6.0;
        const fr::BlendStartStep step = clock.Advance(0.1, true, true, intro, false);
        traces += step.trace ? 1 : 0;
        stops += step.stopIntro ? 1 : 0;

        if (step.signal) {
            CHECK(played >= 6.0);
            ++signals;
        }

        CHECK_FALSE(step.giveUp.has_value());
    }

    CHECK(signals == 1);
    CHECK(stops == 1);
    CHECK(clock.IntroStopped());
    // The first frame, then every 0.5 s up to 12 s (the frame landing on 12.0 may or may not count, by rounding).
    CHECK(traces >= 24);
    CHECK(traces <= 25);
    CHECK_FALSE(clock.Tracing());

    // The first two tiers: no trace.
    fr::BlendStartClock plain;
    CHECK_FALSE(plain.Advance(0.1, true, true, false, false).trace);
    CHECK_FALSE(plain.Tracing());

    // The first two tiers never stop a sequence.
    fr::BlendStartClock waits;
    CHECK_FALSE(waits.Advance(0.1, true, true, true, false).stopIntro);
    CHECK_FALSE(waits.Advance(0.1, true, true, true, false).stopIntro);
}

TEST_CASE("blend start: the entry is the path's; the briefcase check only words it") {
    using P = fr::BlendStartPath;
    constexpr fr::HeroBriefcase held = fr::HeroBriefcase::Holding;

    fr::BlendEntryChoice choice = fr::ChooseBlendEntry(P::AnimatedAfterHandout, held);
    CHECK(choice.entry == fr::BlendEntry::Animated);
    CHECK(choice.why == "animated entry: 47 holds a briefcase");

    // Expected but none came (or unknown): animated anyway, he stands on the floor.
    for (const fr::HeroBriefcase none : {fr::HeroBriefcase::No, fr::HeroBriefcase::Unknown}) {
        choice = fr::ChooseBlendEntry(P::AnimatedAfterHandout, none);
        CHECK(choice.entry == fr::BlendEntry::Animated);
        CHECK(choice.why.find("holds none") != std::string::npos);
    }

    // None expected: no-anim, a briefcase that shows up anyway only noted.
    choice = fr::ChooseBlendEntry(P::NoAnimNow, fr::HeroBriefcase::No);
    CHECK(choice.entry == fr::BlendEntry::NoAnim);
    CHECK(choice.why == "no-anim entry: no briefcase expected");
    choice = fr::ChooseBlendEntry(P::NoAnimNow, held);
    CHECK(choice.entry == fr::BlendEntry::NoAnim);
    CHECK(choice.why.find("UNEXPECTED") != std::string::npos);

    // A root without DEBUG_EnterSafeZone: no-anim, held or not.
    CHECK(fr::ChooseBlendEntry(P::NoAnimAfterHandout, held).entry == fr::BlendEntry::NoAnim);
    CHECK(fr::ChooseBlendEntry(P::NoAnimAfterHandout, fr::HeroBriefcase::No).entry == fr::BlendEntry::NoAnim);

    // The root inputs (hips_tmpl.txt:135-137).
    CHECK(std::string(fr::BlendEntryInput(fr::BlendEntry::NoAnim)) == "EnterSafeZoneNoAnim");
    CHECK(std::string(fr::BlendEntryInput(fr::BlendEntry::Animated)) == "DEBUG_EnterSafeZone");
}

TEST_CASE("blend start: a briefcase expected before the spawn: packed only, else unknown or no") {
    using E = fr::BriefcaseExpected;
    fr::BriefcaseExpectFacts facts;

    // Judged, nothing packed is a briefcase item, the mod delivers none.
    fr::BriefcaseExpectation verdict = fr::JudgeBriefcaseExpected(facts);
    CHECK(verdict.expected == E::No);
    CHECK(verdict.why.find("random_loadout_holsterable_only on") != std::string::npos);

    // The mod may deliver one, its plan not made yet: no (the loadout's blend hold keeps it out of the blend).
    facts.modDelivers = true;
    verdict = fr::JudgeBriefcaseExpected(facts);
    CHECK(verdict.expected == E::No);
    CHECK(verdict.why == "no packed briefcase item; a briefcase item the mod delivers is held by the loadout's blend "
                         "hold until 47 leaves the blend");

    // The mod's plan picks one (the 2026-12-01 log's TAC-4): still no, the item named.
    facts.modBriefcase = "\"(AR) TAC-4 Auto Luxurious\"";
    verdict = fr::JudgeBriefcaseExpected(facts);
    CHECK(verdict.expected == E::No);
    CHECK(verdict.why == "no packed briefcase item; the mod's briefcase item \"(AR) TAC-4 Auto Luxurious\" is held by "
                         "the loadout's blend hold until 47 leaves the blend");

    // The packed items unread: unknown, the mod's item still only noted.
    facts.unread = "no departure snapshot";
    verdict = fr::JudgeBriefcaseExpected(facts);
    CHECK(verdict.expected == E::Unknown);
    CHECK(verdict.why.find("TAC-4") != std::string::npos);

    // The same plan with the mod's delivery off is not mentioned.
    facts.unread.reset();
    facts.modDelivers = false;
    verdict = fr::JudgeBriefcaseExpected(facts);
    CHECK(verdict.expected == E::No);
    CHECK(verdict.why.find("TAC-4") == std::string::npos);

    // A packed briefcase item (Miami's Shashka): yes.
    fr::BriefcaseExpectFacts packed;
    packed.packedBriefcases = {"\"(AR) Shashka A33 Covert\""};
    packed.packedUnjudged = 2;
    verdict = fr::JudgeBriefcaseExpected(packed);
    CHECK(verdict.expected == E::Yes);
    CHECK(verdict.why.find("packed briefcase item \"(AR) Shashka A33 Covert\"") == 0);

    // A packed id not in pro.repo, none judged a briefcase item: unknown.
    packed.packedBriefcases.clear();
    CHECK(fr::JudgeBriefcaseExpected(packed).expected == E::Unknown);

    // A packed poison (ITEMSIZE_SMALL, eUndecided: the game pockets it) and a pistol: no
    // briefcase item, judged as the mod judges the packed items (IsBriefcaseItem).
    fr::LoadoutItem poison;
    poison.name = "(Poison) Lethal Poison";
    poison.icon = "poison";
    poison.traits = {"poison", "consumable_poison"};
    poison.itemSize = "ITEMSIZE_SMALL";
    poison.holster = "eUndecided";
    fr::LoadoutItem pistol;
    pistol.name = "(Pistol) ICA 19";
    pistol.icon = "pistol";
    pistol.traits = {"pistol"};
    pistol.itemSize = "ITEMSIZE_SMALL";
    pistol.holster = "eHolsteringAllowed";
    fr::BriefcaseExpectFacts pocketed;
    for (const fr::LoadoutItem& item : {poison, pistol}) {
        if (fr::IsBriefcaseItem(item, true))
            pocketed.packedBriefcases.push_back("\"" + item.name + "\"");
    }
    CHECK(pocketed.packedBriefcases.empty());
    CHECK(fr::JudgeBriefcaseExpected(pocketed).expected == E::No);

    // The packed items unread: unknown.
    fr::BriefcaseExpectFacts unread;
    unread.unread = "no departure snapshot";
    verdict = fr::JudgeBriefcaseExpected(unread);
    CHECK(verdict.expected == E::Unknown);
    CHECK(verdict.why == "the packed items could not be judged: no departure snapshot");

    CHECK(std::string(fr::BriefcaseExpectedName(E::No)) == "no");
    CHECK(std::string(fr::BriefcaseExpectedName(E::Yes)) == "yes");
    CHECK(std::string(fr::BriefcaseExpectedName(E::Unknown)) == "unknown");
}

TEST_CASE("blend start: the start: the root at once, else the hero point and the animated entry after the wait") {
    using E = fr::BriefcaseExpected;
    using P = fr::BlendStartPath;

    const fr::BlendSpotPins both = fr::kBlendDefaultPins;
    const fr::BlendSpotPins noAnimOnly = *fr::BlendSpotEntry("Setpiece_HIPS_Kneel_Leaves");
    const fr::BlendSpotPins animatedOnly = *fr::BlendSpotEntry("Setpiece_Hips_Stand_Table_Drink_05");

    // None expected: the root (the target), no wait.
    fr::BlendStartChoice choice = fr::ChooseBlendStart(E::No, both, 0.98);
    CHECK(choice.path == P::NoAnimNow);
    CHECK_FALSE(choice.heroPoint);

    // Expected or unknown: the hero point (Miami's 0.98 m from the root).
    for (const E expected : {E::Yes, E::Unknown}) {
        choice = fr::ChooseBlendStart(expected, both, 0.98);
        CHECK(choice.path == P::AnimatedAfterHandout);
        CHECK(choice.heroPoint);
    }

    // No hero point, or one too far: the root, still animated after the wait (logged as a fallback).
    choice = fr::ChooseBlendStart(E::Yes, both, std::nullopt);
    CHECK(choice.path == P::AnimatedAfterHandout);
    CHECK_FALSE(choice.heroPoint);
    CHECK(choice.why.find("FALLBACK") != std::string::npos);
    choice = fr::ChooseBlendStart(E::Yes, both, fr::kBlendHeroPointMaxDistance + 0.5);
    CHECK_FALSE(choice.heroPoint);
    CHECK(choice.why.find("FALLBACK") != std::string::npos);

    // A root without DEBUG_EnterSafeZone (Kneel_Leaves): the root and the no-anim entry after the wait.
    choice = fr::ChooseBlendStart(E::Yes, noAnimOnly, 0.5);
    CHECK(choice.path == P::NoAnimAfterHandout);
    CHECK_FALSE(choice.heroPoint);
    CHECK(fr::ChooseBlendStart(E::No, noAnimOnly, 0.5).path == P::NoAnimNow);

    // A root without EnterSafeZoneNoAnim (Stand_Table_Drink): the animated entry on both paths, from the hero point;
    // at once when none is expected, after the wait otherwise.
    choice = fr::ChooseBlendStart(E::No, animatedOnly, 0.98);
    CHECK(choice.path == P::AnimatedNow);
    CHECK(choice.heroPoint);
    choice = fr::ChooseBlendStart(E::No, animatedOnly, std::nullopt);
    CHECK(choice.path == P::AnimatedNow);
    CHECK_FALSE(choice.heroPoint);
    CHECK(choice.why.find("FALLBACK") != std::string::npos);
    for (const E expected : {E::Yes, E::Unknown}) {
        choice = fr::ChooseBlendStart(expected, animatedOnly, 0.98);
        CHECK(choice.path == P::AnimatedAfterHandout);
        CHECK(choice.heroPoint);
    }
    CHECK(std::string(fr::BlendStartPathName(P::AnimatedNow)) == "animated entry at once");

    // Every blend spot has a hero point; nine use Kneel_Leaves.
    size_t kneel = 0;
    for (const fr::BlendSpot& spot : fr::BlendSpots()) {
        CHECK((spot.hero.x != 0.0f || spot.hero.y != 0.0f || spot.hero.z != 0.0f));
        kneel += fr::ToLower(spot.name).find("kneel_leaves") != std::string::npos ? 1 : 0;
    }
    CHECK(kneel == 9); // Whittleton Creek 1 + 6 probe-only, Dartmoor 1 + 1 probe-only

    CHECK(std::string(fr::BlendStartPathName(P::NoAnimNow)) == "no-anim entry at once");
}

TEST_CASE("blend start: the entry inputs per template") {
    const auto pin = [](const char* name) { return name ? std::string(name) : std::string("none"); };

    // Stand_Table_Drink: no EnterSafeZoneNoAnim; EnterSafeZone_FrenchMartini on both paths.
    for (const char* drink : {"Setpiece_Hips_Stand_Table_Drink_03", "Setpiece_Hips_Stand_Table_Drink_04",
                              "Setpiece_Hips_Stand_Table_Drink_05"}) {
        const std::optional<fr::BlendSpotPins> pins = fr::BlendSpotEntry(drink);
        REQUIRE(pins);
        CHECK(pin(pins->noAnim) == "none");
        CHECK(pin(pins->animated) == "EnterSafeZone_FrenchMartini");
        CHECK(std::string(fr::BlendSpotEntryPin(*pins, fr::BlendEntry::NoAnim)) == "EnterSafeZone_FrenchMartini");
        CHECK(std::string(fr::BlendSpotEntryPin(*pins, fr::BlendEntry::Animated)) == "EnterSafeZone_FrenchMartini");
        for (const fr::BriefcaseExpected expected :
             {fr::BriefcaseExpected::No, fr::BriefcaseExpected::Yes, fr::BriefcaseExpected::Unknown}) {
            const fr::BlendStartPath path = fr::ChooseBlendStart(expected, *pins, 0.9).path;
            const fr::BlendEntry entry = fr::ChooseBlendEntry(path, fr::HeroBriefcase::No).entry;
            CHECK(std::string(fr::BlendSpotEntryPin(*pins, entry)) == "EnterSafeZone_FrenchMartini");
        }
    }
    // Stand_Table (no drink) has both.
    CHECK(pin(fr::BlendSpotEntry("Setpiece_Hips_Stand_Table_02")->noAnim) == "EnterSafeZoneNoAnim");

    // Haven's deckchair_b: DEBUG_EnterSafeZone only; the plain deckchair has both.
    const fr::BlendSpotPins deckB = *fr::BlendSpotEntry("setpiece_hips_lie_deckchair_b");
    CHECK(pin(deckB.noAnim) == "none");
    CHECK(pin(deckB.animated) == "DEBUG_EnterSafeZone");
    CHECK(std::string(fr::BlendSpotEntryPin(deckB, fr::BlendEntry::NoAnim)) == "DEBUG_EnterSafeZone");
    const fr::BlendSpotPins deck = *fr::BlendSpotEntry("Setpiece_Hips_Lie_Deckchair");
    CHECK(pin(deck.noAnim) == "EnterSafeZoneNoAnim");
    CHECK(pin(deck.animated) == "DEBUG_EnterSafeZone");

    // No animated entry: Kneel_Leaves, Meditate_Ground, Haven's massage table.
    for (const char* name : {"Setpiece_HIPS_Kneel_Leaves", "Setpiece_HIPS_Kneel_Leaves_06",
                             "Setpiece_Hips_Meditate_Ground", "Setpiece_Opulent_Hips_Lie_Massage"}) {
        const fr::BlendSpotPins pins = *fr::BlendSpotEntry(name);
        CHECK_MESSAGE(pin(pins.noAnim) == "EnterSafeZoneNoAnim", name);
        CHECK_MESSAGE(pin(pins.animated) == "none", name);
        CHECK(std::string(fr::BlendSpotEntryPin(pins, fr::BlendEntry::Animated)) == "EnterSafeZoneNoAnim");
    }

    // Both, as most have.
    for (const char* name : {"Setpiece_Hips_Sit_Read Newspaper 8", "Setpiece_LIP_Roleplay_Lean_01"}) {
        const fr::BlendSpotPins pins = *fr::BlendSpotEntry(name);
        CHECK(pin(pins.noAnim) == "EnterSafeZoneNoAnim");
        CHECK(pin(pins.animated) == "DEBUG_EnterSafeZone");
    }

    // Chongqing's LIP umbrella: the no-anim entry vanilla uses, no animated one assumed.
    const fr::BlendSpotPins umbrella = *fr::BlendSpotEntry("Setpiece_Rat_LIP_Umbrella");
    CHECK(pin(umbrella.noAnim) == "EnterSafeZoneNoAnim");
    CHECK(pin(umbrella.animated) == "none");
    // Berlin's Lean_100CM: both, as lip_roleplay_lean.
    const fr::BlendSpotPins lean100 = *fr::BlendSpotEntry("Setpiece_LIP_Roleplay_Lean_100CM");
    CHECK(pin(lean100.noAnim) == "EnterSafeZoneNoAnim");
    CHECK(pin(lean100.animated) == "DEBUG_EnterSafeZone");

    // The 2026-12-02 dumps: DrinkWine takes both (not stand_table_drink's FrenchMartini only); Yoga and PlayChess
    // only DEBUG_EnterSafeZone.
    const fr::BlendSpotPins wine = *fr::BlendSpotEntry("Setpiece_Hips_Stand_Table_DrinkWine_100cm_01");
    CHECK(pin(wine.noAnim) == "EnterSafeZoneNoAnim");
    CHECK(pin(wine.animated) == "DEBUG_EnterSafeZone");
    for (const char* name : {"Setpiece_Hokaido_HIPS_Yoga", "Setpiece_Colombia_Hips_PlayChess"}) {
        const fr::BlendSpotPins pins = *fr::BlendSpotEntry(name);
        CHECK(pin(pins.noAnim) == "none");
        CHECK(pin(pins.animated) == "DEBUG_EnterSafeZone");
    }

    // An unknown template kind is not guessed.
    CHECK_FALSE(fr::BlendSpotEntry("Setpiece_Hips_Sit_Bed"));
    CHECK_FALSE(fr::BlendSpotEntry(""));

    // Every blend spot's template is known, and its root has at least one entry input.
    for (const fr::BlendSpot& spot : fr::BlendSpots()) {
        const std::optional<fr::BlendSpotPins> pins = fr::BlendSpotEntry(spot.name);
        CHECK_MESSAGE(pins.has_value(), (std::string(spot.name) + ": unknown template kind; add it to BlendSpotEntry"));
        if (pins)
            CHECK_MESSAGE((pins->noAnim || pins->animated), std::string(spot.name));
    }
}

TEST_CASE("blend start clock: no briefcase expected, no no-anim entry: the animated entry at once") {
    fr::BlendHandoutFacts handout;
    handout.packed = 9;
    handout.handedOut = 2;
    fr::BlendStartClock clock(false, fr::BlendStartPath::AnimatedNow);
    fr::BlendStartStep step = clock.Advance(0.1, true, true, false, false, fr::HeroBriefcase::No, handout);
    REQUIRE(step.spawned);
    step = clock.Advance(1.0, true, true, false, false, fr::HeroBriefcase::No, handout);
    REQUIRE(step.conditions);
    step = clock.Advance(0.6, true, true, false, false, fr::HeroBriefcase::No, handout);
    REQUIRE(step.signal);
    CHECK_FALSE(step.handoutWait);
    CHECK(step.entry.entry == fr::BlendEntry::Animated);
    CHECK(clock.Entry() == fr::BlendEntry::Animated);
}

TEST_CASE("blend start clock: no briefcase expected: the signal at once, never a hand-out wait") {
    fr::BlendHandoutFacts handout;
    handout.packed = 9;
    handout.handedOut = 2;
    fr::BlendStartClock clock; // NoAnimNow
    fr::BlendStartStep step = clock.Advance(0.1, true, true, false, false, fr::HeroBriefcase::No, handout);
    REQUIRE(step.spawned);
    step = clock.Advance(1.0, true, true, false, false, fr::HeroBriefcase::No, handout);
    REQUIRE(step.conditions);
    step = clock.Advance(0.6, true, true, false, false, fr::HeroBriefcase::No, handout);
    REQUIRE(step.signal);
    CHECK_FALSE(step.handoutWait);
    CHECK_FALSE(step.wait.has_value());
    CHECK(step.entry.entry == fr::BlendEntry::NoAnim);
    CHECK(clock.HandoutWaited() == doctest::Approx(0.0));

    // A briefcase after it: no second signal.
    int signals = 0;
    for (int i = 0; i < 200 && !clock.Done(); ++i)
        signals += clock.Advance(0.1, true, true, false, false, fr::HeroBriefcase::Holding, handout).signal ? 1 : 0;
    CHECK(signals == 0);
}

TEST_CASE("blend start clock: a briefcase in 47's hands: the conditions, then one animated signal") {
    constexpr fr::HeroBriefcase held = fr::HeroBriefcase::Holding;
    fr::BlendStartClock clock(false, fr::BlendStartPath::AnimatedAfterHandout);
    fr::BlendStartStep step = clock.Advance(0.1, true, true, false, false, held);
    CHECK(step.spawned);
    CHECK_FALSE(step.giveUp.has_value());

    // Spawned with it (Mumbai's packed Oil Canister in an ICA Briefcase): the conditions as usual, nothing given up.
    step = clock.Advance(1.0, true, true, false, false, held);
    CHECK(step.conditions);
    CHECK_FALSE(step.signal);
    CHECK_FALSE(step.giveUp.has_value());

    step = clock.Advance(0.6, true, true, false, false, held);
    REQUIRE(step.signal);
    CHECK(step.entry.entry == fr::BlendEntry::Animated);
    CHECK(step.entry.why == "animated entry: 47 holds a briefcase");
    CHECK(clock.Signalled());
    CHECK(clock.Entry() == fr::BlendEntry::Animated);

    // Never a second signal, whatever the briefcase does after.
    int signals = 0;

    for (int i = 0; i < 300 && !clock.Done(); ++i) {
        step = clock.Advance(0.1, true, true, false, false, i % 2 ? held : fr::HeroBriefcase::No);
        signals += step.signal ? 1 : 0;
        CHECK_FALSE(step.giveUp.has_value());
    }

    CHECK(signals == 0);
    CHECK(clock.Done());
}

TEST_CASE("blend start clock: not entered after the animated entry: the reports run to 10 s, one signal") {
    fr::BlendStartClock clock(false, fr::BlendStartPath::AnimatedAfterHandout);
    fr::BlendStartStep step = RunUntil(
        clock, 0.1, [](const fr::BlendStartStep& s) { return s.signal; }, true, true, false, false,
        fr::HeroBriefcase::Holding);
    REQUIRE(step.signal);
    REQUIRE(step.entry.entry == fr::BlendEntry::Animated);

    std::vector<double> reports;
    int signals = 0;

    for (int i = 0; i < 300 && !clock.Done(); ++i) {
        step = clock.Advance(0.1, true, true, false, false, fr::HeroBriefcase::Holding);
        signals += step.signal ? 1 : 0;

        if (step.report)
            reports.push_back(*step.report);
    }

    CHECK(signals == 0);
    REQUIRE(reports.size() == 3);
    CHECK(reports.back() == doctest::Approx(10.0));
    CHECK(step.last);
}

TEST_CASE("blend start clock: the briefcase path: animated whatever the check on the signal's frame") {
    // Held for a moment after the spawn, gone by the signal: still animated (he stands on the floor).
    fr::BlendStartClock gone(false, fr::BlendStartPath::AnimatedAfterHandout);
    gone.Advance(0.1, true, true, false, false, fr::HeroBriefcase::Holding);
    fr::BlendStartStep step = gone.Advance(1.0, true, true, false, false, fr::HeroBriefcase::Holding);
    CHECK(step.conditions);
    step = gone.Advance(0.6, true, true, false, false, fr::HeroBriefcase::No);
    REQUIRE(step.signal);
    CHECK(step.entry.entry == fr::BlendEntry::Animated);
    CHECK(gone.Entry() == fr::BlendEntry::Animated);

    // Unknown at the signal: animated.
    fr::BlendStartClock unknown(false, fr::BlendStartPath::AnimatedAfterHandout);
    step = RunUntil(
        unknown, 0.1, [](const fr::BlendStartStep& s) { return s.signal; }, true, true, false, false,
        fr::HeroBriefcase::Unknown);
    REQUIRE(step.signal);
    CHECK(step.entry.entry == fr::BlendEntry::Animated);

    // A root without DEBUG_EnterSafeZone: no-anim, held or not.
    fr::BlendStartClock kneel(false, fr::BlendStartPath::NoAnimAfterHandout);
    step = RunUntil(
        kneel, 0.1, [](const fr::BlendStartStep& s) { return s.signal; }, true, true, false, false,
        fr::HeroBriefcase::Holding);
    REQUIRE(step.signal);
    CHECK(step.entry.entry == fr::BlendEntry::NoAnim);

    // The conditions entered the setpiece, then a briefcase: entered stands, no signal at all.
    fr::BlendStartClock entered(false, fr::BlendStartPath::AnimatedAfterHandout);
    step = RunUntil(entered, 0.1, [](const fr::BlendStartStep& s) { return s.conditions; }, true, true, false, false);
    REQUIRE(step.conditions);
    step = entered.Advance(0.1, true, true, false, true, fr::HeroBriefcase::Holding);
    CHECK(step.enteredByConditions);
    CHECK_FALSE(step.signal);
    CHECK_FALSE(entered.Signalled());
}

TEST_CASE("blend start: 47 holds a briefcase when any source says so") {
    fr::HeroBriefcaseFacts facts;

    // Nothing to ask: unknown (the blend goes ahead).
    fr::HeroBriefcaseVerdict verdict = fr::JudgeHeroBriefcase(facts);
    CHECK(verdict.held == fr::HeroBriefcase::Unknown);
    CHECK(verdict.why == "\"Hero Holding Suitcase\" not found; ICA Briefcases by the item events: 0");

    // The condition found, no pin this scene and no value: no briefcase.
    facts.conditionFound = true;
    verdict = fr::JudgeHeroBriefcase(facts);
    CHECK(verdict.held == fr::HeroBriefcase::No);
    CHECK(verdict.why == "\"Hero Holding Suitcase\" m_bValue not read, its last pin none this scene; ICA Briefcases "
                         "by the item events: 0");

    // Its OnTrue.
    facts.conditionPin = true;
    verdict = fr::JudgeHeroBriefcase(facts);
    CHECK(verdict.held == fr::HeroBriefcase::Holding);
    CHECK(verdict.why.find("its last pin OnTrue") != std::string::npos);

    // Its OnFalse after it.
    facts.conditionPin = false;
    CHECK(fr::JudgeHeroBriefcase(facts).held == fr::HeroBriefcase::No);

    // Its value true, whatever the pin.
    facts.conditionValue = true;
    verdict = fr::JudgeHeroBriefcase(facts);
    CHECK(verdict.held == fr::HeroBriefcase::Holding);
    CHECK(verdict.why == "\"Hero Holding Suitcase\" m_bValue true, its last pin OnFalse; ICA Briefcases by the item "
                         "events: 0");

    // Its value false and a stale OnTrue: any one source is enough (a wrong "holding" only costs the blend).
    facts.conditionValue = false;
    facts.conditionPin = true;
    CHECK(fr::JudgeHeroBriefcase(facts).held == fr::HeroBriefcase::Holding);

    // The item events alone, the condition not found.
    fr::HeroBriefcaseFacts events;
    events.ledgerBriefcases = 1;
    CHECK(fr::JudgeHeroBriefcase(events).held == fr::HeroBriefcase::Holding);

    // A value read without the entity flag still answers.
    fr::HeroBriefcaseFacts value;
    value.conditionValue = false;
    CHECK(fr::JudgeHeroBriefcase(value).held == fr::HeroBriefcase::No);

    CHECK(std::string(fr::HeroBriefcaseName(fr::HeroBriefcase::Holding)) == "HOLDS A BRIEFCASE");
    CHECK(std::string(fr::HeroBriefcaseName(fr::HeroBriefcase::No)) == "no briefcase");
    CHECK(std::string(fr::HeroBriefcaseName(fr::HeroBriefcase::Unknown)) == "unknown");
}

TEST_CASE("blend start hand-out wait: nothing packed, a briefcase, settled, the cap, a stall") {
    using W = fr::EntryWait;
    constexpr fr::HeroBriefcase no = fr::HeroBriefcase::No;
    constexpr fr::HeroBriefcase held = fr::HeroBriefcase::Holding;

    // Nothing packed: no wait, whatever else.
    fr::BlendHandoutFacts none;
    CHECK(fr::JudgeEntryWait(none, 0.0, no) == W::GoNothingPacked);
    CHECK(fr::JudgeEntryWait(none, 0.0, held) == W::GoNothingPacked);

    // Items packed, the hand-out still running: wait (an unknown count waits too).
    fr::BlendHandoutFacts running;
    running.packed = 9;
    running.handedOut = 5;
    CHECK(fr::JudgeEntryWait(running, 0.0, no) == W::Wait);
    CHECK(fr::JudgeEntryWait(running, 5.9, fr::HeroBriefcase::Unknown) == W::Wait);
    fr::BlendHandoutFacts unknown;
    unknown.packed.reset();
    CHECK(fr::JudgeEntryWait(unknown, 1.0, no) == W::Wait);

    // The cap: signaled anyway.
    CHECK(fr::JudgeEntryWait(running, fr::kBlendHandoutWaitSeconds, no) == W::GoTimeout);
    CHECK(fr::JudgeEntryWait(unknown, 7.0, no) == W::GoTimeout);

    // A briefcase in his hands: it came, go at once.
    CHECK(fr::JudgeEntryWait(running, 0.5, held) == W::GoBriefcase);

    // OnDone: settle, then go (OnDone long before the wait: go at once).
    fr::BlendHandoutFacts done = running;
    done.handedOut = 9;
    done.sinceDone = 0.2;
    CHECK(fr::JudgeEntryWait(done, 0.8, no) == W::Settle);
    CHECK(fr::JudgeEntryWait(done, 0.8, held) == W::GoBriefcase);
    done.sinceDone = fr::kBlendHandoutSettleSeconds;
    CHECK(fr::JudgeEntryWait(done, 0.0, no) == W::GoSettled);
    done.sinceDone = 30.0;
    CHECK(fr::JudgeEntryWait(done, 0.0, no) == W::GoSettled);

    // A stall: no OnDone will come.
    fr::BlendHandoutFacts stalled = running;
    stalled.stalled = true;
    CHECK(fr::JudgeEntryWait(stalled, 0.1, no) == W::GoStalled);

    CHECK_FALSE(fr::EntryWaitGoes(W::Wait));
    CHECK_FALSE(fr::EntryWaitGoes(W::Settle));
    CHECK(fr::EntryWaitGoes(W::GoNothingPacked));
    CHECK(fr::EntryWaitGoes(W::GoBriefcase));
    CHECK(fr::EntryWaitGoes(W::GoSettled));
    CHECK(fr::EntryWaitGoes(W::GoStalled));
    CHECK(fr::EntryWaitGoes(W::GoTimeout));
    CHECK(std::string(fr::EntryWaitName(W::Wait)) == "waiting for the packed items' hand-out (its OnDone)");
}

TEST_CASE("blend start hand-out wait: the hand-out as log text") {
    fr::BlendHandoutFacts facts;
    facts.packed = 9;
    facts.handedOut = 7;
    CHECK(fr::DescribeBlendHandout(facts) == "packed 9, handed out 7, no OnDone yet");
    facts.handedOut = 9;
    facts.sinceDone = 0.3;
    facts.stalled = true;
    CHECK(fr::DescribeBlendHandout(facts) == "packed 9, handed out 9, OnDone 0.3 s ago, STALLED");
    facts.packed.reset();
    facts.sinceDone.reset();
    facts.stalled = false;
    CHECK(fr::DescribeBlendHandout(facts) == "packed unknown, handed out 9, no OnDone yet");
}

namespace {

// A clock past spawn and the conditions, on the frame the signal would go (the wait starts there).
fr::BlendStartStep ToHandoutWait(fr::BlendStartClock& clock, const fr::BlendHandoutFacts& handout) {
    fr::BlendStartStep step = clock.Advance(0.1, true, true, false, false, fr::HeroBriefcase::No, handout);
    REQUIRE(step.spawned);
    step = clock.Advance(1.0, true, true, false, false, fr::HeroBriefcase::No, handout);
    REQUIRE(step.conditions);
    return clock.Advance(0.6, true, true, false, false, fr::HeroBriefcase::No, handout);
}

} // namespace

TEST_CASE("blend start clock: the signal waits for the hand-out's OnDone and the settle (Miami)") {
    fr::BlendHandoutFacts handout;
    handout.packed = 9;
    handout.handedOut = 5;
    fr::BlendStartClock clock(false, fr::BlendStartPath::AnimatedAfterHandout);
    fr::BlendStartStep step = ToHandoutWait(clock, handout);
    CHECK(step.handoutWait);
    REQUIRE(step.wait.has_value());
    CHECK(*step.wait == fr::EntryWait::Wait);
    CHECK_FALSE(step.signal);
    CHECK_FALSE(clock.Signalled());

    // Items #6-#9, then OnDone: settling.
    step = clock.Advance(0.8, true, true, false, false, fr::HeroBriefcase::No, handout);
    CHECK_FALSE(step.handoutWait);
    CHECK(*step.wait == fr::EntryWait::Wait);
    handout.handedOut = 9;
    handout.sinceDone = 0.0;
    step = clock.Advance(0.1, true, true, false, false, fr::HeroBriefcase::No, handout);
    CHECK(*step.wait == fr::EntryWait::Settle);
    CHECK_FALSE(step.signal);

    // No briefcase came within the settle: the animated entry anyway (47 stands on the floor).
    handout.sinceDone = 1.0;
    step = clock.Advance(0.9, true, true, false, false, fr::HeroBriefcase::No, handout);
    REQUIRE(step.signal);
    CHECK(*step.wait == fr::EntryWait::GoSettled);
    CHECK(step.entry.entry == fr::BlendEntry::Animated);
    CHECK(clock.HandoutWaited() == doctest::Approx(1.8));

    // One signal only.
    int signals = 0;
    for (int i = 0; i < 200; ++i)
        signals += clock.Advance(0.1, true, true, false, true, fr::HeroBriefcase::No, handout).signal ? 1 : 0;
    CHECK(signals == 0);
}

TEST_CASE("blend start clock: the briefcase after OnDone ends the wait with the animated entry") {
    fr::BlendHandoutFacts handout;
    handout.packed = 9;
    handout.handedOut = 9;
    handout.sinceDone = 0.0;
    fr::BlendStartClock clock(false, fr::BlendStartPath::AnimatedAfterHandout);
    fr::BlendStartStep step = ToHandoutWait(clock, handout);
    CHECK(*step.wait == fr::EntryWait::Settle);

    // "Hero Holding Suitcase" OnTrue 0.2 s after OnDone.
    handout.sinceDone = 0.2;
    step = clock.Advance(0.2, true, true, false, false, fr::HeroBriefcase::Holding, handout);
    REQUIRE(step.signal);
    CHECK(*step.wait == fr::EntryWait::GoBriefcase);
    CHECK(step.entry.entry == fr::BlendEntry::Animated);
    CHECK(clock.Entry() == fr::BlendEntry::Animated);
}

TEST_CASE("blend start clock: a hand-out that never finishes: signaled at the cap") {
    fr::BlendHandoutFacts handout;
    handout.packed.reset(); // unknown: waited for
    fr::BlendStartClock clock(false, fr::BlendStartPath::AnimatedAfterHandout);
    fr::BlendStartStep step = ToHandoutWait(clock, handout);
    CHECK(step.handoutWait);
    CHECK_FALSE(step.signal);

    int frames = 0;
    while (!step.signal && frames < 1000) {
        step = clock.Advance(0.1, true, true, false, false, fr::HeroBriefcase::No, handout);
        ++frames;
    }
    REQUIRE(step.signal);
    CHECK(*step.wait == fr::EntryWait::GoTimeout);
    CHECK(clock.HandoutWaited() == doctest::Approx(fr::kBlendHandoutWaitSeconds).epsilon(0.02));
    CHECK(step.entry.entry == fr::BlendEntry::Animated);
}

TEST_CASE("blend start clock: nothing packed: no wait; entered during the wait: no signal") {
    fr::BlendStartClock clock(false, fr::BlendStartPath::AnimatedAfterHandout);
    fr::BlendStartStep step = ToHandoutWait(clock, fr::BlendHandoutFacts {});
    CHECK(step.handoutWait);
    REQUIRE(step.signal);
    CHECK(*step.wait == fr::EntryWait::GoNothingPacked);
    CHECK(clock.HandoutWaited() == doctest::Approx(0.0));

    fr::BlendHandoutFacts handout;
    handout.packed = 3;
    fr::BlendStartClock entered(false, fr::BlendStartPath::AnimatedAfterHandout);
    step = ToHandoutWait(entered, handout);
    CHECK_FALSE(step.signal);
    step = entered.Advance(0.1, true, true, false, true, fr::HeroBriefcase::No, handout);
    CHECK(step.enteredByConditions);
    CHECK_FALSE(step.signal);
    CHECK(entered.EnteredByConditions());
    CHECK_FALSE(entered.Signalled());
}
