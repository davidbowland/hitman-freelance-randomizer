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

namespace {

constexpr std::array kEditions {fr::Edition::Randomizer, fr::Edition::Essentials};

bool Lists(fr::Edition edition, fr::FeatureGroup group) {
    const auto groups = fr::EditionOf(edition).groups;
    return std::find(groups.begin(), groups.end(), group) != groups.end();
}

} // namespace

TEST_CASE("edition: every quality-of-life group is in both editions") {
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
    }

    CHECK(qol > 0);
}

TEST_CASE("edition: every group is in the Randomizer's list") {
    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        INFO(info.name);
        CHECK(Lists(fr::Edition::Randomizer, info.group));
    }
}

TEST_CASE("edition: Essentials has no randomizer group") {
    size_t randomizerOnly = 0;

    for (const fr::FeatureGroup group : fr::EditionOf(fr::Edition::Essentials).groups) {
        INFO(fr::FeatureGroupOf(group).name);
        CHECK(fr::FeatureGroupOf(group).kind != fr::FeatureKind::Randomizer);
    }

    for (const fr::FeatureGroupInfo& info : fr::FeatureGroups()) {
        if (info.kind != fr::FeatureKind::Randomizer)
            continue;

        INFO(info.name);
        ++randomizerOnly;
        CHECK_FALSE(fr::EditionHas(fr::Edition::Essentials, info.group));
        CHECK(fr::EditionHas(fr::Edition::Randomizer, info.group));
    }

    CHECK(randomizerOnly > 0);
}

TEST_CASE("edition: Core and QolLogs are in both") {
    for (const fr::FeatureGroup group : {fr::FeatureGroup::Core, fr::FeatureGroup::QolLogs}) {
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
    const fr::EditionInfo& randomizer = fr::EditionOf(fr::Edition::Randomizer);
    const fr::EditionInfo& essentials = fr::EditionOf(fr::Edition::Essentials);

    CHECK(randomizer.edition == fr::Edition::Randomizer);
    CHECK(essentials.edition == fr::Edition::Essentials);
    CHECK(randomizer.modName != essentials.modName);
    CHECK(randomizer.manifestName != essentials.manifestName);
    CHECK(randomizer.displayName != essentials.displayName);

    CHECK(fr::SettingsFilePath(fr::Edition::Randomizer) != fr::SettingsFilePath(fr::Edition::Essentials));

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
        // Not a Core or QOL group, so Essentials never shows or runs it.
        CHECK(fr::FeatureGroupOf(fr::FeatureOfSetting(info)).kind == fr::FeatureKind::Randomizer);
    }

    CHECK(unlisted > 0);
}

TEST_CASE("edition: OtherEdition swaps the editions, and twice gives the original") {
    CHECK(fr::OtherEdition(fr::Edition::Randomizer) == fr::Edition::Essentials);
    CHECK(fr::OtherEdition(fr::Edition::Essentials) == fr::Edition::Randomizer);

    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        CHECK(fr::OtherEdition(e) != e);
        CHECK(fr::OtherEdition(fr::OtherEdition(e)) == e);
    }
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
