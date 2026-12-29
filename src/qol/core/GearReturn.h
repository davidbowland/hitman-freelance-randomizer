#pragma once

// Pure part of putting gear away after missions (put_gear_away), in the Randomizer and Essentials: what happens to each
// item 47 got hold of when a mission ends. A weapon goes back on the gear wall and a tool in the tool case; what the
// player packed stays with 47.
//
// How the game saves a mission: at the exit it fills "Inventory items" (the loadout) with what 47 carries, takes the
// carried ids off "Persistent items" (the wall) and "Transient items" (the tool case), and saves the three lists in the
// mission's CpdSet a few seconds later. So from the exit until that save, each planned item (PlanGear) gets rounds of
// signals (GearRoundSignals) that leave the same counts however often they run, and whether the game filled its lists
// before or after an earlier round.
//
// An id is never merged with its twin (PickupTwinOf): the two can have different homes.

#include "Guid.h"
#include "HeroItemLedger.h"
#include "LoadoutState.h"

#include <cstddef>
#include <cstdint>
#include <functional>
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
    bool twinOwned = false; // GearTwinOwned, or its twin goes to the same home at this exit (PlanGearItems)
    bool wallWiped = false; // the departure's wall is empty
    // Case items only. unsure: 47 may have more copies than carried says, so none may be taken off the loadout.
    // caseUnsure: the case may not have had, or kept, the copies inCase says, so none may be put there either.
    bool unsure = false;
    bool caseUnsure = false;
    bool excluded = false; // the hand-out guard keeps it out of the save
};

struct GearPlan {
    bool act = false;               // false: the item is left as the game saves it
    GearHome list = GearHome::None; // the home list that ends with exactly one copy
    size_t keep = 0;                // copies the loadout ends with, when trim
    size_t removes = 0;             // RemoveRepositoryId sent to the loadout each round, when trim
    bool trim = false;              // the loadout is edited
    bool newToHome = false;         // the home list had no copy at departure, a lent one aside
    const char* why = "";           // for the log
};

GearPlan PlanGear(PutAway mode, const GearFacts& facts);

// One item at the exit, before the departure's lists are read.
struct GearItem {
    Guid id;
    bool storable = false; // PickupItemKeepable
    bool tool = false;     // IsFreelancerTool
    // As in GearFacts: carried, touched, lentWall and excluded.
    size_t carried = 0;
    bool touched = false;
    bool lentWall = false;
    bool excluded = false;
    bool lentCase = false; // the Randomizer took it from the tool case for this mission
    // The Randomizer delivered it in a briefcase, from the tool case or not: the item events don't see it until 47
    // takes it out, so it is unsure. One from the tool case may never have left it (caseUnsure).
    bool briefcase = false;
    LedgerDoubts doubts; // HeroItemLedger::Doubts: with any, it is unsure
};

struct GearItemPlan {
    Guid id;
    GearFacts facts;
    GearPlan plan;
};

// Every item's plan, in the order given, against the departure's lists. Empty when the departure lacks the wall or the
// loadout. When it lacks the case, an item that belongs there has no home; when its case is stale (caseStale), such an
// item is left alone. Of two twins that would both be new to the same home, the first one planned goes there and the
// other counts as twinOwned.
std::optional<std::vector<GearItemPlan>> PlanGearItems(PutAway mode, const LoadoutState& departure,
                                                       std::span<const GearItem> items);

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
// the exit event itself, which may come before the game fills the loadout, with no round after it. It is empty for two
// kinds of plan, whose copies would then be saved twice: one that keeps copies in the loadout (the game would add its
// own to those pushed), and one that is newToHome (the game may leave a copy the home didn't have at departure).
std::vector<GearListEdit> GearRoundSignals(const GearPlan& plan, bool exitRound);

// Sends those signals one by one: send(list, push) sends a PushRepositoryId (push) or a RemoveRepositoryId, and
// returns false when it failed. The first failure ends the item's round, so the loadout is never emptied of an item its
// home didn't get, and nothing is pushed where a remove failed. False when one failed.
bool SendGearRound(const GearPlan& plan, bool exitRound, const std::function<bool(GearList list, bool push)>& send);

// The mission's save, against a plan that acts.
enum class GearVerdict : uint8_t {
    Unknown,    // the home list's count is not known
    Ok,         // as planned
    NotPutAway, // not in its home, still in the loadout
    Missing,    // fewer copies than planned
    Doubled,    // more copies than planned
};

// savedHome: the copies saved in plan.list (for a list this save leaves out, the live list's, which the save doesn't
// change); savedLoadout: the copies saved in the loadout.
GearVerdict JudgeGearSave(const GearPlan& plan, std::optional<size_t> savedHome, size_t savedLoadout);
// For the log: "OK", "NOT PUT AWAY: ...".
const char* GearVerdictText(GearVerdict verdict);

} // namespace fr
