#pragma once

// The pure part of the item ownership's state (the mod's ItemOwnership.h): the live CPD state merged from the
// CpdSet and gear slot events, the departure snapshot a mission load freezes, and the state file's own lines.

#include "LoadoutState.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// What one CpdSet or gear slot event did to the live state.
struct OwnershipApply {
    bool dirty = false;              // the live state changed: save the state file
    std::optional<int32_t> slotsWas; // a gear slot event: the slot's value before it
    CpdMerge merge;                  // a CpdSet: what it merged (for the log)
};

// What a finished hand-out did to the stored InventoryItems (OwnershipState::HealInventoryItems).
struct InventoryHeal {
    bool live = false;         // the live InventoryItems was rewritten
    bool departure = false;    // the departure snapshot's InventoryItems was rewritten
    std::vector<Guid> dropped; // stored but not handed out (each copy)
    std::vector<Guid> added;   // handed out but not stored (each copy)
    std::vector<Guid> kept;    // stored, not handed out because the mod took it off the list (each copy)
    bool Changed() const { return live || departure; }
};

struct OwnershipState {
    LoadoutState live;                     // every CpdSet and gear slot event merged so far
    std::optional<LoadoutState> departure; // frozen at a mission load
    bool safehouseCpdSinceFreeze = false;  // the safehouse changed the live state since the last freeze

    // A mission load: the departure snapshot is frozen from the live state when the safehouse changed it since the
    // last freeze, or when there is none yet; a restart keeps it (so it plans the same loadout). True when frozen.
    bool FreezeForMission();

    // A CpdSet event's JSON merged into the live state (stamped p_Now when anything merged); in the safehouse the
    // change marks the departure snapshot stale.
    OwnershipApply ApplyCpdSet(std::string_view p_Json, bool p_Safehouse, int64_t p_Now);
    // A GearSlotsTotal (p_Total) or GearSlotsUsed event: only the safehouse's count, and only a changed value.
    OwnershipApply ApplyGearSlots(bool p_Total, std::string_view p_Json, bool p_Safehouse, int64_t p_Now);

    // "Inventory items" finished handing out handedOut (the saved copies: the game's own InventoryItems; never the
    // mod's own creations): the stored record is made to match it, so a stale entry lasts one hand-out at most. Lists
    // are compared as multisets (order alone is no change). The safehouse: the live list (a safehouse change: the
    // next mission load freezes it). A mission: the departure snapshot's list (it is what the mission handed out, and
    // a restart plans from it), and the live list only while it still equals the departure's (a mission CpdSet since
    // the freeze is the game's own newer value). modRemoved: ids the mod itself took off the list (the Randomizer's
    // hand-out guard). Their stored copies stay: the game's save may still hold them, and the guard finds what to
    // remove at the next load in this record. A list that had to change means the save changed while the mod was away,
    // so the stored TransientItems is marked stale with it (LoadoutState::caseStale): in the safehouse the live one
    // (the next freeze takes the mark along), in a mission the departure's, and the live one unless a CpdSet has
    // replaced it since the freeze. p_Now stamps a rewritten live state.
    InventoryHeal HealInventoryItems(const std::vector<Guid>& handedOut, const std::vector<Guid>& modRemoved,
                                     bool mission, int64_t p_Now);

    // The mod stops seeing the game's events (Freelancer Essentials pauses): the tool case may change unseen, even when
    // the loadout ends up the same, so the live and the departure's TransientItems are marked stale. A state without
    // that list has nothing to mark. True when a mark was added: save the state file.
    bool MarkCaseStale();

    // The state file's own lines: the header, the live and departure (when there is one) sections, the meta line.
    // Other sections' lines follow them in the file.
    std::string FileText() const;
    // The state file's text read back: the live section when the file has one, the departure section (none when
    // missing), the meta line. Other sections' lines are ignored.
    void LoadFileText(std::string_view p_Text);
};

// OwnershipState::MarkCaseStale on a state file's text, for a start with the mod off, when nobody holds the other
// sections: every other line is kept as it is. Empty when there is nothing to write: both are marked already, or the
// text has no TransientItems list (or isn't a state file).
std::optional<std::string> MarkFileCaseStale(std::string_view p_Text);

// Runs p_Hook with an apply-once wrapper of p_Apply, then makes sure p_Apply ran exactly once: whether the hook
// called the wrapper, skipped it, called it more than once or threw (the exception is rethrown after p_Apply runs).
void ApplyOnceAround(const std::function<void(const std::function<void()>& p_ApplyOnce)>& p_Hook,
                     const std::function<void()>& p_Apply);

} // namespace fr
