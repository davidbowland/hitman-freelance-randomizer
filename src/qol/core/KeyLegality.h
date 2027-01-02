#pragma once

// Keys and keycards, legal in any disguise as key_legality says: the pure part (qol/mod/KeyLegal.h does the engine's
// part). What the setting says, which items are keys the game makes illegal to pick up, and where an action's legality
// is kept.
//
// Every action on an object has a ZIllegalActionEntity; with its m_bIsIllegal false, the action is legal to witnesses.
// It is reached by sub-entity ids, each looked up in the one before:
// - A keycard reader: a swipe action, then the steps of NextInInteraction.
// - A key's pickup: the item core somewhere under the key, its pickup action, then the steps of NextInInteraction.

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace fr {

enum class KeyLegality {
    Off,          // as in the normal game
    Use,          // swiping a keycard at a reader is legal in any disguise
    PickupAndUse, // and so is picking up a key or keycard
};

// key_legality's value, "off", "use" or "pickup_and_use"; empty for any other text.
std::optional<KeyLegality> ParseKeyLegality(std::string_view text);

// The keycard reader (setpiecehelpers_cardreader, its TBLU) and its two swipe actions (Interaction_Keycard and
// Interaction_Keycard_InWorld). Its other action, the electronic key hacker's, stays illegal.
inline constexpr uint64_t kCardReaderTblu = 0x00599C37E9A7E116ull;
inline constexpr std::array<uint64_t, 2> kCardSwipeIds {0x71fb318dd0f8d037ull, 0x7baa6f8357e86c72ull};

// The core every key is built on (itemcorenophys, its TBLU) and its pickup action.
inline constexpr uint64_t kItemCoreTblu = 0x0000B8314955A290ull;
inline constexpr uint64_t kItemPickupId = 0x40c3c15dcfeff8d9ull;

// The blueprint (TBLU) of a key or keycard that is illegal to pick up, in some disguises or in all. No other item has
// one of these blueprints.
bool IsIllegalKeyBlueprint(uint64_t blueprint);

// All of them, ascending (for the tests).
std::span<const uint64_t> IllegalKeyBlueprints();

// Where to look next inside an interaction.
struct InteractionStep {
    uint64_t id;          // the sub-entity to look up in it
    bool isIllegalAction; // that is the ZIllegalActionEntity; false: another interaction, one step further in
};

// The step from an interaction with this blueprint. inner: it was itself reached from another interaction. Empty for an
// interaction built another way, which is left alone.
std::optional<InteractionStep> NextInInteraction(uint64_t blueprint, bool inner);

} // namespace fr
