#pragma once

// Showdown selection (setting showdown_auto_select; src/qol/mod/ShowdownSelect.h): the pure part. When the showdown is
// the only mission left in the campaign, its location is selected in the safehouse without the map being opened, once
// per visit. Here: the ids, when to select, and which location is the showdown.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace fr {

// In the safehouse brick (kSafehouseBrickRid), beside Showdown_Active and VBB_LeaderCorneredStateActive (QolGameIds.h).
inline constexpr uint64_t kAllMissionDataLoadedId = 0x9350'c403'5d36'fea3ull; // AllMissionDataLoaded
inline constexpr uint64_t kAnyDestinationSetId = 0x5297'e746'4fd2'b95eull;    // AnyDestinationSet
inline constexpr uint64_t kCampaignStatusId = 0x08da'54c0'1df8'ddc6ull;       // CampaignStatus (m_territories)
inline constexpr uint64_t kWorldMapId = 0xc0a0'34a7'fa9e'f379ull;             // Setpiece_Evergreen_WorldMap_Unique

// In the map.
inline constexpr uint64_t kWorldMapOpenId = 0x8107'9cc8'409b'402full; // IsOpenOrOpening WorldMap
// TravelDestinationTransmitter: one in each of the map's location entries.
inline constexpr uint64_t kTravelTransmitterId = 0xf588'c711'd34b'db0cull;

// How long the showdown has to be there to select, in a row. Showdown_Active can be wrongly true for a visit's first
// seconds (PrestigeShowdownFlags in src/randomizer/core/PrestigeCards.h).
inline constexpr double kShowdownSettleSeconds = 5.0;
// How long a selection sent to the game may take to show.
inline constexpr double kShowdownConfirmSeconds = 2.0;

// The safehouse's state; empty: unreadable.
struct ShowdownReading {
    std::optional<bool> dataLoaded;     // every mission's saved data is loaded
    std::optional<bool> showdownActive; // a campaign is active and one mission is left
    std::optional<bool> anySelected;    // some location is selected
    std::optional<bool> mapOpen;        // the player has the map open, or is opening it

    bool operator==(const ShowdownReading&) const = default;
};

enum class ShowdownStep {
    None,
    Select,           // select the showdown now
    SetShowdownState, // the selection took: set the safehouse's showdown state
    AlreadySelected,  // the player selected it first
    NotTaken,         // the selection didn't show in time
    Unreadable,       // a value needed can't be read
};

// When to select, for one safehouse visit. Every step but None and Select is the last one.
class ShowdownSelector {
public:
    // seconds: since the last call.
    ShowdownStep Next(const ShowdownReading& reading, double seconds);
    bool Done() const { return m_State == State::Done; }

private:
    enum class State { Waiting, Confirming, Done };

    ShowdownStep Wait(const ShowdownReading& reading, double seconds);
    ShowdownStep Confirm(const ShowdownReading& reading, double seconds);
    ShowdownStep Finish(ShowdownStep step);

    State m_State = State::Waiting;
    std::optional<double> m_ReadySeconds; // seconds the showdown has been there to select; empty: it isn't
    double m_SecondsSinceSelect = 0.0;
};

// The index of the one true value; empty when none or several are true, or any is empty.
std::optional<size_t> OnlyShowdown(std::span<const std::optional<bool>> hot);

} // namespace fr
