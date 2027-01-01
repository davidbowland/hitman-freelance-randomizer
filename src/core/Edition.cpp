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
    return !WorksOutsideFreelancer(edition);
}

bool IsUpdateCardScene(Edition built, bool p_Safehouse, bool p_MainMenu, bool p_RunsHere) {
    if (UpdateCardInSafehouse(built))
        return p_Safehouse;

    return !p_Safehouse && (p_MainMenu || p_RunsHere);
}

UpdateCardDelay PlanUpdateCardDelay(Edition built, std::span<const Edition> loadedPeers, double p_CardSeconds,
                                    bool p_RandomizerActive) {
    const auto s_Loaded = [loadedPeers](Edition peer) {
        return std::find(loadedPeers.begin(), loadedPeers.end(), peer) != loadedPeers.end();
    };
    const double s_Turn = p_CardSeconds + kUpdateCardGapSeconds;

    if (built == Edition::Footsteps)
        return {.seconds = s_Loaded(Edition::Backup) ? s_Turn : 0.0, .afterRandomizer = {}};

    if (built != Edition::Essentials && built != Edition::Timers)
        return {};

    const double s_Essentials = built == Edition::Timers && s_Loaded(Edition::Essentials) ? s_Turn : 0.0;

    if (p_RandomizerActive)
        return {.seconds = 2.0 * s_Turn + s_Essentials, .afterRandomizer = kUpdateCardGapSeconds + s_Essentials};

    // Beside Essentials, a Randomizer that is off shows no card.
    if (built == Edition::Timers && s_Essentials == 0.0 && s_Loaded(Edition::Randomizer))
        return {.seconds = s_Turn, .afterRandomizer = {}};

    return {.seconds = s_Essentials, .afterRandomizer = {}};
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

    if (m_Delay.afterRandomizer && !p_CardScene) {
        m_PickedAt = p_Now;
        m_PeerDoneAt.reset();
        return false;
    }

    bool s_Turn = false;

    if (m_Delay.afterRandomizer && p_PeerDone) {
        if (!*p_PeerDone)
            m_PeerDoneAt.reset();
        else if (!m_PeerDoneAt)
            m_PeerDoneAt = p_Now;

        s_Turn = m_PeerDoneAt && p_Now >= *m_PeerDoneAt + *m_Delay.afterRandomizer;
    }
    else {
        s_Turn = p_Now >= m_PickedAt + m_Delay.seconds;
    }

    return s_Turn && p_CardScene;
}

} // namespace fr
