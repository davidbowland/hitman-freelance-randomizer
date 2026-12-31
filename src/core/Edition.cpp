#include "Edition.h"
#include "Scene.h"

#include <algorithm>
#include <array>

namespace fr {

namespace {

// In enum order (checked below), so EditionOf indexes it.
constexpr std::array<EditionInfo, kEditionCount> kEditions {{
    {Edition::Randomizer, "Freelancer Randomizer", "FreelancerRandomizer", "manifest.json"},
    {Edition::Essentials, "Freelancer Essentials", "FreelancerEssentials", "essentials-manifest.json"},
    {Edition::Backup, "Backup Investigations", "BackupInvestigations", "backup-manifest.json"},
    {Edition::Footsteps, "Loud Footsteps", "LoudFootsteps", "footsteps-manifest.json"},
    {Edition::Timers, "Personalized Timers", "PersonalizedTimers", "timers-manifest.json"},
}};

static_assert([] {
    for (size_t i = 0; i < kEditionCount; ++i) {
        if (kEditions[i].edition != static_cast<Edition>(i))
            return false;
    }

    return true;
}());

} // namespace

const EditionInfo& EditionOf(Edition edition) {
    const size_t index = static_cast<size_t>(edition);
    return kEditions[index < kEditionCount ? index : 0];
}

bool IsSmallEdition(Edition edition) {
    return WorksOutsideFreelancer(edition) || edition == Edition::Timers;
}

bool WorksOutsideFreelancer(Edition edition) {
    return edition == Edition::Backup || edition == Edition::Footsteps;
}

std::string SettingsFilePath(Edition edition) {
    return "Retail/mods/" + ToLower(EditionOf(edition).modName) + ".ini";
}

bool PeerRandomizerActive(bool p_Loaded, std::optional<bool> p_Export) {
    return p_Loaded && p_Export.value_or(true);
}

bool UpdateCardInSafehouse(Edition edition) {
    return !IsSmallEdition(edition);
}

bool IsUpdateCardScene(Edition built, bool p_Safehouse, bool p_MainMenu, bool p_RunsHere) {
    if (UpdateCardInSafehouse(built))
        return p_Safehouse;

    return !p_Safehouse && (p_MainMenu || p_RunsHere);
}

double UpdateCardDelaySeconds(Edition built, std::span<const Edition> loadedPeers, double p_CardSeconds,
                              bool p_RandomizerActive) {
    if (built == Edition::Essentials && p_RandomizerActive)
        return 2.0 * (p_CardSeconds + kUpdateCardGapSeconds);

    if (!IsSmallEdition(built))
        return 0.0;

    const auto s_Before = std::count_if(loadedPeers.begin(), loadedPeers.end(),
                                        [built](Edition peer) { return IsSmallEdition(peer) && peer < built; });
    return static_cast<double>(s_Before) * (p_CardSeconds + kUpdateCardGapSeconds);
}

bool SessionCardsDone(const SessionCards& p_Cards) {
    if (!p_Cards.shown)
        return true;

    return p_Cards.editionCardPicked && !p_Cards.editionCardVisible && p_Cards.updatePicked && !p_Cards.updateWaiting &&
           !p_Cards.updateVisible;
}

bool UpdateCardWait::Due(double p_Now, std::optional<bool> p_PeerDone, bool p_CardScene) {
    if (p_Now < m_PickedAt)
        return true;

    bool s_Turn = false;

    if (p_PeerDone) {
        if (!*p_PeerDone)
            m_PeerDoneAt.reset();
        else if (!m_PeerDoneAt)
            m_PeerDoneAt = p_Now;

        s_Turn = m_PeerDoneAt && p_Now >= *m_PeerDoneAt + kUpdateCardGapSeconds;
    }
    else {
        s_Turn = p_Now >= m_PickedAt + m_Delay;
    }

    return s_Turn && p_CardScene;
}

} // namespace fr
