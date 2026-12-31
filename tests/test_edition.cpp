#include "doctest.h"

#include "Edition.h"
#include "support/ModSettingsTestUtil.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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
        CHECK(holdsQol == !fr::IsSmallEdition(e));
    }
}

TEST_CASE(
    "edition: the update card's scenes: the safehouse for the Randomizer and Essentials, else a small edition's") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const bool small = fr::IsSmallEdition(e);

        CHECK(fr::IsUpdateCardScene(e, true, false, false) == !small);
        CHECK(fr::IsUpdateCardScene(e, false, true, false) == small);
        CHECK(fr::IsUpdateCardScene(e, false, false, true) == small);
        CHECK(fr::IsUpdateCardScene(e, false, true, true) == small);
        // A mission the edition doesn't run in.
        CHECK_FALSE(fr::IsUpdateCardScene(e, false, false, false));
    }

    // Personalized Timers, paused (it runs nowhere) or not: at the main menu, never in the safehouse.
    for (const bool runsHere : {false, true}) {
        CHECK(fr::IsUpdateCardScene(fr::Edition::Timers, false, true, runsHere));
        CHECK_FALSE(fr::IsUpdateCardScene(fr::Edition::Timers, true, false, runsHere));
    }
}

TEST_CASE("edition: loaded small editions' update cards follow one another, and every card shows") {
    constexpr double card = 12.0;

    // Every set of loaded editions, each one asking with the others as its peers, all picking their notice at once in
    // the same scene.
    for (unsigned loaded = 1; loaded < (1u << kEditions.size()); ++loaded) {
        CAPTURE(loaded);
        std::vector<std::pair<double, double>> smallCards; // [shown, gone)

        for (size_t i = 0; i < kEditions.size(); ++i) {
            if (!(loaded & (1u << i)))
                continue;

            std::vector<fr::Edition> peers;

            // Last edition first: the peers' order doesn't matter.
            for (size_t j = kEditions.size(); j-- > 0;) {
                if (j != i && (loaded & (1u << j)))
                    peers.push_back(kEditions[j]);
            }

            // No active Randomizer: Essentials and Personalized Timers run, or the Randomizer is off and shows no card.
            const double delay = fr::UpdateCardDelaySeconds(kEditions[i], peers, card, false);
            CHECK(delay >= 0.0);
            // An active Randomizer changes only a paused Essentials' wait: a paused Personalized Timers' card is at the
            // main menu, where the Randomizer's never are.
            if (kEditions[i] != fr::Edition::Essentials)
                CHECK(fr::UpdateCardDelaySeconds(kEditions[i], peers, card, true) == delay);

            if (fr::IsSmallEdition(kEditions[i])) {
                smallCards.emplace_back(delay, delay + card);
            }
            else {
                // Their cards show in the safehouse only, where a small edition's never does: no wait.
                CHECK(delay == 0.0);
            }

            // The two places never mix.
            CHECK(fr::IsUpdateCardScene(kEditions[i], true, false, false) != fr::IsSmallEdition(kEditions[i]));
        }

        std::sort(smallCards.begin(), smallCards.end());

        if (!smallCards.empty())
            CHECK(smallCards.front().first == 0.0); // the first one doesn't wait

        // Never two on screen at once, the next one shown a gap after the last one went.
        for (size_t k = 1; k < smallCards.size(); ++k)
            CHECK(smallCards[k].first >= smallCards[k - 1].second + fr::kUpdateCardGapSeconds);
    }
}

TEST_CASE("edition: a paused Essentials' update card follows both of the Randomizer's safehouse cards") {
    constexpr double card = fr::kNoticeCardSeconds;
    const std::vector<fr::Edition> peers {fr::Edition::Randomizer};

    // The Randomizer posts its settings-copy notice card as the safehouse plays, and its update card the moment that
    // one is gone; Essentials picks its notice as the same scene plays.
    const double copyGone = card;
    const double updateGone = copyGone + card;
    const double delay = fr::UpdateCardDelaySeconds(fr::Edition::Essentials, peers, card, true);
    CHECK(delay >= updateGone + fr::kUpdateCardGapSeconds);

    // Running beside a Randomizer that is off (it shows no card): no wait.
    CHECK(fr::UpdateCardDelaySeconds(fr::Edition::Essentials, peers, card, false) == 0.0);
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
    fr::UpdateCardWait wait(100.0, 28.0);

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
    fr::UpdateCardWait left(0.0, 28.0);
    // Its turn came while the player was away from the safehouse: the next visit shows it.
    CHECK_FALSE(left.Due(40.0, true, false));
    CHECK_FALSE(left.Due(45.0, true, false));
    CHECK(left.Due(300.0, true, true));

    // No answer (a Randomizer from before FrRandomizerCardsDone, or a small mod): the fixed delay.
    fr::UpdateCardWait fixed(10.0, 28.0);
    CHECK_FALSE(fixed.Due(37.9, std::nullopt, true));
    CHECK_FALSE(fixed.Due(38.0, std::nullopt, false));
    CHECK(fixed.Due(38.0, std::nullopt, true));

    // A clock that went back (a new ImGui context): at once.
    fr::UpdateCardWait reset(50.0, 28.0);
    CHECK(reset.Due(1.0, false, false));
}
