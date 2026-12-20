#pragma once

// Pure part of the safehouse hand-out route fix (RandomLoadout.h, "Hand-out route"), and the check that the
// handed-out items arrived (JudgeHandoutArrival, below).
//
// What the game does ([assembly:/_pro/scenes/bricks/evergreen_setup.brick], brick 006864DBF5FD7CD4): each id the
// "Inventory items" list (edcffb1b8d7c1847) hands out goes through "Load items to inventory or add to gear wall"
// (28ee809ec619d2f4). There, once "gameflowindex ready" (ad67922af6f62c38) is true, "Poll gameflow index"
// (d709ad3ad59c486e, a ValueBool_Poll) polls a ValueBool_Operation (0d143801b3f279f5, ANY) of three checks on
// CPD_GameflowIndex (8b7ec53cdb27b412): "10 Check if exited to menu", "15 Check if hot lost", "16 Check if hot won".
// - PollFalse (every other index): "RepositoryItem" -> "Loaded item repository ID" -> the item is spawned and put in
//   47's pockets. The next id waits for that spawn.
// - PollTrue: "RepositoryItem 2" -> "Load persistent item from inventory" -> only "Send safehouse item loaded" (the
//   event the gear wall's own items use) and the next id at once. The item never reaches 47.
//
// Leaving the safehouse by the menu writes 10: the exit chain (FailOnExitToMenu_Trigger_01's receiver
// 5323aa41cec3326c -> 8c5afcdfa92c8e0f) fires, "10_ExittoMenu_Reset" (2344f2ed6b5ddfe7, an unconnected check of
// index 10) turns true, "Inventory items" is cleared and the save holds what 47 carries (log of 2026-12-01 02:43).
// The safehouse changes the index only when a destination is picked. Until then, every safehouse load sends 47's
// saved items down PollTrue, and a save made then (leaving with nothing) would drop them: they are in neither
// PersistentItems nor TransientItems.
//
// The fix: in the safehouse, while CPD_GameflowIndex is 10, the poll's PollTrue is blocked and PollFalse is sent on
// the same entity instead, so each item takes the normal path. The two pins are exclusive (one per poll), so an item
// is never sent both ways. Nothing is written to the CPD: the index stays 10 for everything else that reads it.
// 15 and 16 (the showdown lost or won) are left to the game.

#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace fr {

inline constexpr uint64_t kGameflowPollId = 0xd709'ad3a'd59c'486eull;  // "Poll gameflow index" (ValueBool_Poll)
inline constexpr uint64_t kGameflowIndexId = 0x8b7e'c53c'db27'b412ull; // "CPD_GameflowIndex" (ValueInt, m_nValue)

// CPD_GameflowIndex: the safehouse (or the game's exit chain) was left by the menu.
inline constexpr int32_t kGameflowExitedToMenu = 10;

enum class HandoutRoute {
    Keep,   // the game's choice stands
    ToHero, // PollTrue blocked, PollFalse sent: the item goes to 47
};

// The poll said PollTrue in the safehouse, with CPD_GameflowIndex read as gameflowIndex (empty: not readable).
// ToHero only for kGameflowExitedToMenu.
HandoutRoute JudgeHandoutRoute(std::optional<int32_t> gameflowIndex);

// "10 (exited to menu)", "16 (showdown won)", "7"; the names from the evergreen_setup checks.
std::string DescribeGameflowIndex(int32_t gameflowIndex);

// --- did the handed-out items arrive? ------------------------------------------------------------------------------
//
// ItemPickedUp is not proof either way: an item the hand-out route spawns straight into 47's pockets often sends
// none, though it arrives. GearSlotsUsed is the better judge: its rise since the hand-out began is set against the
// items' summed slot costs (fr::SlotCost). ItemPickedUp is only extra detail.

struct HandoutItemArrival {
    std::string text;            // for the log ("bbfeb648-... "(Device) Remote Emetic Gas" (base game)")
    std::optional<int32_t> cost; // its slot cost; empty when unknown
    bool pickedUp = false;       // ItemPickedUp seen for this copy
};

enum class HandoutVerdict : uint8_t {
    None,        // nothing handed out
    AllPickedUp, // every item sent ItemPickedUp
    AllBySlots,  // the GearSlotsUsed rise covers every item's cost
    Short,       // the rise falls short of the summed costs
    Unknown,     // GearSlotsUsed not seen, or a cost unknown: no judgment
};

struct HandoutArrival {
    HandoutVerdict verdict = HandoutVerdict::None;
    std::string text; // for the summary line
};

// items: the handed-out copies, in order. slotsBefore: GearSlotsUsed when the hand-out began; slotsNow: its latest
// value (empty: not seen). Missing items are named only when the slots pin them down (none of the slots left over
// after the ItemPickedUp items could belong to them, or only one item without ItemPickedUp costs anything);
// otherwise the shortfall is given in slots.
HandoutArrival JudgeHandoutArrival(std::span<const HandoutItemArrival> items, int32_t slotsBefore,
                                   std::optional<int32_t> slotsNow);

} // namespace fr
