#pragma once

// What the mod keeps from the CPD (CpdSet events): the item lists, the integers the loadout plan reads and the gear
// slots, merged from the game's events and kept in a small file in the mods folder. Shared by the random loadout
// (Loadout.h), putting gear away (GearReturn.h) and the item ownership the pickup notice and NPC labels read.

#include "Guid.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// --- What the mod keeps from the CPD (CpdSet events) ------------------------

// A CPD number as a CpdSet writes it ("45.000000", "45"), as an integer, or
// empty when it is not a whole number in int32 range.
std::optional<int32_t> ParseCpdInt(std::string_view value);

// The CPD values the plan needs, merged from every CpdSet (later values win)
// and the gear slot events; kept in a small file in the mods folder.
struct LoadoutState {
    std::map<std::string, std::vector<Guid>> lists; // every "...Items" key: InventoryItems, PersistentItems, ...
    std::map<std::string, int32_t> ints;            // OptinPayoutObjective, CPD_CampaignStep, *_ClientReq0N
    std::optional<int32_t> slotsTotal;              // GearSlotsTotal event
    std::optional<int32_t> slotsUsed;               // GearSlotsUsed event
    int64_t updatedUnix = 0;
    // The TransientItems list may be out of date: the mod was paused or off, or the save changed while it was away
    // (OwnershipState: MarkCaseStale, HealInventoryItems), and no CpdSet has carried the list since.
    bool caseStale = false;

    bool Empty() const;
    const std::vector<Guid>* List(std::string_view key) const;
    std::optional<int32_t> Int(std::string_view key) const;
};

// Copies of id in list (0 for none or no list).
size_t CountOf(const std::vector<Guid>* list, const Guid& id);

// What a CpdSet changed (for the log).
struct CpdMerge {
    std::vector<std::string> lists; // "PersistentItems (152)"
    std::vector<std::string> ints;  // "OptinPayoutObjective 123"
    size_t badIds = 0;              // list entries that are not GUIDs
};

// Merges a CpdSet event's JSON: its "Value" members whose key ends in
// "Items" and holds an array of GUID strings, and the integer members
// OptinPayoutObjective, CPD_CampaignStep and every *_ClientReq0N. A TransientItems list ends caseStale.
CpdMerge MergeCpdSet(LoadoutState& state, std::string_view eventJson);

// A GearSlotsTotal / GearSlotsUsed event's integer Value ("15"), or empty.
std::optional<int32_t> GearSlotsValue(std::string_view eventJson);

// The state file's first line.
std::string_view LoadoutStateHeader();

// The state as text (one "<section>.key=value" per line, no header) and
// back. Parse ignores unknown and malformed lines; empty when the text is not a
// state file.
std::string FormatLoadoutState(const LoadoutState& state, std::string_view section);
std::optional<LoadoutState> ParseLoadoutState(std::string_view text, std::string_view section);

// The string elements of a JSON array ("[\"a\", \"b\"]"); empty for
// anything else.
std::vector<std::string> JsonStringArray(std::string_view json);

} // namespace fr
