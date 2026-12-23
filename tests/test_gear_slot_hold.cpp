#include "doctest.h"

#include "GearSlotHold.h"

#include <cstdint>

namespace {

// A frame of the safehouse: reads total, and writes it when the hold says so.
fr::GearSlotStep Frame(fr::GearSlotHold& hold, int32_t& total, int32_t wanted) {
    const fr::GearSlotStep step = hold.OnRead(total, wanted);

    if (step == fr::GearSlotStep::Write) {
        total = wanted;
        hold.OnWritten(wanted, true);
    }

    return step;
}

} // namespace

TEST_CASE("gear slot hold: the wanted number survives the game's own writes") {
    fr::GearSlotHold hold;
    int32_t total = 5; // as the scene loads

    Frame(hold, total, 20);
    CHECK(total == 20);

    // The game's sum, during loading.
    total = 15;
    Frame(hold, total, 20);
    CHECK(total == 20);

    // Nothing more to write while it stays.
    CHECK(Frame(hold, total, 20) == fr::GearSlotStep::None);
    CHECK(hold.Writes() == 2);
    CHECK(hold.GameNumber() == 15);

    // An upgrade earned later in the visit.
    total = 16;
    Frame(hold, total, 20);
    CHECK(total == 20);
    CHECK(hold.GameNumber() == 16);
}

TEST_CASE("gear slot hold: a new wanted number replaces the last one, which isn't taken for the game's") {
    fr::GearSlotHold hold;
    int32_t total = 15;

    Frame(hold, total, 20);
    Frame(hold, total, 12);
    CHECK(total == 12);
    CHECK(hold.GameNumber() == 15);
}

TEST_CASE("gear slot hold: the game's number already being the wanted one takes no write") {
    fr::GearSlotHold hold;

    CHECK(hold.OnRead(15, 15) == fr::GearSlotStep::None);
    CHECK(hold.Writes() == 0);
    CHECK(hold.GameNumber() == 15);
}

TEST_CASE("gear slot hold: a write that doesn't take is the visit's last") {
    fr::GearSlotHold hold;

    REQUIRE(hold.OnRead(15, 20) == fr::GearSlotStep::Write);
    hold.OnWritten(20, false);
    CHECK(hold.Stopped());
    CHECK(hold.OnRead(15, 20) == fr::GearSlotStep::None);
    CHECK(hold.OnRead(15, 12) == fr::GearSlotStep::None);
}

TEST_CASE("gear slot hold: gives up once on a total the game keeps overwriting") {
    fr::GearSlotHold hold;
    int written = 0;
    int gaveUp = 0;

    for (int frame = 0; frame < 10 * fr::kGearSlotMaxWrites; ++frame) {
        int32_t total = 15;
        const fr::GearSlotStep step = Frame(hold, total, 20);
        written += step == fr::GearSlotStep::Write ? 1 : 0;
        gaveUp += step == fr::GearSlotStep::GiveUp ? 1 : 0;
    }

    CHECK(written == fr::kGearSlotMaxWrites);
    CHECK(gaveUp == 1);
    CHECK(hold.Stopped());
}
