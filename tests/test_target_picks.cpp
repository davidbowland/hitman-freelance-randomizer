#include "doctest.h"

#include "TargetPicks.h"

#include <limits>
#include <string>
#include <vector>

namespace {

bool Contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

fr::TargetFacts SampleFacts() {
    fr::TargetFacts facts;
    facts.name = "\"Glen Matlock\"";
    facts.id = 0xe16e717127453539ULL;
    facts.repo = fr::ParseGuid("32c63106-9baf-4208-96eb-deae2beaf93c");
    facts.actorType = "eAT_Civilian";
    facts.at = fr::SpotPoint {3.0f, 4.0f, 0.0f};
    facts.hero = fr::SpotPoint {0.0f, 0.0f, 0.0f};
    facts.playSeconds = 12.0;
    facts.pool = "vanilla entry [3], scene NPC brick 0000000000000ABC";
    return facts;
}

} // namespace

TEST_CASE("PoolOriginText names vanilla and swapped entries and their bricks") {
    fr::PoolBook book;
    CHECK(fr::PoolOriginText(book, 1) == "the mod read no pool this load");

    book.Begin(0x99);
    book.Set(1, fr::PoolOrigin {3, 0xabc, false, {}, {}, {}});
    book.Set(2, fr::PoolOrigin {0, 0x99, false, {}, {}, {}});
    book.Set(3, fr::PoolOrigin {49, 0xdef, true, "table walker", "\"Giuliano Pisano\"", "a stationary NPC"});

    CHECK(fr::PoolOriginText(book, 1) == "vanilla entry [3], scene NPC brick 0000000000000ABC");
    CHECK(fr::PoolOriginText(book, 2) == "vanilla entry [0], mission brick (dedicated target)");
    CHECK(fr::PoolOriginText(book, 3) == "swapped in at [49] (table walker), replacing \"Giuliano Pisano\" (a "
                                         "stationary NPC); scene NPC brick 0000000000000DEF");
    CHECK(fr::PoolOriginText(book, 4) == "not in the pool as the mod left it");

    CHECK(book.Handles() == std::vector<uint64_t> {2, 1, 3});

    book.Remove(1);
    CHECK(fr::PoolOriginText(book, 1) == "not in the pool as the mod left it");
    book.Reset();
    CHECK_FALSE(book.Read());
    CHECK(book.Size() == 0);
}

TEST_CASE("PoolBrickText for an unknown brick") {
    CHECK(fr::PoolBrickText(0, 0x99) == "brick unknown");
}

TEST_CASE("PickWatch reports picks, unpicks and picks again") {
    fr::PickWatch watch;
    CHECK_FALSE(watch.Observe(1, false));
    CHECK_FALSE(watch.IsWatched(1));

    CHECK(watch.Observe(1, true) == fr::PickChange::Picked);
    CHECK_FALSE(watch.Observe(1, true));
    CHECK(watch.IsWatched(1));
    CHECK(watch.MarkedNow() == 1);

    CHECK(watch.Observe(1, false) == fr::PickChange::Unpicked);
    CHECK_FALSE(watch.Observe(1, false));
    CHECK(watch.MarkedNow() == 0);
    CHECK(watch.IsWatched(1)); // still watched for going down

    CHECK(watch.Observe(1, true) == fr::PickChange::Picked);
    CHECK(watch.Watched() == 1);
}

TEST_CASE("PickWatch stops watching new marked actors at the cap") {
    fr::PickWatch watch;

    for (uint64_t i = 0; i < fr::kTargetMaxWatched; ++i)
        CHECK(watch.Observe(i, true) == fr::PickChange::Picked);

    CHECK_FALSE(watch.Observe(fr::kTargetMaxWatched, true));
    CHECK(watch.NotWatched() == 1);
    CHECK(watch.Observe(0, false) == fr::PickChange::Unpicked);

    watch.Reset();
    CHECK(watch.Watched() == 0);
    CHECK(watch.NotWatched() == 0);
}

TEST_CASE("PoolFallbackDue only without any pick, after the wait, with a pool read") {
    CHECK_FALSE(fr::PoolFallbackDue(fr::kPoolFallbackAfter - 1.0, 0, true));
    CHECK(fr::PoolFallbackDue(fr::kPoolFallbackAfter, 0, true));
    CHECK_FALSE(fr::PoolFallbackDue(fr::kPoolFallbackAfter, 1, true));
    CHECK_FALSE(fr::PoolFallbackDue(fr::kPoolFallbackAfter, 0, false));
}

TEST_CASE("TargetDownWatch: an alive bit cleared with no event is reported after the wait") {
    fr::TargetDownWatch watch;
    CHECK_FALSE(watch.Observe(1, true, 0.0));
    CHECK_FALSE(watch.Observe(1, false, 10.0));
    CHECK_FALSE(watch.Observe(1, false, 11.0));

    const auto call = watch.Observe(1, false, 10.0 + fr::kTargetEventWait);
    REQUIRE(call);
    CHECK(call->kind == fr::TargetDownKind::DownNoEvent);
    CHECK(call->downAt == doctest::Approx(10.0));
    CHECK_FALSE(watch.Observe(1, false, 30.0));

    // A Kill event coming later is still reported.
    CHECK(watch.OnEvent(1, fr::DownKind::Dead));
}

TEST_CASE("TargetDownWatch: an event before the wait ends replaces the silent report") {
    fr::TargetDownWatch watch;
    watch.Observe(1, true, 0.0);
    watch.Observe(1, false, 5.0);
    CHECK(watch.OnEvent(1, fr::DownKind::Dead));
    CHECK_FALSE(watch.Observe(1, false, 20.0));
    CHECK_FALSE(watch.OnEvent(1, fr::DownKind::Dead));
    CHECK_FALSE(watch.OnEvent(1, fr::DownKind::Pacified)); // never pacified after dead
}

TEST_CASE("TargetDownWatch: a pacify, the knockout's cleared bit, then a kill") {
    fr::TargetDownWatch watch;
    watch.Observe(2, true, 0.0);
    CHECK(watch.OnEvent(2, fr::DownKind::Pacified));
    CHECK_FALSE(watch.OnEvent(2, fr::DownKind::Pacified));
    CHECK_FALSE(watch.Observe(2, false, 1.0));
    CHECK_FALSE(watch.Observe(2, false, 10.0)); // the knockout, already reported
    CHECK(watch.OnEvent(2, fr::DownKind::Dead));
}

TEST_CASE("TargetDownWatch: a bit set again cancels the wait") {
    fr::TargetDownWatch watch;
    watch.Observe(3, true, 0.0);
    watch.Observe(3, false, 1.0);
    CHECK_FALSE(watch.Observe(3, true, 2.0));
    CHECK_FALSE(watch.Observe(3, true, 10.0));

    watch.Reset();
    watch.Observe(3, true, 0.0);
    CHECK(watch.OnEvent(3, fr::DownKind::Dead));
}

TEST_CASE("ParseDownEvent reads a Kill event's victim and cause") {
    const std::string json =
        "{\"Timestamp\":231.5,\"Name\":\"Kill\",\"ContractId\":\"4d9b38ab-5ea8-4bc3-8fbe-273a36c72731\",\"Value\":{"
        "\"RepositoryId\":\"629d88c1-3e7b-4d9f-b017-f082a6806c8f\",\"ActorName\":\"Jeremy Prunty\",\"KillType\":5."
        "000000,\"KillContext\":4.000000,\"KillClass\":\"ballistic\",\"Accident\":false,\"Explosive\":false,"
        "\"IsTarget\":true,\"OutfitRepositoryId\":\"4dd90d10-ac5f-404f-9c20-4428653ca7ba\",\"KillItemRepositoryId\":"
        "\"f8f1acee-cb96-47a0-a969-4527251a713d\",\"DamageEvents\":[{\"KillType\":9.000000}]}}";

    const auto event = fr::ParseDownEvent(json);
    REQUIRE(event);
    CHECK(event->kind == fr::DownKind::Dead);
    CHECK(event->repo == fr::ParseGuid("629d88c1-3e7b-4d9f-b017-f082a6806c8f"));
    CHECK(event->item == fr::ParseGuid("f8f1acee-cb96-47a0-a969-4527251a713d"));
    CHECK(fr::DownCauseText(*event, "ICA19") ==
          "Kill event: KillClass \"ballistic\", KillType 5, KillContext 4, Accident false, Explosive false, IsTarget "
          "true; item f8f1acee-cb96-47a0-a969-4527251a713d (\"ICA19\")");
    CHECK(Contains(fr::DownCauseText(*event, ""), "item f8f1acee-cb96-47a0-a969-4527251a713d"));
}

TEST_CASE("ParseDownEvent reads a Pacify event and ignores others") {
    const auto event = fr::ParseDownEvent(
        "{\"Name\":\"Pacify\",\"Value\":{\"RepositoryId\":\"e563313d-185a-459d-8e84-bff09495eb5a\",\"KillType\":0.5}}");
    REQUIRE(event);
    CHECK(event->kind == fr::DownKind::Pacified);
    CHECK(event->repo == fr::ParseGuid("e563313d-185a-459d-8e84-bff09495eb5a"));
    CHECK_FALSE(event->item);
    CHECK(fr::DownCauseText(*event, "") == "Pacify event: KillType 0.5");

    CHECK_FALSE(fr::ParseDownEvent("{\"Name\":\"ItemPickedUp\",\"Value\":{}}"));
}

TEST_CASE("FormatTargetPick names the source") {
    const fr::TargetFacts facts = SampleFacts();
    CHECK(fr::FormatTargetPick(fr::TargetSource::GamePick, facts, true) ==
          "target picks (game): \"Glen Matlock\" e16e717127453539 [eAT_Civilian] repo "
          "32c63106-9baf-4208-96eb-deae2beaf93c: marked a contract target at 12.0 s of play (alive); at (3.00, "
          "4.00, 0.00); 47 at (0.00, 0.00, 0.00), 5.0 m away; target pool: vanilla entry [3], scene NPC brick "
          "0000000000000ABC");
    CHECK(fr::FormatTargetPick(fr::TargetSource::ModPool, facts, false)
              .starts_with("target pool (mod): \"Glen Matlock\" e16e717127453539 [eAT_Civilian] repo "
                           "32c63106-9baf-4208-96eb-deae2beaf93c: a candidate, watched from 12.0 s of play (down);"));
    CHECK(fr::FormatTargetUnpick(facts, true)
              .starts_with("target picks (game): \"Glen Matlock\" e16e717127453539 [eAT_Civilian] repo "
                           "32c63106-9baf-4208-96eb-deae2beaf93c: no longer marked a contract target at 12.0 s of "
                           "play (alive);"));
}

TEST_CASE("FormatPickSummary lists the marked actors") {
    CHECK(fr::FormatPickSummary({"\"A\"", "\"B\""}, 1.04) ==
          "target picks (game): 2 actors marked contract targets now, at 1.0 s of play: \"A\", \"B\"");
    CHECK(fr::FormatPickSummary({}, 0.0) == "target picks (game): 0 actors marked contract targets now, at 0.0 s of "
                                            "play");
    CHECK(fr::FormatPickSummary({"\"A\""}, 0.0) ==
          "target picks (game): 1 actor marked contract target now, at 0.0 s of play: \"A\"");
}

TEST_CASE("FormatTargetDown, a Kill event far from 47") {
    fr::TargetFacts facts = SampleFacts();
    facts.at = fr::SpotPoint {100.0f, 0.0f, 0.0f};
    facts.playSeconds = 312.4;
    CHECK(fr::FormatTargetDown(fr::TargetSource::GamePick, facts, {fr::TargetDownKind::Dead, 312.4}, 0.0f,
                               "Kill event: KillClass \"melee\"") ==
          "target down (game pick): \"Glen Matlock\" e16e717127453539 [eAT_Civilian] repo "
          "32c63106-9baf-4208-96eb-deae2beaf93c: dead (Kill event) at 312.4 s of play; at (100.00, 0.00, 0.00); 47 "
          "at (0.00, 0.00, 0.00), 100.0 m away; hit points 0.0; cause: Kill event: KillClass \"melee\"; target "
          "pool: vanilla entry [3], scene NPC brick 0000000000000ABC");
}

TEST_CASE("FormatTargetDown, down with no event, from the mod's pool") {
    fr::TargetFacts facts = SampleFacts();
    facts.playSeconds = 14.0;
    facts.hero.reset();
    const std::string line =
        fr::FormatTargetDown(fr::TargetSource::ModPool, facts, {fr::TargetDownKind::DownNoEvent, 12.0}, {}, "");
    CHECK(line.starts_with("target down (mod pool): \"Glen Matlock\""));
    CHECK(Contains(line, ": down (alive bit cleared; no Kill or Pacify event for it within 2.0 s"));
    CHECK(Contains(line, " at 12.0 s of play (logged at 14.0 s); at (3.00, 4.00, 0.00); 47 at (unknown), distance "
                         "unknown; hit points unknown; cause: no event read;"));
}

TEST_CASE("FormatTargetDown, pacified") {
    const fr::TargetFacts facts = SampleFacts();
    CHECK(Contains(fr::FormatTargetDown(fr::TargetSource::GamePick, facts, {fr::TargetDownKind::Pacified, 12.0}, 50.0f,
                                        "Pacify event"),
                   ": pacified (Pacify event) at 12.0 s of play; at (3.00"));
}

TEST_CASE("PlausibleHitPoints keeps believable values only") {
    CHECK(fr::PlausibleHitPoints(0.0f) == 0.0f);
    CHECK(fr::PlausibleHitPoints(162.5f) == 162.5f);
    CHECK(fr::PlausibleHitPoints(fr::kMaxPlausibleHitPoints) == fr::kMaxPlausibleHitPoints);
    CHECK_FALSE(fr::PlausibleHitPoints(-1.0f));
    CHECK_FALSE(fr::PlausibleHitPoints(fr::kMaxPlausibleHitPoints * 2.0f));
    CHECK_FALSE(fr::PlausibleHitPoints(std::numeric_limits<float>::quiet_NaN()));
    CHECK_FALSE(fr::PlausibleHitPoints(std::numeric_limits<float>::infinity()));
}
