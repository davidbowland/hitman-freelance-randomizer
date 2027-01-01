#pragma once

// The mod's editions (Freelancer Randomizer, Freelancer Essentials, Backup Investigations, Loud Footsteps and
// Personalized Timers): their names and files, and how they get along when several are loaded. What an edition's
// Settings tab holds is in its ModSettings (ModSettings.h).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace fr {

// Backup, Footsteps and Timers are the small editions: one Randomizer feature each.
enum class Edition : uint8_t { Randomizer, Essentials, Backup, Footsteps, Timers };
constexpr size_t kEditionCount = 5;

struct EditionInfo {
    Edition edition;
    std::string_view displayName;  // "Freelancer Essentials": menu button, window title, notices, bug report
    std::string_view modName;      // "FreelancerEssentials": DLL stem, SDK section, log and file names
    std::string_view manifestName; // "essentials-manifest.json"
};

const EditionInfo& EditionOf(Edition edition);
// Backup and Footsteps: they run in the mission types the player picks (Places.h), beside an active Randomizer too. The
// others run in Freelancer alone.
bool WorksOutsideFreelancer(Edition edition);
// "Retail/mods/freelanceressentials.ini": the SDK's settings file, named after the lowercased modName.
std::string SettingsFilePath(Edition edition);
// Whether a loaded peer Randomizer runs its features: not loaded, false; loaded with the export missing (a release
// from before Essentials), true; else the export's answer.
bool PeerRandomizerActive(bool p_Loaded, std::optional<bool> p_Export);

// Whether the edition's update card shows in the Freelancer safehouse, and nowhere else: the editions that run in
// Freelancer alone. Backup's and Footsteps' never show there.
bool UpdateCardInSafehouse(Edition edition);
// Whether the built edition's update card may show in the scene now playing: the safehouse (UpdateCardInSafehouse); for
// Backup and Footsteps, the main menu or a mission they run in (p_RunsHere: Mod::RunsHere).
bool IsUpdateCardScene(Edition built, bool p_Safehouse, bool p_MainMenu, bool p_RunsHere);

// How long each edition's update card, and the Randomizer's settings-copy notice card, show.
inline constexpr double kNoticeCardSeconds = 12.0;
// The gap between one edition's card going away and the next one's showing.
inline constexpr double kUpdateCardGapSeconds = 2.0;

// How long an edition's picked update card waits, in seconds.
struct UpdateCardDelay {
    double seconds = 0.0; // from picking the notice
    // Beside an active Randomizer: from the end of its cards instead, once it says they are over (UpdateCardWait).
    // seconds then counts only for a Randomizer that can't say.
    std::optional<double> afterRandomizer;
};

// How long the built edition's card waits beside these loaded editions, as every edition's card is in the same place. A
// turn is p_CardSeconds (every card's display time) plus kUpdateCardGapSeconds.
// - In the safehouse, the Randomizer's cards go first, then Essentials', then Timers'. An active Randomizer
//   (p_RandomizerActive; the other two are paused) takes two turns, its settings-copy notice card's and its update
//   card's. One that is off takes one, and none beside Essentials (FreelancerMod::SuppressUpdateCard).
// - Elsewhere, Backup's goes first, then Footsteps'.
UpdateCardDelay PlanUpdateCardDelay(Edition built, std::span<const Edition> loadedPeers, double p_CardSeconds,
                                    bool p_RandomizerActive);

// An edition's notice cards of this session, for SessionCardsDone.
struct SessionCards {
    bool shown = true;               // it shows cards this session (the Randomizer: on this session)
    bool editionCardPicked = false;  // its own card's turn came (the Randomizer's settings-copy notice), shown or not
    bool editionCardVisible = false; // ... and it is on screen
    bool updatePicked = false;       // its update notice was picked (none to show counts)
    bool updateWaiting = false;      // ... and its card waits for its turn
    bool updateVisible = false;      // ... or is on screen
};
// Whether every card the edition shows this session is over: none shown, or each picked and gone. Until then a later
// card may still come (an updater not settled yet, an install downloading, the copy still at work).
bool SessionCardsDone(const SessionCards& p_Cards);

// A picked update card waiting for its turn, on ImGui's clock (seconds).
class UpdateCardWait {
public:
    UpdateCardWait(double p_PickedAt, const UpdateCardDelay& p_Delay) : m_PickedAt(p_PickedAt), m_Delay(p_Delay) {}

    // Each frame; true once the card may show. p_PeerDone: the active Randomizer's SessionCardsDone, asked by a paused
    // mod (empty: not asked, or a Randomizer from before the answer). p_CardScene: a scene the card shows in is
    // playing; a turn that comes outside one waits for the next. Beside an active Randomizer the wait starts over there
    // instead, or the cards of two paused mods would both be due as the player comes back. A clock that went back (a
    // new ImGui context) shows the card at once.
    bool Due(double p_Now, std::optional<bool> p_PeerDone, bool p_CardScene);

private:
    double m_PickedAt;
    UpdateCardDelay m_Delay;
    std::optional<double> m_PeerDoneAt;
};

// Defined once per DLL (src/editions/*.cpp); the host tests define it as Randomizer.
Edition BuiltEdition();

} // namespace fr
