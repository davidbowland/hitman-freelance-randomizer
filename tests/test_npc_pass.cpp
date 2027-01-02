#include "doctest.h"

#include "NpcPass.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace {

constexpr uint64_t kAnn = 1;
constexpr uint64_t kBob = 2;
constexpr double kFrame = 1.0 / 60.0;

// 47 at the origin and the NPCs around him, with the gate as the mod leaves it after each frame.
struct Doorway {
    fr::NpcPass pass;
    std::vector<fr::PassNpc> npcs;
    bool open = false;
    fr::PassAnswer last;

    // The NPC stands this far from 47, and this far above him.
    void Put(uint64_t id, float distance, float height = 0.0f) {
        const fr::PassNpc npc {id, {distance, 0.0f, height}};
        const auto at = std::find_if(npcs.begin(), npcs.end(), [id](const fr::PassNpc& one) { return one.id == id; });

        if (at == npcs.end())
            npcs.push_back(npc);
        else
            *at = npc;
    }

    void Remove(uint64_t id) {
        std::erase_if(npcs, [id](const fr::PassNpc& one) { return one.id == id; });
    }

    bool Frame(double seconds = kFrame) {
        last = pass.Tick(seconds, open, {}, npcs);
        open = last.open;
        return open;
    }

    struct Seen {
        bool always = true;
        bool ever = false;
    };

    // Plays frames for that long; whether the gate was open in every one of them, or in any.
    Seen Play(double seconds) {
        Seen seen;

        for (double played = 0.0; played < seconds; played += kFrame) {
            const bool now = Frame();
            seen.always = seen.always && now;
            seen.ever = seen.ever || now;
        }

        return seen;
    }

    // 47 bumps into the NPC and waits until he may pass.
    void Bump(uint64_t id) {
        Put(id, 0.7f);
        Play(0.4);
        REQUIRE(open);
    }
};

} // namespace

TEST_CASE("npc pass: an NPC 47 never touches stays solid") {
    Doorway d;

    for (const float distance : {2.5f, 1.0f, 0.8f, 0.76f, 0.9f}) {
        CAPTURE(distance);
        d.Put(kAnn, distance);
        CHECK_FALSE(d.Play(5.0).ever);
    }
}

TEST_CASE("npc pass: after contact an NPC stays solid for a moment, then 47 may pass") {
    Doorway d;
    d.Put(kAnn, 0.7f);

    CHECK_FALSE(d.Play(0.25).ever);
    CHECK(d.last.reason == fr::PassReason::Blocked);
    CHECK(d.last.npc == kAnn);

    d.Play(0.1);
    CHECK(d.open);
    CHECK(d.last.npc == kAnn);
    CHECK(d.last.distance == doctest::Approx(0.7));

    // Close by is enough; farther off the normal collision is back.
    d.Put(kAnn, 0.95f);
    CHECK(d.Frame());
    d.Put(kAnn, 1.1f);
    CHECK_FALSE(d.Frame());
}

TEST_CASE("npc pass: an NPC who steps back at once may still be passed a moment later") {
    Doorway d;
    d.Put(kAnn, 0.74f);
    d.Frame();

    d.Put(kAnn, 0.95f);
    CHECK_FALSE(d.Play(0.25).ever);
    d.Play(0.1);
    CHECK(d.open);
}

TEST_CASE("npc pass: within the 2 seconds 47 can come back without a new bump, and after them he can't") {
    Doorway d;
    d.Bump(kAnn);

    d.Put(kAnn, 1.5f);
    CHECK_FALSE(d.Play(1.0).ever);
    d.Put(kAnn, 0.7f);
    CHECK(d.Frame());

    // Clear of them when the time is up.
    d.Put(kAnn, 0.9f);
    d.Play(2.5);
    CHECK_FALSE(d.open);

    // A new contact starts over.
    d.Put(kAnn, 0.7f);
    CHECK_FALSE(d.Play(0.25).ever);
    d.Play(0.1);
    CHECK(d.open);
}

TEST_CASE("npc pass: the time running out doesn't make an NPC solid until 47 is clear") {
    Doorway d;
    d.Bump(kAnn);

    for (const float distance : {0.1f, 0.5f, 0.7f, 0.84f}) {
        CAPTURE(distance);
        d.Put(kAnn, distance);
        CHECK(d.Play(4.0).always);
    }

    d.Put(kAnn, 0.86f);
    CHECK_FALSE(d.Frame());
}

TEST_CASE("npc pass: a second NPC is solid until 47 has touched them too") {
    Doorway d;
    d.Bump(kAnn);

    // Near, but not touched: not in the way.
    d.Put(kBob, 0.8f);
    CHECK(d.Play(0.5).always);

    d.Put(kBob, 0.7f);
    CHECK_FALSE(d.Play(0.25).ever);
    CHECK(d.last.npc == kBob);
    d.Play(0.1);
    CHECK(d.open);
}

TEST_CASE("npc pass: an open gate never closes while 47 is inside an NPC") {
    Doorway d;
    d.Bump(kAnn);
    d.Put(kAnn, 0.3f);
    CHECK(d.Frame());

    // Another NPC walks into him: he passes that one without a bump, until he is inside neither.
    d.Put(kBob, 0.7f);
    CHECK(d.Play(0.2).always);
    CHECK(d.last.reason == fr::PassReason::Inside);
    CHECK(d.last.npc == kAnn);

    d.Put(kAnn, 0.65f);
    CHECK_FALSE(d.Frame());

    // Inside the one he never bumped into counts too.
    Doorway other;
    other.Bump(kAnn);
    other.Remove(kAnn);
    other.Put(kBob, 0.5f);
    CHECK(other.Play(0.2).always);
}

TEST_CASE("npc pass: a closed gate doesn't open for being inside an NPC alone") {
    Doorway d;
    d.Put(kAnn, 0.3f);
    CHECK_FALSE(d.Play(0.25).ever);
}

TEST_CASE("npc pass: an NPC on another floor is ignored") {
    Doorway d;

    for (const float height : {1.2f, -1.2f}) {
        CAPTURE(height);
        d.Put(kAnn, 0.2f, height);
        CHECK_FALSE(d.Play(2.0).ever);
    }

    // Nor does one keep 47 from passing another.
    d.Bump(kBob);
    CHECK(d.Play(1.0).always);

    // A step up or down in a doorway is no other floor.
    Doorway step;
    step.Put(kAnn, 0.7f, 0.5f);
    step.Play(0.4);
    CHECK(step.open);
}

TEST_CASE("npc pass: an NPC who leaves the list is forgotten") {
    Doorway d;
    d.Bump(kAnn);

    d.Remove(kAnn);
    CHECK_FALSE(d.Frame());

    d.Put(kAnn, 0.7f);
    CHECK_FALSE(d.Play(0.25).ever);
}

TEST_CASE("npc pass: a reset makes everyone solid again") {
    Doorway d;
    d.Bump(kAnn);

    d.pass.Reset();
    d.open = false;
    CHECK_FALSE(d.Play(0.25).ever);
}

TEST_CASE("npc pass: time goes on while the game can't be read") {
    Doorway d;
    d.Put(kAnn, 0.7f);
    d.Frame();

    // The moment after the contact passes, and nobody is forgotten.
    d.pass.Wait(0.3);
    CHECK(d.Frame());

    // So do the 2 seconds.
    d.Put(kAnn, 0.9f);
    d.pass.Wait(2.0);
    CHECK_FALSE(d.Frame());
}

TEST_CASE("npc pass: one long frame after a bump still leaves 47 the 2 seconds") {
    Doorway d;
    d.Put(kAnn, 0.7f);
    d.Frame();

    d.Put(kAnn, 0.95f);
    CHECK(d.Frame(5.0));
    CHECK(d.Play(1.9).always);
    d.Play(0.2);
    CHECK_FALSE(d.open);
}

TEST_CASE("npc pass: an open gate outlasts a short gap in what can be read, not a long one") {
    fr::NpcPass pass;

    // However long the first bad frame is.
    CHECK(pass.Wait(1.0));
    CHECK(pass.Wait(0.1));
    CHECK(pass.Wait(0.1));
    CHECK_FALSE(pass.Wait(0.1));
    CHECK_FALSE(pass.Wait(0.0));

    // A frame that could be read ends the gap.
    pass.Tick(kFrame, true, {}, {});
    CHECK(pass.Wait(0.1));
}

TEST_CASE("npc pass: nothing changes while the game is paused") {
    Doorway d;
    d.Put(kAnn, 0.7f);
    d.Frame();

    for (int i = 0; i < 100; ++i)
        CHECK_FALSE(d.Frame(0.0));
}
