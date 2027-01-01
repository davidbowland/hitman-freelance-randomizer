#include "doctest.h"

#include "Edition.h"
#include "support/ModSettingsTestUtil.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using fr::test::IsSmallEdition;
using fr::test::kEditions;
using fr::test::SettingsOf;

TEST_CASE("edition: the editions' names and files differ") {
    std::set<std::string_view> modNames, manifestNames, displayNames;
    std::set<std::string> files;

    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const fr::EditionInfo& info = fr::EditionOf(e);
        CHECK(info.edition == e);
        CHECK(modNames.insert(info.modName).second);
        CHECK(manifestNames.insert(info.manifestName).second);
        CHECK(displayNames.insert(info.displayName).second);
        CHECK(files.insert(fr::SettingsFilePath(e)).second);
    }

    // The SDK's file: under Retail/mods, the mod name lowercased, with .ini.
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        std::string lower(fr::EditionOf(e).modName);
        std::transform(lower.begin(), lower.end(), lower.begin(),
                       [](char ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch; });
        CHECK(lower != fr::EditionOf(e).modName);
        CHECK(fr::SettingsFilePath(e) == "Retail/mods/" + lower + ".ini");
    }
}

TEST_CASE("edition: PeerRandomizerActive is the export's answer when loaded, active without it") {
    // Not loaded: never active, whatever the export would say.
    CHECK_FALSE(fr::PeerRandomizerActive(false, std::nullopt));
    CHECK_FALSE(fr::PeerRandomizerActive(false, true));
    // Loaded, export missing (a release from before Essentials): active.
    CHECK(fr::PeerRandomizerActive(true, std::nullopt));
    // Loaded: the export's answer.
    CHECK(fr::PeerRandomizerActive(true, true));
    CHECK_FALSE(fr::PeerRandomizerActive(true, false));
}

TEST_CASE("edition: only the Randomizer and Essentials run the quality-of-life features") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const auto rows = fr::QolRows();
        const bool holdsQol = std::any_of(rows.begin(), rows.end(), [e](const fr::SettingInfo& info) {
            return fr::FindSetting(SettingsOf(e), info.key) != nullptr;
        });
        CHECK(holdsQol == !IsSmallEdition(e));
    }
}

TEST_CASE("edition: the update card's scenes: the safehouse, or the main menu and missions for a mod that runs there") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const bool outside = fr::WorksOutsideFreelancer(e);

        CHECK(fr::IsUpdateCardScene(e, true, false, false) == !outside);
        CHECK(fr::IsUpdateCardScene(e, false, true, false) == outside);
        CHECK(fr::IsUpdateCardScene(e, false, false, true) == outside);
        // A mission the edition doesn't run in.
        CHECK_FALSE(fr::IsUpdateCardScene(e, false, false, false));
    }
}

namespace {

enum class RandomizerIs { Absent, Off, On, OnButCantSay };

struct ShownCard {
    fr::Edition edition;
    double from = 0.0;
};

// The cards of one session, in the order shown. Every loaded edition has an update to announce and settles at once. The
// scene its cards show in plays until p_LeftAt, then again from p_BackAt on.
std::vector<ShownCard> PlaySession(const std::vector<fr::Edition>& p_Loaded, RandomizerIs p_Randomizer,
                                   bool p_Safehouse, double p_LeftAt, double p_BackAt) {
    constexpr double card = fr::kNoticeCardSeconds;
    const bool on = p_Randomizer == RandomizerIs::On || p_Randomizer == RandomizerIs::OnButCantSay;
    const auto loaded = [&p_Loaded](fr::Edition e) {
        return std::find(p_Loaded.begin(), p_Loaded.end(), e) != p_Loaded.end();
    };
    std::vector<ShownCard> shown;
    std::vector<std::pair<fr::Edition, fr::UpdateCardWait>> waits;
    std::optional<double> copyFrom;   // the active Randomizer's settings-copy notice card
    std::optional<double> updateFrom; // the Randomizer's update card

    for (const fr::Edition e : p_Loaded) {
        if (e == fr::Edition::Randomizer || !fr::IsUpdateCardScene(e, p_Safehouse, !p_Safehouse, false))
            continue;

        std::vector<fr::Edition> peers;
        std::copy_if(p_Loaded.begin(), p_Loaded.end(), std::back_inserter(peers),
                     [e](fr::Edition peer) { return peer != e; });
        // An active Randomizer pauses the mods that run in Freelancer alone.
        waits.emplace_back(
            e, fr::UpdateCardWait(0.0, fr::PlanUpdateCardDelay(e, peers, card, on && !fr::WorksOutsideFreelancer(e))));
    }

    for (double now = 0.0; now < p_BackAt + 200.0; now += 0.5) {
        const bool playing = now < p_LeftAt || now >= p_BackAt;

        if (loaded(fr::Edition::Randomizer) && p_Safehouse && playing) {
            if (on && !copyFrom) {
                copyFrom = now;
                shown.push_back({fr::Edition::Randomizer, now});
            }

            const bool suppressed = !on && loaded(fr::Edition::Essentials);

            if (!updateFrom && !suppressed && (!on || now >= *copyFrom + card)) {
                updateFrom = now;
                shown.push_back({fr::Edition::Randomizer, now});
            }
        }

        std::optional<bool> done;

        if (p_Randomizer == RandomizerIs::On)
            done = fr::SessionCardsDone({.shown = true,
                                         .editionCardPicked = copyFrom.has_value(),
                                         .editionCardVisible = copyFrom && now < *copyFrom + card,
                                         .updatePicked = updateFrom.has_value(),
                                         .updateWaiting = false,
                                         .updateVisible = updateFrom && now < *updateFrom + card});

        std::erase_if(waits, [&](auto& wait) {
            if (!wait.second.Due(now, done, playing))
                return false;

            shown.push_back({wait.first, now});
            return true;
        });
    }

    CHECK(waits.empty()); // every card shows
    return shown;
}

} // namespace

TEST_CASE("edition: no two loaded mods' cards overlap, and they show in the editions' order") {
    for (unsigned set = 1; set < (1u << kEditions.size()); ++set) {
        CAPTURE(set);
        std::vector<fr::Edition> loaded;

        // Last edition first: the peers' order doesn't matter.
        for (size_t i = kEditions.size(); i-- > 0;) {
            if (set & (1u << i))
                loaded.push_back(kEditions[i]);
        }

        const bool hasRandomizer = loaded.back() == fr::Edition::Randomizer;
        const std::vector<RandomizerIs> states =
            hasRandomizer ? std::vector {RandomizerIs::Off, RandomizerIs::On, RandomizerIs::OnButCantSay}
                          : std::vector {RandomizerIs::Absent};

        for (const RandomizerIs state : states) {
            CAPTURE(static_cast<int>(state));

            for (const bool safehouse : {true, false}) {
                CAPTURE(safehouse);

                // The player stays, or leaves during any card or wait and comes back much later.
                for (double leftAt = 1.0; leftAt <= 61.0; leftAt += 4.0) {
                    CAPTURE(leftAt);
                    const std::vector<ShownCard> shown = PlaySession(loaded, state, safehouse, leftAt, 300.0);

                    if (!shown.empty())
                        CHECK(shown.front().from == 0.0); // the first one doesn't wait

                    for (size_t k = 1; k < shown.size(); ++k) {
                        CAPTURE(k);
                        CHECK(shown[k - 1].edition <= shown[k].edition);
                        // The Randomizer's own two cards follow each other without a gap.
                        const double gap =
                            shown[k].edition == fr::Edition::Randomizer ? 0.0 : fr::kUpdateCardGapSeconds;
                        CHECK(shown[k].from >= shown[k - 1].from + fr::kNoticeCardSeconds + gap);
                    }
                }
            }
        }
    }
}

TEST_CASE("edition: a card waits only for the cards that share its scene") {
    using E = fr::Edition;
    constexpr double card = fr::kNoticeCardSeconds;
    constexpr double turn = card + fr::kUpdateCardGapSeconds;
    const auto delay = [](E built, std::vector<E> peers) {
        return fr::PlanUpdateCardDelay(built, peers, card, false).seconds;
    };

    CHECK(delay(E::Timers, {}) == 0.0);
    CHECK(delay(E::Timers, {E::Backup, E::Footsteps}) == 0.0);
    CHECK(delay(E::Timers, {E::Essentials}) == turn);
    CHECK(delay(E::Timers, {E::Randomizer}) == turn);
    // Beside Essentials, a Randomizer that is off shows no card.
    CHECK(delay(E::Timers, {E::Randomizer, E::Essentials}) == turn);
    CHECK(delay(E::Essentials, {E::Randomizer, E::Backup, E::Footsteps, E::Timers}) == 0.0);
    CHECK(delay(E::Backup, {E::Randomizer, E::Essentials, E::Footsteps, E::Timers}) == 0.0);
    CHECK(delay(E::Footsteps, {E::Randomizer, E::Essentials, E::Timers}) == 0.0);
}

TEST_CASE("edition: SessionCardsDone holds once every card is picked and gone, or none is shown") {
    fr::SessionCards cards;
    CHECK_FALSE(fr::SessionCardsDone(cards)); // nothing picked yet: a card may still come

    cards.editionCardPicked = true;
    cards.editionCardVisible = true;
    CHECK_FALSE(fr::SessionCardsDone(cards));
    cards.editionCardVisible = false;
    CHECK_FALSE(fr::SessionCardsDone(cards)); // the update notice not picked yet (updater not settled)

    cards.updatePicked = true;
    cards.updateWaiting = true;
    CHECK_FALSE(fr::SessionCardsDone(cards));
    cards.updateWaiting = false;
    cards.updateVisible = true;
    CHECK_FALSE(fr::SessionCardsDone(cards));
    cards.updateVisible = false;
    CHECK(fr::SessionCardsDone(cards));

    // Not showing cards this session: done whatever the rest says.
    CHECK(fr::SessionCardsDone(fr::SessionCards {.shown = false}));
}

TEST_CASE("edition: UpdateCardWait follows the Randomizer's answer, plus the gap") {
    constexpr double gap = fr::kUpdateCardGapSeconds;
    fr::UpdateCardWait wait(100.0, {.seconds = 28.0, .afterRandomizer = gap});

    // The Randomizer's cards run late (its updater settles at 150): no card, however long past the fixed delay.
    CHECK_FALSE(wait.Due(130.0, false, true));
    CHECK_FALSE(wait.Due(149.0, false, true));
    CHECK_FALSE(wait.Due(150.0, true, true));
    CHECK_FALSE(wait.Due(150.0 + gap / 2, true, true));
    // A new card of the Randomizer's starts the gap over.
    CHECK_FALSE(wait.Due(151.0, false, true));
    CHECK_FALSE(wait.Due(160.0, true, true));
    CHECK_FALSE(wait.Due(160.0 + gap / 2, true, true));
    CHECK(wait.Due(160.0 + gap, true, true));
}

TEST_CASE("edition: UpdateCardWait waits for a card scene, and an older Randomizer's fixed delay") {
    constexpr double gap = fr::kUpdateCardGapSeconds;
    // Its turn came while the player was away from the safehouse: the wait starts over at the next visit.
    fr::UpdateCardWait left(0.0, {.seconds = 28.0, .afterRandomizer = gap});
    CHECK_FALSE(left.Due(40.0, true, false));
    CHECK_FALSE(left.Due(45.0, true, false));
    CHECK_FALSE(left.Due(300.0, true, true));
    CHECK(left.Due(300.0 + gap, true, true));

    // No answer (a Randomizer from before FrRandomizerCardsDone): the fixed delay, from the last moment away.
    fr::UpdateCardWait older(10.0, {.seconds = 28.0, .afterRandomizer = gap});
    CHECK_FALSE(older.Due(37.0, std::nullopt, true));
    CHECK_FALSE(older.Due(37.5, std::nullopt, false));
    CHECK_FALSE(older.Due(65.0, std::nullopt, true));
    CHECK(older.Due(65.5, std::nullopt, true));

    // No active Randomizer: a turn that came while away is due at the next scene.
    fr::UpdateCardWait fixed(10.0, {.seconds = 14.0, .afterRandomizer = {}});
    CHECK_FALSE(fixed.Due(23.5, std::nullopt, true));
    CHECK_FALSE(fixed.Due(24.0, std::nullopt, false));
    CHECK(fixed.Due(300.0, std::nullopt, true));

    // A clock that went back (a new ImGui context): at once.
    fr::UpdateCardWait reset(50.0, {.seconds = 28.0, .afterRandomizer = gap});
    CHECK(reset.Due(1.0, false, false));
}
