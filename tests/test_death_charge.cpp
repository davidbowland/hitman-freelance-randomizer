#include "doctest.h"

#include "DeathCharge.h"

#include <initializer_list>
#include <optional>
#include <string_view>

namespace {

constexpr int32_t kNotHero = 1;

fr::DeathRuling Die(fr::DeathCharge& charge, uint64_t actor, std::optional<int32_t> context,
                    std::optional<std::string_view> killClass) {
    charge.OnDeath(actor);
    charge.OnContext(context);
    charge.OnKillClass(killClass);
    return charge.OnCharge();
}

} // namespace

TEST_CASE("death charge: a death the game says 47 did not cause is free") {
    fr::DeathCharge charge;
    // As the game reported the Patient Zero handyman, and an NPC another NPC killed.
    const fr::DeathRuling fall = Die(charge, 7, kNotHero, "unknown");
    CHECK(fall.waive);
    CHECK(fall.actor == 7);
    CHECK(Die(charge, 8, kNotHero, "melee").waive);

    // The kill class can come first, or not at all.
    charge.OnDeath(9);
    charge.OnKillClass("ballistic");
    charge.OnContext(kNotHero);
    CHECK(charge.OnCharge().waive);
    charge.OnDeath(10);
    charge.OnContext(kNotHero);
    CHECK(charge.OnCharge().waive);
}

TEST_CASE("death charge: 47's kills and accidents, and anything unclear, are charged") {
    fr::DeathCharge charge;

    for (const int32_t context : {0, 2, 3, 4, 5, -1}) {
        CAPTURE(context);
        CHECK_FALSE(Die(charge, 7, context, "melee").waive);
    }

    charge.OnDeath(7);
    CHECK_FALSE(charge.OnCharge().waive); // no cause at all
    CHECK_FALSE(Die(charge, 7, std::nullopt, "unknown").waive);
    CHECK_FALSE(Die(charge, 7, kNotHero, std::nullopt).waive);
    CHECK_FALSE(Die(charge, 0, kNotHero, "unknown").waive); // the actor was unreadable
}

TEST_CASE("death charge: explosions and poison are charged whatever the context says") {
    fr::DeathCharge charge;
    CHECK_FALSE(Die(charge, 7, kNotHero, "explosion").waive);
    CHECK_FALSE(Die(charge, 7, kNotHero, "poison").waive);
}

TEST_CASE("death charge: several deaths in one frame are each judged on their own cause") {
    fr::DeathCharge charge;
    CHECK(Die(charge, 1, kNotHero, "unknown").waive);
    CHECK_FALSE(Die(charge, 2, 4, "ballistic").waive);
    CHECK(Die(charge, 3, kNotHero, "unknown").waive);

    // A death that is never charged (a target's, a guard's) leaves nothing for the next one.
    charge.OnDeath(4);
    charge.OnContext(kNotHero);
    charge.OnDeath(5);
    const fr::DeathRuling next = charge.OnCharge();
    CHECK_FALSE(next.waive);
    CHECK(next.actor == 5);
}

TEST_CASE("death charge: one death frees one charge") {
    fr::DeathCharge charge;
    CHECK(Die(charge, 1, kNotHero, "unknown").waive);
    CHECK_FALSE(charge.OnCharge().waive);

    charge.OnDeath(2);
    charge.OnContext(kNotHero);
    charge.Reset(); // a new load
    CHECK_FALSE(charge.OnCharge().waive);
}

TEST_CASE("death charge: two causes that differ after one death are charged") {
    fr::DeathCharge charge;
    charge.OnDeath(1);
    charge.OnContext(4);
    charge.OnContext(kNotHero);
    CHECK_FALSE(charge.OnCharge().waive);

    charge.OnDeath(1);
    charge.OnContext(kNotHero);
    charge.OnKillClass("explosion");
    charge.OnKillClass("unknown");
    CHECK_FALSE(charge.OnCharge().waive);
}
