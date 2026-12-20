#include "doctest.h"

#include "CaseModels.h"
#include "Guid.h"
#include "Loadout.h"

#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace {

// How many of steps 0..count-1 (campaign 1234, one scene) pick each model; null: the ICA Briefcase.
std::map<const fr::DeliveryCaseInfo*, int> Tally(double chance, const std::set<int32_t>& enabled, int count) {
    std::map<const fr::DeliveryCaseInfo*, int> seen;

    for (int32_t step = 0; step < count; ++step)
        ++seen[fr::ChooseCaseModel(chance, enabled, 1234, "scene", step).model];

    return seen;
}

const fr::DeliveryCaseInfo* ModelInfo(int32_t settingId) {
    const fr::CaseModel* model = fr::FindCaseModelBySettingId(settingId);
    REQUIRE(model != nullptr);
    return &model->info;
}

} // namespace

TEST_CASE("case models: every model has its own setting id, pro.repo id, resource and name") {
    std::set<int32_t> settingIds;
    std::set<std::string> ids;
    std::set<uint64_t> runtimes;
    std::set<std::string> names;

    for (const fr::CaseModel& model : fr::CaseModels()) {
        CAPTURE(model.info.name);
        CHECK(model.settingId > 0);
        CHECK(settingIds.insert(model.settingId).second);
        CHECK(ids.insert(std::string(model.info.id)).second);
        CHECK(runtimes.insert(model.info.runtime).second);
        CHECK(!model.info.name.empty());
        CHECK(names.insert(std::string(model.info.name)).second);
        CHECK(fr::FindCaseModelBySettingId(model.settingId) == &model);
    }

    CHECK(fr::AllCaseModelIds() == settingIds);
    CHECK(fr::FindCaseModelBySettingId(0) == nullptr);
    CHECK(fr::FindCaseModelBySettingId(static_cast<int32_t>(settingIds.size()) + 1) == nullptr);
}

TEST_CASE("case models: each id is a GUID the spawned item's FormatGuid writes back the same") {
    // The delivery checks the spawned container by FormatGuid against the model's id.
    for (const fr::CaseModel& model : fr::CaseModels()) {
        CAPTURE(model.info.name);
        const std::optional<fr::Guid> id = fr::ParseGuid(model.info.id);
        REQUIRE(id);
        CHECK(fr::FormatGuid(*id) == model.info.id);
        // Never the game's own briefcase (the key the mod swaps away from and back to).
        CHECK(model.info.id != fr::kIcaBriefcaseId);
        CHECK(model.info.runtime != fr::kIcaBriefcaseCase.runtime);
    }
}

TEST_CASE("case models: the list text keeps the ids that name a model and reports the rest") {
    std::vector<std::string> bad;
    CHECK(fr::ParseCaseModelIds("3, 14, 99, x", bad) == std::set<int32_t> {3, 14});
    CHECK(std::set<std::string>(bad.begin(), bad.end()) == std::set<std::string> {"99", "x"});

    std::vector<std::string> none;
    CHECK(fr::ParseCaseModelIds("0, -1, 28", none).empty());
    CHECK(none.size() == 3);

    CHECK(fr::AllCaseModelIds().size() == fr::CaseModels().size());
}

TEST_CASE("case models: every entry the exclude list does not name is on") {
    // Nothing excluded (the default): every entry, so one added in a later version starts on.
    CHECK(fr::CaseModelIdsOn({}) == fr::AllCaseModelIds());

    const std::set<int32_t> on = fr::CaseModelIdsOn({3, 14, 99});
    CHECK(on.size() == fr::CaseModels().size() - 2);
    CHECK_FALSE(on.contains(3));
    CHECK_FALSE(on.contains(14));
    CHECK(on.contains(1));
    CHECK_FALSE(on.contains(99));

    // Everything excluded: none on, and no pick.
    CHECK(fr::CaseModelIdsOn(fr::AllCaseModelIds()).empty());
    CHECK(fr::ChooseCaseModel(1.0, fr::CaseModelIdsOn(fr::AllCaseModelIds()), 1, "scene", 0).model == nullptr);
}

TEST_CASE("case models: chance 0 never picks; chance 1 always does") {
    const std::set<int32_t> all = fr::AllCaseModelIds();

    for (int32_t seed = -50; seed < 50; ++seed) {
        CAPTURE(seed);
        const fr::CaseModelChoice none = fr::ChooseCaseModel(0.0, all, seed, "assembly:/scene.entity", seed * 7);
        CHECK(none.model == nullptr);
        CHECK(fr::ChooseCaseModel(1.0, all, seed, "assembly:/scene.entity", seed * 7).model != nullptr);
    }

    // Out of range or not a number: clamped, NaN as 0.
    CHECK(fr::ChooseCaseModel(-0.5, all, 1, "scene", 0).model == nullptr);
    CHECK(fr::ChooseCaseModel(std::numeric_limits<double>::quiet_NaN(), all, 1, "scene", 0).model == nullptr);
    CHECK(fr::ChooseCaseModel(7.0, all, 1, "scene", 0).model != nullptr);
}

TEST_CASE("case models: about the chance's share of missions get a model") {
    constexpr int kCount = 4000;
    const std::map<const fr::DeliveryCaseInfo*, int> seen = Tally(0.4, fr::AllCaseModelIds(), kCount);
    const int briefcase = seen.contains(nullptr) ? seen.at(nullptr) : 0;
    const double share = static_cast<double>(kCount - briefcase) / kCount;
    CHECK(std::abs(share - 0.4) < 0.03);
    // Every entry comes up over that many missions.
    CHECK(seen.size() == fr::CaseModels().size() + 1);
}

TEST_CASE("case models: only the enabled models come up, each about as often") {
    constexpr int kCount = 4000;
    const std::map<const fr::DeliveryCaseInfo*, int> seen = Tally(1.0, {3, 14}, kCount);
    REQUIRE(seen.size() == 2);
    REQUIRE(seen.contains(ModelInfo(3)));
    REQUIRE(seen.contains(ModelInfo(14)));
    CHECK(std::abs(seen.at(ModelInfo(3)) / static_cast<double>(kCount) - 0.5) < 0.03);

    // One enabled: always that one.
    const std::map<const fr::DeliveryCaseInfo*, int> one = Tally(1.0, {22}, 200);
    CHECK(one.size() == 1);
    CHECK(one.contains(ModelInfo(22)));
}

TEST_CASE("case models: ids that name no model are ignored") {
    const std::map<const fr::DeliveryCaseInfo*, int> seen = Tally(1.0, {0, 7, 28, -1}, 200);
    CHECK(seen.size() == 1);
    CHECK(seen.contains(ModelInfo(7)));

    const fr::CaseModelChoice none = fr::ChooseCaseModel(1.0, {0, 28, -1}, 1234, "scene", 3);
    CHECK(none.model == nullptr);
    CHECK(fr::ChooseCaseModel(1.0, {}, 1234, "scene", 3).model == nullptr);
}

TEST_CASE("case models: a restart gets the same case; other inputs roll apart") {
    const std::set<int32_t> all = fr::AllCaseModelIds();
    const auto pick = [&](int32_t seed, std::string_view scene, int32_t step) {
        return fr::ChooseCaseModel(0.5, all, seed, scene, step).model;
    };
    bool seedMatters = false;
    bool sceneMatters = false;
    bool stepMatters = false;

    for (int32_t step = 0; step < 50; ++step) {
        const fr::DeliveryCaseInfo* const first = pick(1234, "assembly:/a.entity", step);
        CHECK(pick(1234, "assembly:/a.entity", step) == first);
        seedMatters = seedMatters || pick(4321, "assembly:/a.entity", step) != first;
        sceneMatters = sceneMatters || pick(1234, "assembly:/b.entity", step) != first;
        stepMatters = stepMatters || pick(1234, "assembly:/a.entity", step + 1) != first;
    }

    CHECK(seedMatters);
    CHECK(sceneMatters);
    CHECK(stepMatters);
}

namespace {

fr::LoadoutItem Item(std::string name, std::string icon) {
    fr::LoadoutItem item;
    item.name = std::move(name);
    item.icon = std::move(icon);
    item.briefcase = true;
    return item;
}

// The setting ids of the bouquet and the bag (by kind, not by number).
int32_t IdOf(fr::DeliveryCase kind) {
    for (const fr::CaseModel& model : fr::CaseModels()) {
        if (model.info.kind == kind)
            return model.settingId;
    }

    FAIL("no entry of that kind");
    return 0;
}

} // namespace

TEST_CASE("case models: the bouquet and the leather bag are on the list") {
    const int32_t bouquet = IdOf(fr::DeliveryCase::Bouquet);
    const int32_t bag = IdOf(fr::DeliveryCase::LeatherBag);
    // On by default (nothing excluded), like every briefcase model.
    const std::set<int32_t> defaults = fr::CaseModelIdsOn({});
    CHECK(defaults.contains(bouquet));
    CHECK(defaults.contains(bag));

    // With only them enabled, a hit is one of the two, about as often each.
    constexpr int kCount = 4000;
    const std::map<const fr::DeliveryCaseInfo*, int> seen = Tally(1.0, {bouquet, bag}, kCount);
    REQUIRE(seen.size() == 2);
    CHECK(std::abs(seen.at(ModelInfo(bouquet)) / static_cast<double>(kCount) - 0.5) < 0.03);
}

TEST_CASE("case models: a briefcase model or no pick holds any item as it is") {
    const fr::LoadoutItem mallet = Item("Croquet Mallet", "melee");
    const fr::CaseModelChoice model = fr::ChooseCaseModel(1.0, {3}, 1234, "scene", 0);
    REQUIRE(model.model == ModelInfo(3));

    for (const fr::LoadoutItem* item : {&mallet, static_cast<const fr::LoadoutItem*>(nullptr)}) {
        CHECK(fr::FitCaseModel(model, {3}, item, 1234, "scene", 0).model == ModelInfo(3));
        CHECK(fr::FitCaseModel(fr::ChooseCaseModel(0.0, {3}, 1234, "scene", 0), {3}, item, 1234, "scene", 0).model ==
              nullptr);
    }
}

TEST_CASE("case models: a bouquet or bag keeps an item that fits and gives way for one that does not") {
    const int32_t bouquet = IdOf(fr::DeliveryCase::Bouquet);
    const int32_t bag = IdOf(fr::DeliveryCase::LeatherBag);
    const fr::LoadoutItem rifle = Item("Jaeger 7 Lancer", "sniperrifle");
    const fr::LoadoutItem mallet = Item("Croquet Mallet", "melee");
    const std::set<int32_t> enabled {bouquet, bag, 3, 14};
    int smallKept = 0;
    std::map<const fr::DeliveryCaseInfo*, int> refits;

    for (int32_t step = 0; step < 4000; ++step) {
        const fr::CaseModelChoice pick = fr::ChooseCaseModel(1.0, enabled, 1234, "scene", step);
        REQUIRE(pick.model != nullptr);

        // The rifle fits a small container: whatever was picked stands.
        CHECK(fr::FitCaseModel(pick, enabled, &rifle, 1234, "scene", step).model == pick.model);

        // The mallet never ends up in one; a briefcase model pick stands for it too.
        const fr::CaseModelChoice fit = fr::FitCaseModel(pick, enabled, &mallet, 1234, "scene", step);
        REQUIRE(fit.model != nullptr);
        CHECK(fit.model->kind == fr::DeliveryCase::Briefcase);

        if (pick.model->kind == fr::DeliveryCase::Briefcase) {
            CHECK(fit.model == pick.model);
            continue;
        }

        ++smallKept;
        ++refits[fit.model];
        // No item known (no packed briefcase item found): judged as one that does not fit, the same way.
        CHECK(fr::FitCaseModel(pick, enabled, nullptr, 1234, "scene", step).model == fit.model);
    }

    // About half the picks were the bouquet or the bag; their stand-ins are the two enabled models, about evenly.
    CHECK(std::abs(smallKept / 4000.0 - 0.5) < 0.03);
    REQUIRE(refits.size() == 2);
    CHECK(std::abs(refits.at(ModelInfo(3)) / static_cast<double>(smallKept) - 0.5) < 0.04);
}

TEST_CASE("case models: with no briefcase model enabled, an item that does not fit gets the ICA Briefcase") {
    const int32_t bouquet = IdOf(fr::DeliveryCase::Bouquet);
    const int32_t bag = IdOf(fr::DeliveryCase::LeatherBag);
    const fr::LoadoutItem mallet = Item("Croquet Mallet", "melee");
    const fr::LoadoutItem rifle = Item("Jaeger 7 Lancer", "sniperrifle");

    for (int32_t step = 0; step < 50; ++step) {
        const fr::CaseModelChoice pick = fr::ChooseCaseModel(1.0, {bouquet, bag}, 1234, "scene", step);
        REQUIRE(pick.model != nullptr);
        const fr::CaseModelChoice fit = fr::FitCaseModel(pick, {bouquet, bag}, &mallet, 1234, "scene", step);
        CHECK(fit.model == nullptr);
        CHECK(fit.why.find("melee") != std::string::npos);
        CHECK(fr::FitCaseModel(pick, {bouquet, bag}, &rifle, 1234, "scene", step).model == pick.model);
    }
}
