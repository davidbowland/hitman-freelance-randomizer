#pragma once

// Pure part of the target picks and target down lines (always written, Freelancer missions;
// randomizer/mod/TargetWatch.h): which actors the game marks as the mission's contract targets (the actor's
// contract-target bit, set on the targets the ZVsTargetPicker picked from the pool, and on any later pick: "target
// picks (game):"), where each came from in the target pool as the mod left it, and each picked target going down (dead
// or pacified), named however far 47 is, with what the game's Kill or Pacify event says about the cause ("target down
// (game pick):"). When no actor is marked by kPoolFallbackAfter s of play, the game's picks are taken as unreadable:
// the pool as the mod left it is logged instead ("target pool (mod):", candidates, not confirmed targets) and every one
// of its actors is watched for going down ("target down (mod pool):").

#include "Guid.h"
#include "NpcDown.h"   // DownWatch, DownKind
#include "SpotPoint.h" // SpotPoint

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fr {

constexpr double kTargetPollEvery = 1.0;       // s of play between polls of the actors' bits
constexpr double kTargetEventWait = 2.0;       // s of play a cleared alive bit waits for its Kill or Pacify event
constexpr size_t kTargetMaxWatched = 64;       // actors ever marked, watched per scene load
constexpr size_t kTargetMaxLines = 60;         // "target picks:" and "target down:" lines per scene load
constexpr size_t kTargetMaxPendingEvents = 64; // Kill and Pacify events waiting for the next poll
constexpr double kPoolFallbackAfter = 60.0;    // s of play with no actor marked: the mod's pool is watched instead
constexpr size_t kPoolMaxLines = 100;          // "target pool (mod):" lines per scene load

// Whose list an actor is watched from.
enum class TargetSource {
    GamePick, // the game marked it a contract target
    ModPool,  // the fallback: in the target pool as the mod left it (a candidate)
};

// The fallback is due: kPoolFallbackAfter s of play passed with no actor ever marked, and the mod read a pool.
bool PoolFallbackDue(double playSeconds, size_t everMarked, bool poolRead);

// --- The target pool as the mod left it (randomizer/mod/TargetPoolSwap.h) ---

// One actor of the pool.
struct PoolOrigin {
    size_t slot = 0;       // its index in the pool
    uint64_t brickRid = 0; // the brick the walk found it in; 0 when unknown
    bool swapped = false;  // the mod put it in the pool
    std::string source;    // swapped: what it is ("table good walker", "guard", ...)
    std::string replaced;  // swapped: the entry it replaced ("\"Name\" <id> repo <guid> [eAT_...]")
    std::string reason;    // swapped: why that slot ("a stationary NPC", ...); empty: the rolled share
};

// The pool of one load, by actor entity (the mod passes the entity pointer).
class PoolBook {
public:
    // Nothing read: a new load, a scene clear.
    void Reset();
    // The pool was read this load (its entries follow, all vanilla until swaps mark theirs).
    void Begin(uint64_t missionBrickRid);
    void Set(uint64_t handle, PoolOrigin origin);
    void Remove(uint64_t handle);

    bool Read() const { return m_Read; }
    uint64_t MissionBrick() const { return m_MissionBrick; }
    const PoolOrigin* Find(uint64_t handle) const;
    size_t Size() const { return m_Origins.size(); }
    // Every actor's handle, by slot.
    std::vector<uint64_t> Handles() const;

private:
    bool m_Read = false;
    uint64_t m_MissionBrick = 0;
    std::unordered_map<uint64_t, PoolOrigin> m_Origins;
};

// "mission brick (dedicated target)", "scene NPC brick 00381237C575847C" or "brick unknown".
std::string PoolBrickText(uint64_t brickRid, uint64_t missionBrickRid);

// Where the actor stands in the pool as the mod left it: "vanilla entry [12], scene NPC brick ...",
// "swapped in at [49] (table good walker), replacing ... (a stationary NPC); scene NPC brick ...",
// "not in the pool as the mod left it" or "the mod read no pool this load".
std::string PoolOriginText(const PoolBook& book, uint64_t handle);

// --- Picks: the contract-target bit ---

enum class PickChange {
    Picked,   // the bit reads set: first seen set, or set again after it was cleared
    Unpicked, // the bit, set before, reads clear
};

class PickWatch {
public:
    // A poll read the actor's contract-target bit. An actor never seen marked is not kept. A new marked actor past
    // kTargetMaxWatched is not watched (counted).
    std::optional<PickChange> Observe(uint64_t key, bool marked);

    // Ever marked this load (watched for going down).
    bool IsWatched(uint64_t key) const { return m_Marked.contains(key); }
    // Marked now.
    size_t MarkedNow() const;
    size_t Watched() const { return m_Marked.size(); }
    size_t NotWatched() const { return m_NotWatched; }

    void Reset();

private:
    std::unordered_map<uint64_t, bool> m_Marked; // ever-marked actors: marked at the last poll
    size_t m_NotWatched = 0;
};

// --- Target down ---

enum class TargetDownKind {
    Dead,        // a Kill event named it
    Pacified,    // a Pacify event named it
    DownNoEvent, // its alive bit cleared and no Kill or Pacify event named it within kTargetEventWait
};

struct TargetDownCall {
    TargetDownKind kind = TargetDownKind::Dead;
    double downAt = 0.0; // s of play: the event, or when the alive bit was first seen clear
};

// Each picked actor's going down: once dead, once pacified (never after dead), and once down with no event (its
// alive bit cleared: dead or knocked out by something that sent neither event).
class TargetDownWatch {
public:
    // A poll read a watched actor's alive bit at now (s of play). Reported when the bit, seen set before, has read
    // clear for kTargetEventWait with neither event for the actor; an event before then is reported instead.
    std::optional<TargetDownCall> Observe(uint64_t key, bool alive, double now);

    // A Kill (Dead) or Pacify (Pacified) event named the actor: true the first time for that kind, and for Pacified
    // only while it was not reported dead.
    bool OnEvent(uint64_t key, DownKind kind);

    void Reset();

private:
    struct State {
        bool dead = false;
        bool pacified = false;
        bool silent = false;             // reported down with no event
        std::optional<double> clearedAt; // the alive bit read clear, waiting for an event
    };

    DownWatch m_Alive; // the alive bit's going down (randomizer/core/NpcDown.h)
    std::unordered_map<uint64_t, State> m_States;
};

// --- The game's Kill and Pacify events ---

struct DownEvent {
    DownKind kind = DownKind::Dead;                         // Kill: Dead; Pacify: Pacified
    std::optional<Guid> repo;                               // the victim's RepositoryId
    std::optional<Guid> item;                               // KillItemRepositoryId
    std::vector<std::pair<std::string, std::string>> facts; // the cause's scalars: key, value text
};

// A Kill or Pacify event's victim and cause, from its JSON; empty for any other event.
std::optional<DownEvent> ParseDownEvent(std::string_view json);

// "Kill event: KillClass \"ballistic\", KillType 5, Accident false, ...; item <guid> (\"Name\")". itemName may
// be empty.
std::string DownCauseText(const DownEvent& event, std::string_view itemName);

// The hit points read, when plausible: finite and within [0, kMaxPlausibleHitPoints] (the read's offset is the
// SDK's, not checked in game: anything else is logged as unknown rather than as a believable wrong number).
constexpr float kMaxPlausibleHitPoints = 10'000.0f;
std::optional<float> PlausibleHitPoints(float hitPoints);

// --- Lines ---

struct TargetFacts {
    std::string name;           // quoted, or a fault note
    std::optional<uint64_t> id; // entity id
    std::optional<Guid> repo;
    std::string actorType;       // "eAT_Guard", "no kit", ...
    std::optional<SpotPoint> at; // empty when unreadable
    bool atStale = false;
    std::optional<SpotPoint> hero; // 47
    double playSeconds = 0.0;
    std::string pool; // PoolOriginText
};

// GamePick: target picks (game): "<name>" <id> [<type>] repo <repo>: marked a contract target at <t> s of play
// (alive|down); at (x, y, z); 47 at (x, y, z), <d> m away; target pool: <pool>
// ModPool: target pool (mod): "<name>" ...: a candidate, watched from <t> s of play (alive|down); at ...; target
// pool: <pool>
std::string FormatTargetPick(TargetSource source, const TargetFacts& facts, bool alive);

// target picks (game): "<name>" ...: no longer marked a contract target at <t> s of play (alive|down); at ...;
// target pool: <pool>
std::string FormatTargetUnpick(const TargetFacts& facts, bool alive);

// target picks (game): <n> actors marked contract targets now, at <t> s of play: "<a>", "<b>"
std::string FormatPickSummary(const std::vector<std::string>& names, double playSeconds);

// target down (game pick|mod pool): "<name>" <id> [<type>] repo <repo>: <dead (Kill event)|pacified (Pacify
// event)|down ...> at <t> s of play; at (x, y, z); 47 at (x, y, z), <d> m away; hit points <hp>; cause: <cause>;
// target pool: <pool>
std::string FormatTargetDown(TargetSource source, const TargetFacts& facts, const TargetDownCall& call,
                             std::optional<float> hitPoints, std::string_view cause);

} // namespace fr
