#pragma once

// Pure part of the NPC-down log (probe_roles, "Record NPC movement (for mapping new variants)"; Freelancer
// missions): every activated actor is polled for its alive bit about once a second for the
// whole mission, and a Pacify event names a pacified one by repository id; the
// first time an actor seen alive goes down, one "npc down:" line names it, so
// an NPC shot in game (one standing where nobody can reach, say) can be found
// in the log.

#include "Guid.h"
#include "RolesProbe.h" // GuidValue
#include "SpotPoint.h"  // SpotPoint, SpotDistance

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>

namespace fr {

constexpr double kNpcDownPollEvery = 1.0;    // s of play between polls
constexpr size_t kNpcDownMaxWatched = 1'000; // actors watched per scene load
constexpr size_t kNpcDownMaxLines = 150;     // "npc down:" lines per scene load
constexpr size_t kNpcDownMaxPending = 64;    // pacify events waiting for the next poll

enum class DownKind {
    Dead,
    Pacified,
};

const char* DownKindName(DownKind kind); // "dead", "pacified"

// Each watched actor's last state; reports each actor's going down once per kind.
class DownWatch {
public:
    // A poll read the actor's alive bit. Dead the first time an actor seen
    // alive before reads not alive. An actor first seen dead is only counted;
    // one seen alive again is watched afresh. A new actor past
    // kNpcDownMaxWatched is not watched (counted).
    std::optional<DownKind> Observe(uint64_t key, bool alive);

    // A pacify named the actor: true the first time for a watched actor last
    // seen alive and not yet reported pacified.
    bool MarkPacified(uint64_t key);

    size_t Watched() const { return m_States.size(); }
    size_t DeadAtFirstSight() const { return m_DeadAtFirstSight; }
    size_t NotWatched() const { return m_NotWatched; }

    void Reset();

private:
    struct State {
        bool alive = false;
        bool seenAlive = false;
        bool reportedDead = false;
        bool reportedPacified = false;
    };

    std::unordered_map<uint64_t, State> m_States;
    size_t m_DeadAtFirstSight = 0;
    size_t m_NotWatched = 0;
};

// The game's Pacify event (any NPC pacified, not only targets).
bool IsPacifyEventName(std::string_view name);

// The "RepositoryId" value among an event's GUID values (the first one).
std::optional<Guid> EventRepositoryId(std::span<const GuidValue> values);

// One "npc down:" line's facts.
struct NpcDownFacts {
    std::string name;           // quoted, or a fault note
    std::optional<uint64_t> id; // entity id, empty when unreadable
    std::string actorType;      // "guard", "civilian", "no kit", ...
    std::optional<Guid> repo;
    std::optional<Guid> outfit;
    std::optional<SpotPoint> at;   // empty when unreadable
    bool atStale = false;          // the cached transform was dirty
    std::optional<SpotPoint> hero; // 47, empty when unreadable
    DownKind kind = DownKind::Dead;
    std::optional<bool> inPool;         // empty: no target pool was read this load
    std::optional<bool> contractTarget; // the actor's contract-target bit, empty when unreadable
    double playSeconds = 0.0;
};

// "at (x, y, z); 47 at (x, y, z), <d> m away": where an actor went down and how
// far 47 was ("(unknown)" and "distance unknown" for what was not read; a stale
// cached position is marked "(stale)"). The "npc down:" and "target down:"
// lines share it.
std::string DownPlaceText(const std::optional<SpotPoint>& at, bool atStale, const std::optional<SpotPoint>& hero);

// npc down: "<name>" <id> [<type>] repo <repo> outfit <outfit> at (x, y, z); 47
// at (x, y, z), <d> m away; <dead|pacified>; target pool <yes|no|unknown>;
// contract target <yes|no|unknown>; at <t> s of play
std::string FormatNpcDown(const NpcDownFacts& facts);

} // namespace fr
