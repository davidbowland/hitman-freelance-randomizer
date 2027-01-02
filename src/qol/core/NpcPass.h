#pragma once

// Walking through NPCs (walk_past_npcs): the pure part, which decides each frame whether 47 may walk through the
// NPCs near him. qol/mod/NpcPassGate.h reads the game and acts on the answer.
//
// The game has one switch ("the gate") for 47's collision with every NPC at once. So each NPC has a state of its own,
// and the gate opens only while it lets 47 through nobody he hasn't bumped into:
// - Solid: as in the normal game, until 47 comes into contact.
// - Touched: still solid for a short moment, so the game's own bump happens.
// - Passable: 47 may walk through them, for about 2 seconds and then until he is clear of them.
//
// One case comes before all others: the gate never closes while 47 is inside an NPC, as the game would then push him
// out of them. So while it is open he can pass someone he hasn't bumped into: one who reaches him while he is inside
// another, or one he runs into so fast, at a low frame rate, that he is inside them a frame later.

#include "SpotPoint.h"

#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace fr {

// Distances in meters, flat (height left out). The game keeps 47 about 0.7 m from a solid NPC.
inline constexpr double kPassContact = 0.75; // 47 touches them; a solid one this close also keeps the gate closed
inline constexpr double kPassClear = 0.85;   // 47 is clear of them
inline constexpr double kPassReach = 1.0;    // a passable one this close opens the gate
inline constexpr double kPassInside = 0.6;   // 47 is inside them
// More than this above or below 47: another floor, so never near him.
inline constexpr double kPassHeight = 1.0;

// Game seconds.
inline constexpr double kPassTouchedSeconds = 0.3;
inline constexpr double kPassSeconds = 2.0;
// An open gate stays open this long while 47 or the NPCs can't be read: one bad frame must not push him out of someone.
inline constexpr double kPassUnreadSeconds = 0.25;

struct PassNpc {
    uint64_t id = 0;
    SpotPoint at;
};

enum class PassReason : uint8_t {
    Passable, // open: 47 has bumped into everyone in his way
    Inside,   // open: 47 is inside an NPC
    Blocked,  // closed: an NPC he touches is solid
    Clear,    // closed: nobody he may walk through is close
};

struct PassAnswer {
    bool open = false;
    PassReason reason = PassReason::Clear;
    // The NPC that decided it; for Clear, the nearest one (none: 0, infinitely far).
    uint64_t npc = 0;
    double distance = std::numeric_limits<double>::infinity();
};

// For the log: why the gate is open or closed.
const char* PassReasonText(PassReason reason);

class NpcPass {
public:
    // A frame: the game seconds passed, whether the gate is open now, 47, and the NPCs near him who are up and
    // about (not dead or knocked out). An NPC not listed is forgotten.
    PassAnswer Tick(double seconds, bool open, SpotPoint hero, std::span<const PassNpc> npcs);

    // A frame in which 47 or the NPCs couldn't be read: only the time passes. Whether an open gate may stay open: until
    // kPassUnreadSeconds after the first such frame in a row.
    bool Wait(double seconds);

    void Reset() {
        m_Known.clear();
        m_Unread.reset();
    }

private:
    enum class State : uint8_t { Solid, Touched, Passable };

    struct Known {
        uint64_t id = 0;
        State state = State::Solid;
        double seconds = 0.0; // in this state
    };

    std::vector<Known> m_Known;
    std::optional<double> m_Unread; // seconds since the first unread frame in a row
};

} // namespace fr
