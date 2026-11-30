#include "doctest.h"

#include "NpcDown.h"

#include <vector>

TEST_CASE("DownWatch reports an actor seen alive going dead once") {
    fr::DownWatch watch;
    CHECK_FALSE(watch.Observe(1, true));
    CHECK_FALSE(watch.Observe(1, true));
    const auto down = watch.Observe(1, false);
    REQUIRE(down);
    CHECK(*down == fr::DownKind::Dead);
    CHECK_FALSE(watch.Observe(1, false));
    CHECK_FALSE(watch.Observe(1, false));
    CHECK(watch.Watched() == 1);
}

TEST_CASE("DownWatch only counts an actor first seen dead") {
    fr::DownWatch watch;
    CHECK_FALSE(watch.Observe(7, false));
    CHECK_FALSE(watch.Observe(7, false));
    CHECK(watch.DeadAtFirstSight() == 1);
    CHECK_FALSE(watch.MarkPacified(7));
}

TEST_CASE("DownWatch watches an actor alive again afresh") {
    fr::DownWatch watch;
    watch.Observe(3, true);
    CHECK(watch.Observe(3, false));
    CHECK_FALSE(watch.Observe(3, true));
    CHECK(watch.Observe(3, false));
}

TEST_CASE("DownWatch reports a pacify once, and a later death too") {
    fr::DownWatch watch;
    watch.Observe(5, true);
    CHECK(watch.MarkPacified(5));
    CHECK_FALSE(watch.MarkPacified(5));
    CHECK_FALSE(watch.MarkPacified(6)); // not watched
    CHECK(watch.Observe(5, false));
}

TEST_CASE("DownWatch stops watching new actors at the cap") {
    fr::DownWatch watch;

    for (uint64_t i = 0; i < fr::kNpcDownMaxWatched; ++i)
        watch.Observe(i, true);

    CHECK_FALSE(watch.Observe(fr::kNpcDownMaxWatched, true));
    CHECK_FALSE(watch.Observe(fr::kNpcDownMaxWatched, false));
    CHECK(watch.NotWatched() == 2);
    CHECK_FALSE(watch.Watches(fr::kNpcDownMaxWatched));
    CHECK(watch.Observe(0, false)); // the watched ones still report

    watch.Reset();
    CHECK(watch.Watched() == 0);
    CHECK(watch.NotWatched() == 0);
}

TEST_CASE("Pacify events and their repository id") {
    CHECK(fr::IsPacifyEventName("Pacify"));
    CHECK_FALSE(fr::IsPacifyEventName("Kill"));
    CHECK_FALSE(fr::IsPacifyEventName("pacify"));

    const auto a = *fr::ParseGuid("11111111-2222-3333-4444-555555555555");
    const auto b = *fr::ParseGuid("aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee");
    const std::vector<fr::GuidValue> values {{"OutfitRepositoryId", a}, {"RepositoryId", b}};
    const auto repo = fr::EventRepositoryId(values);
    REQUIRE(repo);
    CHECK(*repo == b);
    CHECK_FALSE(fr::EventRepositoryId(std::vector<fr::GuidValue> {{"OutfitRepositoryId", a}}));
}

TEST_CASE("FormatNpcDown, every fact known") {
    fr::NpcDownFacts facts;
    facts.name = "\"Guard 12\"";
    facts.id = 0xfeed0000beefULL;
    facts.actorType = "guard";
    facts.repo = fr::ParseGuid("11111111-2222-3333-4444-555555555555");
    facts.outfit = fr::ParseGuid("aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee");
    facts.at = fr::SpotPoint {3.0f, 4.0f, 10.0f};
    facts.hero = fr::SpotPoint {0.0f, 0.0f, 10.0f};
    facts.kind = fr::DownKind::Dead;
    facts.inPool = false;
    facts.contractTarget = false;
    facts.playSeconds = 123.46;

    CHECK(fr::FormatNpcDown(facts) ==
          "npc down: \"Guard 12\" 0000feed0000beef [guard] repo 11111111-2222-3333-4444-555555555555 outfit "
          "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee at (3.00, 4.00, 10.00); 47 at (0.00, 0.00, 10.00), 5.0 m away; "
          "dead; target pool no; contract target no; at 123.5 s of play");
}

TEST_CASE("FormatNpcDown, facts unknown") {
    fr::NpcDownFacts facts;
    facts.name = "<fault 0x00000005>";
    facts.actorType = "no kit";
    facts.kind = fr::DownKind::Pacified;
    facts.inPool = true;

    CHECK(fr::FormatNpcDown(facts) ==
          "npc down: <fault 0x00000005> <no id> [no kit] repo <none> outfit <none> at (unknown); 47 at (unknown), "
          "distance unknown; pacified; target pool yes; contract target unknown; at 0.0 s of play");

    facts.at = fr::SpotPoint {1.0f, 2.0f, 3.0f};
    facts.atStale = true;
    CHECK(fr::FormatNpcDown(facts).find("at (1.00, 2.00, 3.00) (stale); 47 at (unknown), distance unknown;") !=
          std::string::npos);
}
