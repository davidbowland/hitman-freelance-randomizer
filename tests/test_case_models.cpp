#include "doctest.h"

#include "CaseModels.h"
#include "Guid.h"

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
        // Not the game's own briefcase or a small container.
        CHECK(model.info.id != fr::kIcaBriefcaseId);
        CHECK(model.info.id != fr::DeliveryCaseOf(fr::DeliveryCase::Bouquet).id);
        CHECK(model.info.id != fr::DeliveryCaseOf(fr::DeliveryCase::LeatherBag).id);
    }
}

TEST_CASE("case models: the list text keeps the ids that name a model and reports the rest") {
    std::vector<std::string> bad;
    CHECK(fr::ParseCaseModelIds("3, 14, 99, x", bad) == std::set<int32_t> {3, 14});
    CHECK(std::set<std::string>(bad.begin(), bad.end()) == std::set<std::string> {"99", "x"});

    std::vector<std::string> none;
    CHECK(fr::ParseCaseModelIds("0, -1, 26", none).empty());
    CHECK(none.size() == 3);

    // The default checks every model.
    std::vector<std::string> defaultBad;
    CHECK(fr::ParseCaseModelIds(fr::kDefaultCaseModelList, defaultBad) == fr::AllCaseModelIds());
    CHECK(defaultBad.empty());
    CHECK(fr::AllCaseModelIds().size() == fr::CaseModels().size());
}

TEST_CASE("case models: chance 0 never picks; chance 1 always does") {
    const std::set<int32_t> all = fr::AllCaseModelIds();

    for (int32_t seed = -50; seed < 50; ++seed) {
        CAPTURE(seed);
        const fr::CaseModelChoice none = fr::ChooseCaseModel(0.0, all, seed, "assembly:/scene.entity", seed * 7);
        CHECK(none.model == nullptr);
        CHECK(!none.why.empty());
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
    // All 25 come up over that many missions.
    CHECK(seen.size() == fr::CaseModels().size() + 1);
}

TEST_CASE("case models: only the checked models come up, each about as often") {
    constexpr int kCount = 4000;
    const std::map<const fr::DeliveryCaseInfo*, int> seen = Tally(1.0, {3, 14}, kCount);
    REQUIRE(seen.size() == 2);
    REQUIRE(seen.contains(ModelInfo(3)));
    REQUIRE(seen.contains(ModelInfo(14)));
    CHECK(std::abs(seen.at(ModelInfo(3)) / static_cast<double>(kCount) - 0.5) < 0.03);

    // One checked: always that one.
    const std::map<const fr::DeliveryCaseInfo*, int> one = Tally(1.0, {22}, 200);
    CHECK(one.size() == 1);
    CHECK(one.contains(ModelInfo(22)));
}

TEST_CASE("case models: ids that name no model are ignored") {
    const std::map<const fr::DeliveryCaseInfo*, int> seen = Tally(1.0, {0, 7, 26, -1}, 200);
    CHECK(seen.size() == 1);
    CHECK(seen.contains(ModelInfo(7)));

    const fr::CaseModelChoice none = fr::ChooseCaseModel(1.0, {0, 26, -1}, 1234, "scene", 3);
    CHECK(none.model == nullptr);
    CHECK(!none.why.empty());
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

TEST_CASE("case models: the model roll is apart from the bouquet roll") {
    // With the same inputs, the briefcase model hit at 50% does not follow the bouquet roll at 50%.
    fr::LoadoutItem rifle;
    rifle.name = "Jaeger 7 Lancer";
    rifle.icon = "sniperrifle";
    rifle.briefcase = true;
    int agree = 0;
    constexpr int kCount = 2000;

    for (int32_t step = 0; step < kCount; ++step) {
        const bool model = fr::ChooseCaseModel(0.5, fr::AllCaseModelIds(), 1234, "scene", step).model != nullptr;
        const bool bouquet =
            fr::ChooseDeliveryCase(rifle, {0.5, 0.0}, 1234, "scene", step).kind == fr::DeliveryCase::Bouquet;
        agree += model == bouquet ? 1 : 0;
    }

    CHECK(std::abs(agree / static_cast<double>(kCount) - 0.5) < 0.05);
}
