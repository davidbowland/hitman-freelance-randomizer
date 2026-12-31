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

// Backup, Footsteps and Timers are the small editions (IsSmallEdition): one Randomizer feature each.
enum class Edition : uint8_t { Randomizer, Essentials, Backup, Footsteps, Timers };
constexpr size_t kEditionCount = 5;

struct EditionInfo {
    Edition edition;
    std::string_view displayName;  // "Freelancer Essentials": menu button, window title, notices, bug report
    std::string_view modName;      // "FreelancerEssentials": DLL stem, SDK section, log and file names
    std::string_view manifestName; // "essentials-manifest.json"
};

const EditionInfo& EditionOf(Edition edition);
// Backup, Footsteps and Timers: one Randomizer feature alone.
bool IsSmallEdition(Edition edition);
// Backup and Footsteps: they run in the mission types the player picks (Places.h), beside an active Randomizer too. The
// others run in Freelancer alone.
bool WorksOutsideFreelancer(Edition edition);
// "Retail/mods/freelanceressentials.ini": the SDK's settings file, named after the lowercased modName.
std::string SettingsFilePath(Edition edition);
// Whether a loaded peer Randomizer runs its features: not loaded, false; loaded with the export missing (a release
// from before Essentials), true; else the export's answer.
bool PeerRandomizerActive(bool p_Loaded, std::optional<bool> p_Export);

// Whether the edition's update card shows in the Freelancer safehouse, and nowhere else: the Randomizer and Essentials.
bool UpdateCardInSafehouse(Edition edition);
// Whether the built edition's update card may show in the scene now playing: the Randomizer and Essentials in the
// Freelancer safehouse; a small edition at the main menu, or in a mission it runs in (p_RunsHere: Mod::RunsHere; false
// while paused). So the safehouse never shows a small edition's card, nor a mission the other two's.
bool IsUpdateCardScene(Edition built, bool p_Safehouse, bool p_MainMenu, bool p_RunsHere);

// How long each edition's update card, and the Randomizer's settings-copy notice card, show.
inline constexpr double kNoticeCardSeconds = 12.0;
// The gap between one edition's card going away and the next one's showing.
inline constexpr double kUpdateCardGapSeconds = 2.0;

// How long the built edition waits, from picking its update notice, before showing its card, beside these loaded
// editions: every edition's card is in the same place. p_CardSeconds: every card's display time.
// - A small edition: the small editions show theirs in the same scenes, so each loaded one earlier in the enum goes
//   first, for p_CardSeconds plus kUpdateCardGapSeconds. A paused one too: the Randomizer's cards are never there.
// - Essentials beside an active Randomizer (p_RandomizerActive; Essentials is paused): both show theirs in the
//   safehouse, and the Randomizer's settings-copy notice card, then its update card, go first:
//   2 × (p_CardSeconds + kUpdateCardGapSeconds). Only the fallback for a Randomizer that can't say when its cards are
//   done (UpdateCardWait).
// - Otherwise zero: the Randomizer's and Essentials' cards show only where a small edition's never does.
double UpdateCardDelaySeconds(Edition built, std::span<const Edition> loadedPeers, double p_CardSeconds,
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
    // p_Delay: UpdateCardDelaySeconds' answer.
    UpdateCardWait(double p_PickedAt, double p_Delay) : m_PickedAt(p_PickedAt), m_Delay(p_Delay) {}

    // Each frame; true once the card may show. p_PeerDone: the active Randomizer's SessionCardsDone, asked by a paused
    // Essentials (empty: not asked, or a Randomizer from before the answer, so the fixed delay counts). With an
    // answer, the card shows kUpdateCardGapSeconds after it was last seen turning true. p_CardScene: a scene the card
    // shows in is playing; a turn that comes outside one waits for the next. A clock that went back (a new ImGui
    // context) shows it at once.
    bool Due(double p_Now, std::optional<bool> p_PeerDone, bool p_CardScene);

private:
    double m_PickedAt;
    double m_Delay;
    std::optional<double> m_PeerDoneAt;
};

// Defined once per DLL (src/editions/*.cpp); the host tests define it as Randomizer.
Edition BuiltEdition();

} // namespace fr
