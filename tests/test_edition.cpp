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

TEST_CASE("edition: the Randomizer has every group but the places, which only the small editions have") {
    size_t places = 0;

    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        INFO(info.name);
        const bool place = info.kind == fr::FeatureKind::Place;
        places += place;
        CHECK(Lists(fr::Edition::Randomizer, info.group) == !place);

        if (place) {
            CHECK_FALSE(fr::EditionHas(fr::Edition::Essentials, info.group));
            CHECK(fr::EditionHas(fr::Edition::Backup, info.group));
            CHECK(fr::EditionHas(fr::Edition::Footsteps, info.group));
        }
    }

    CHECK(places > 0);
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

    CHECK(guards == 2);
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

TEST_CASE("edition: every QOL group lists a key and has an Essentials group") {
    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        if (info.kind != fr::FeatureKind::QualityOfLife)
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

TEST_CASE("edition: at most one small edition draws the update card, none beside the Randomizer or Essentials") {
    // Every set of loaded editions, each one asking with the others as its peers.
    for (unsigned loaded = 1; loaded < (1u << kEditions.size()); ++loaded) {
        CAPTURE(loaded);
        size_t smallLoaded = 0;
        size_t smallDrawing = 0;
        bool bigLoaded = false;

        for (size_t i = 0; i < kEditions.size(); ++i) {
            if (!(loaded & (1u << i)))
                continue;

            std::vector<fr::Edition> peers;

            // Last edition first: the peers' order doesn't matter.
            for (size_t j = kEditions.size(); j-- > 0;) {
                if (j != i && (loaded & (1u << j)))
                    peers.push_back(kEditions[j]);
            }

            const bool draws = fr::DrawsUpdateCard(kEditions[i], peers);

            if (fr::IsSmallEdition(kEditions[i])) {
                ++smallLoaded;
                smallDrawing += draws;
            }
            else {
                bigLoaded = true;
                // Their own rules decide; a small edition never takes their card away.
                CHECK(draws);
            }
        }

        // Exactly one when only small editions are loaded, so an update is never left without a card.
        CHECK(smallDrawing == (!bigLoaded && smallLoaded > 0 ? 1u : 0u));
    }
}
