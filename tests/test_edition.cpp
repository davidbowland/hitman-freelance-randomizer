#include "doctest.h"

#include "Edition.h"
#include "SettingsTable.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

constexpr std::array kEditions {fr::Edition::Randomizer, fr::Edition::Essentials, fr::Edition::Backup,
                                fr::Edition::Footsteps};

bool Lists(fr::Edition edition, fr::FeatureGroup group) {
    const auto groups = fr::EditionOf(edition).groups;
    return std::find(groups.begin(), groups.end(), group) != groups.end();
}

} // namespace

TEST_CASE("edition: every quality-of-life group is in the Randomizer and Essentials only") {
    // Over the registry itself, not a hand list: a QOL group dropped from Essentials' list fails here.
    size_t qol = 0;

    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        if (info.kind != fr::FeatureKind::QualityOfLife)
            continue;

        INFO(info.name);
        ++qol;
        CHECK(Lists(fr::Edition::Randomizer, info.group));
        CHECK(Lists(fr::Edition::Essentials, info.group));
        CHECK(fr::EditionHas(fr::Edition::Randomizer, info.group));
        CHECK(fr::EditionHas(fr::Edition::Essentials, info.group));
        CHECK_FALSE(fr::EditionHas(fr::Edition::Backup, info.group));
        CHECK_FALSE(fr::EditionHas(fr::Edition::Footsteps, info.group));
    }

    CHECK(qol > 0);
}

TEST_CASE("edition: the Randomizer has every group but the small editions' places and Essentials' own") {
    size_t places = 0;
    size_t essentialsOnly = 0;

    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        INFO(info.name);
        const bool place = info.kind == fr::FeatureKind::Place;
        const bool essentials = info.kind == fr::FeatureKind::Essentials;
        places += place;
        essentialsOnly += essentials;
        CHECK(Lists(fr::Edition::Randomizer, info.group) == !(place || essentials));

        if (place) {
            CHECK_FALSE(fr::EditionHas(fr::Edition::Essentials, info.group));
            CHECK(fr::EditionHas(fr::Edition::Backup, info.group));
            CHECK(fr::EditionHas(fr::Edition::Footsteps, info.group));
        }

        if (essentials) {
            CHECK(fr::EditionHas(fr::Edition::Essentials, info.group));
            CHECK_FALSE(fr::EditionHas(fr::Edition::Backup, info.group));
            CHECK_FALSE(fr::EditionHas(fr::Edition::Footsteps, info.group));
        }
    }

    CHECK(places > 0);
    CHECK(essentialsOnly > 0);
}

TEST_CASE("edition: a guard feature is in the Randomizer and one small edition") {
    size_t guards = 0;

    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        if (info.kind != fr::FeatureKind::Guards)
            continue;

        INFO(info.name);
        ++guards;
        CHECK(fr::EditionHas(fr::Edition::Randomizer, info.group));
        CHECK_FALSE(fr::EditionHas(fr::Edition::Essentials, info.group));
        CHECK(fr::EditionHas(fr::Edition::Backup, info.group) != fr::EditionHas(fr::Edition::Footsteps, info.group));
    }

    CHECK(guards > 0);
}

TEST_CASE("edition: no other edition has a randomizer group") {
    size_t randomizerOnly = 0;

    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        if (info.kind != fr::FeatureKind::Randomizer)
            continue;

        INFO(info.name);
        ++randomizerOnly;

        for (const fr::Edition e : kEditions) {
            CAPTURE(e);
            CHECK(fr::EditionHas(e, info.group) == (e == fr::Edition::Randomizer));
        }
    }

    CHECK(randomizerOnly > 0);
}

TEST_CASE("edition: Core and the mission logs are in every edition") {
    for (const fr::FeatureGroup group : {fr::FeatureGroup::Core, fr::FeatureGroup::MissionLogs}) {
        INFO(fr::FeatureGroupOf(group).name);

        for (const fr::Edition e : kEditions) {
            CAPTURE(e);
            CHECK(fr::EditionHas(e, group));
        }
    }
}

TEST_CASE("edition: each group appears at most once per list") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        std::set<fr::FeatureGroup> seen;

        for (const fr::FeatureGroup group : fr::EditionOf(e).groups) {
            INFO(fr::FeatureGroupOf(group).name);
            CHECK(seen.insert(group).second);
        }
    }
}

TEST_CASE("edition: every key a group lists is a row, and no key is listed twice") {
    std::map<std::string_view, std::string_view> owner;

    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        INFO(info.name);

        for (const std::string_view key : info.keys) {
            CAPTURE(key);
            const auto row = std::find_if(fr::AllSettings().begin(), fr::AllSettings().end(),
                                          [key](const fr::SettingInfo& setting) { return setting.key == key; });
            REQUIRE(row != fr::AllSettings().end());
            // The listing group owns the row.
            CHECK(fr::FeatureOfSetting(*row) == info.group);

            const auto added = owner.emplace(key, info.name);
            const std::string_view firstOwner = added.first->second;
            CAPTURE(firstOwner);
            CHECK(added.second);
        }
    }
}

TEST_CASE("edition: every QOL and Essentials-only group lists a key and has an Essentials group") {
    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        if (info.kind != fr::FeatureKind::QualityOfLife && info.kind != fr::FeatureKind::Essentials)
            continue;

        INFO(info.name);
        CHECK(!info.keys.empty());
        CHECK((info.essentialsGroup == fr::SettingGroup::FreeItems ||
               info.essentialsGroup == fr::SettingGroup::EssentialsUnowned ||
               info.essentialsGroup == fr::SettingGroup::EssentialsWeapons ||
               info.essentialsGroup == fr::SettingGroup::EssentialsMissions ||
               info.essentialsGroup == fr::SettingGroup::Safehouse));
    }
}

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

TEST_CASE("edition: FeatureOfSetting maps a row no group lists to a Randomizer-kind group") {
    std::set<std::string_view> listed;

    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups())
        listed.insert(info.keys.begin(), info.keys.end());

    size_t unlisted = 0;

    for (const fr::SettingInfo& info : fr::AllSettings()) {
        if (listed.contains(info.key))
            continue;

        CAPTURE(info.key);
        ++unlisted;
        // A Randomizer-only group, so no other edition shows or runs it.
        CHECK(fr::FeatureGroupOf(fr::FeatureOfSetting(info)).kind == fr::FeatureKind::Randomizer);
    }

    CHECK(unlisted > 0);
}

TEST_CASE("edition: Essentials has a QOL group's every row") {
    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        if (info.kind != fr::FeatureKind::QualityOfLife)
            continue;

        INFO(info.name);

        for (const std::string_view key : info.keys) {
            CAPTURE(key);
            CHECK(fr::FindSettingIn(fr::Edition::Essentials, key) != nullptr);
        }
    }
}

TEST_CASE("edition: only the Randomizer and Essentials run the quality-of-life features") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const auto groups = fr::EditionOf(e).groups;
        const bool holdsQol = std::any_of(groups.begin(), groups.end(), [](fr::FeatureGroup group) {
            return fr::FeatureGroupOf(group).kind == fr::FeatureKind::QualityOfLife;
        });
        CHECK(fr::EditionRunsQol(e) == holdsQol);
        // Every edition is one or the other.
        CHECK(fr::IsSmallEdition(e) != fr::EditionRunsQol(e));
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

            // No active Randomizer: Essentials runs, or the Randomizer is off and shows no card.
            const double delay = fr::UpdateCardDelaySeconds(kEditions[i], peers, card, false);
            CHECK(delay >= 0.0);
            // An active Randomizer changes only a paused Essentials' wait.
            if (kEditions[i] != fr::Edition::Essentials)
                CHECK(fr::UpdateCardDelaySeconds(kEditions[i], peers, card, true) == delay);

            if (fr::IsSmallEdition(kEditions[i])) {
                smallCards.emplace_back(delay, delay + card);
            }
            else {
                // Their cards show in the safehouse only, where a small edition's never does: no wait.
                CHECK(delay == 0.0);
            }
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
