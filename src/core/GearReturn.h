#pragma once

// Pure part of putting gear away after missions (put_gear_away), in the Randomizer and Essentials: what happens to each
// item 47 got hold of when a mission ends. A weapon goes back on the gear wall and a tool in the tool case; what the
// player packed stays with 47.
//
// How the game saves a mission: at the exit it fills "Inventory items" (the loadout) with what 47 carries, takes the
// carried ids off "Persistent items" (the wall) and "Transient items" (the case), and saves the three lists in the
// mission's CpdSet a few seconds later. So from the exit until that save, each planned item (PlanGear) gets rounds of
// signals (GearRoundSignals) that leave the same counts however often they run, and whether the game filled its lists
// before or after an earlier round.
//
// An id is never merged with its twin (PickupTwinOf): the two can have different homes.

#include "Guid.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace fr {

// put_gear_away's choices.
enum class PutAway : uint8_t {
    All,   // "all": everything the player didn't bring
    Owned, // "owned": weapons only when they are on the wall already; tools as in All
    Off,   // "off": only the wall weapons the Randomizer lent
};

// One of put_gear_away's choices as the settings table spells it; empty for any other text.
std::optional<PutAway> ParsePutAway(std::string_view text);

// Where an item belongs.
enum class GearHome : uint8_t {
    None, // nowhere: never touched
    Wall, // the gear wall (PersistentItems)
    Case, // the tool case (TransientItems), at most one of each
};

// An item's home. The departure's lists decide first (caseCopies and wallCopies: its copies there, a lent one
// included), then what it is: storable is PickupItemKeepable, tool IsFreelancerTool.
GearHome GearHomeOf(size_t caseCopies, size_t wallCopies, bool storable, bool tool);

// homeList, the departure's list of the item's home, holds the item's twin (PickupTwinOf) but not the item itself.
bool GearTwinOwned(std::span<const Guid> homeList, const Guid& id);

// What is known about one item at the exit.
struct GearFacts {
    GearHome home = GearHome::None;
    size_t packed = 0;      // copies in the departure's loadout: the player brought it
    size_t wall = 0;        // copies on the departure's wall
    size_t inCase = 0;      // copies in the departure's case, less a lent one
    size_t carried = 0;     // 47's own copies by the item events (HeroItemLedger::Own)
    bool touched = false;   // a copy of his own reached him this mission (HeroItemLedger::Touched)
    bool lentWall = false;  // the Randomizer lent it from the wall and asked the game to create it
    bool twinOwned = false; // GearTwinOwned
    bool wallWiped = false; // the departure's wall is empty
    bool excluded = false;  // the hand-out guard keeps it out of the save
};

struct GearPlan {
    bool act = false;               // false: the item is left as the game saves it
    GearHome list = GearHome::None; // the home list that ends with exactly one copy
    size_t keep = 0;                // copies the loadout ends with, when trim
    size_t removes = 0;             // RemoveRepositoryId sent to the loadout each round, when trim
    bool trim = false;              // the loadout is edited
    const char* why = "";           // for the log
};

GearPlan PlanGear(PutAway mode, const GearFacts& facts);

// The game's saved lists, as a mission holds them.
enum class GearList : uint8_t {
    Wall,    // "Persistent items"
    Case,    // "Transient items"
    Loadout, // "Inventory items"
};

// One list's signals for one item in a round: every RemoveRepositoryId first, then every PushRepositoryId. A remove
// that faults ends the edit: the copy it was to take may still be there, so a push could double it.
struct GearListEdit {
    GearList list = GearList::Wall;
    size_t removes = 0;
    size_t pushes = 0;

    bool operator==(const GearListEdit&) const = default;
};

// What one round sends for a plan, in order: the home list's edit, then the loadout's. exitRound: the round sent from
// the exit event itself, which may come before the game fills the loadout. It is empty for a plan that keeps copies in
// the loadout: with no round after the game's fill, the copies it pushed would be counted twice.
std::vector<GearListEdit> GearRoundSignals(const GearPlan& plan, bool exitRound);

// The mission's save, against a plan that acts.
enum class GearVerdict : uint8_t {
    Unknown,    // a count is not known
    Ok,         // as planned
    NotPutAway, // not in its home, still in the loadout (the save came before a round)
    Missing,    // fewer copies than planned
    Doubled,    // more copies than planned
};

// savedHome: the copies saved in plan.list (for a list this save leaves out, the live list's, which the save doesn't
// change); savedLoadout: the copies saved in the loadout.
GearVerdict JudgeGearSave(const GearPlan& plan, std::optional<size_t> savedHome, std::optional<size_t> savedLoadout);
// For the log: "OK", "NOT PUT AWAY: ...".
const char* GearVerdictText(GearVerdict verdict);

} // namespace fr
