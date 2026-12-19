#include "doctest.h"

#include "CaseModels.h"
#include "Guid.h"

#include <optional>
#include <set>
#include <string>

TEST_CASE("case models: one cycle shows every model once, then starts over") {
    const uint32_t count = static_cast<uint32_t>(fr::CaseModels().size());
    std::set<std::string> shown;
    std::set<uint64_t> runtimes;

    for (uint32_t step = 0; step < count; ++step) {
        shown.insert(std::string(fr::CaseModelInCycle(0, step).id));
        runtimes.insert(fr::CaseModelInCycle(0, step).runtime);
    }

    CHECK(shown.size() == count);
    CHECK(runtimes.size() == count);
    CHECK(&fr::CaseModelInCycle(0, count) == &fr::CaseModelInCycle(0, 0));
    CHECK(&fr::CaseModelInCycle(0, count + 3) == &fr::CaseModelInCycle(0, 3));
    CHECK(&fr::CaseModelInCycle(0, UINT32_MAX) == &fr::CaseModelInCycle(0, UINT32_MAX % count));
}

TEST_CASE("case models: each id is a GUID the spawned item's FormatGuid finds again") {
    for (const fr::DeliveryCaseInfo& model : fr::CaseModels()) {
        const std::optional<fr::Guid> id = fr::ParseGuid(model.id);
        REQUIRE(id);
        CHECK(fr::FindCaseModel(fr::FormatGuid(*id)) == &model);
    }

    // The game's own briefcase and the small containers are not among them.
    CHECK(fr::FindCaseModel(fr::kIcaBriefcaseId) == nullptr);
    CHECK(fr::FindCaseModel(fr::DeliveryCaseOf(fr::DeliveryCase::Bouquet).id) == nullptr);
}

TEST_CASE("case models: a cycle from a chosen start shows that model first and wraps past the last") {
    const std::span<const fr::DeliveryCaseInfo> models = fr::CaseModels();
    const uint32_t count = static_cast<uint32_t>(models.size());
    const uint32_t start = count - 2;

    CHECK(&fr::CaseModelInCycle(start, 0) == &models[count - 2]);
    CHECK(&fr::CaseModelInCycle(start, 1) == &models[count - 1]);
    CHECK(&fr::CaseModelInCycle(start, 2) == &models[0]);
    CHECK(&fr::CaseModelInCycle(start, 3) == &models[1]);
    CHECK(&fr::CaseModelInCycle(start, count) == &models[count - 2]);
    CHECK(&fr::CaseModelInCycle(start, UINT32_MAX) == &models[(start + UINT32_MAX % count) % count]);
    // A start past the end wraps too.
    CHECK(&fr::CaseModelInCycle(count + 1, 0) == &models[1]);

    std::set<const fr::DeliveryCaseInfo*> shown;

    for (uint32_t step = 0; step < count; ++step)
        shown.insert(&fr::CaseModelInCycle(start, step));

    CHECK(shown.size() == count);
}

TEST_CASE("case models: the start setting takes a 1-based number, a name or a piece of one name") {
    const std::span<const fr::DeliveryCaseInfo> models = fr::CaseModels();
    const uint32_t count = static_cast<uint32_t>(models.size());

    CHECK(fr::ParseCaseModelStart("") == std::optional<uint32_t>(0));
    CHECK(fr::ParseCaseModelStart("   ") == std::optional<uint32_t>(0));
    CHECK(fr::ParseCaseModelStart("1") == std::optional<uint32_t>(0));
    CHECK(fr::ParseCaseModelStart("2") == std::optional<uint32_t>(1));
    CHECK(fr::ParseCaseModelStart(" 2 ") == std::optional<uint32_t>(1));
    CHECK(fr::ParseCaseModelStart(std::to_string(count)) == std::optional<uint32_t>(count - 1));

    const std::optional<uint32_t> birth = fr::ParseCaseModelStart("ICA Briefcase Birth");
    REQUIRE(birth);
    CHECK(models[*birth].name == "ICA Briefcase Birth");
    CHECK(fr::ParseCaseModelStart("birth") == birth);
    CHECK(fr::ParseCaseModelStart("BIRTH") == birth);
    CHECK(fr::ParseCaseModelStart("ica briefcase birth") == birth);

    // Every model by its own name, whatever the case.
    for (uint32_t i = 0; i < count; ++i)
        CHECK(fr::ParseCaseModelStart(models[i].name) == std::optional<uint32_t>(i));

    CHECK_FALSE(fr::ParseCaseModelStart("nonsense"));
    CHECK_FALSE(fr::ParseCaseModelStart("0"));
    CHECK_FALSE(fr::ParseCaseModelStart(std::to_string(count + 1)));
    CHECK_FALSE(fr::ParseCaseModelStart("999"));
    CHECK_FALSE(fr::ParseCaseModelStart("99999999999999999999"));
    CHECK_FALSE(fr::ParseCaseModelStart("-1"));
    // A piece of several names picks none.
    CHECK_FALSE(fr::ParseCaseModelStart("briefcase"));
    CHECK_FALSE(fr::ParseCaseModelStart("ica"));
}

TEST_CASE("case models: the uncertain ones come after every other, Gold first") {
    const std::span<const fr::DeliveryCaseInfo> models = fr::CaseModels();
    bool seenUncertain = false;
    size_t likely = 0;

    for (const fr::DeliveryCaseInfo& model : models) {
        if (fr::CaseModelUncertain(model)) {
            seenUncertain = true;
        } else {
            CHECK_MESSAGE(!seenUncertain, model.name, " comes after an uncertain model");
            ++likely;
        }
    }

    CHECK(likely > 0);
    CHECK(likely < models.size());

    const std::optional<uint32_t> gold = fr::ParseCaseModelStart("gold");
    REQUIRE(gold);
    CHECK(*gold == 0);
    CHECK_FALSE(fr::CaseModelUncertain(models[*gold]));

    for (const char* name : {"birth", "death", "life", "(S3) Chinese", "(S3) Hunting", "Jager7", "Sieger 300",
                             "GREENTINI", "SUMMER"}) {
        const std::optional<uint32_t> at = fr::ParseCaseModelStart(name);
        REQUIRE_MESSAGE(at, name);
        CHECK_MESSAGE(fr::CaseModelUncertain(models[*at]), name);
        CHECK_MESSAGE(*at >= likely, name);
    }

    // A model that is not one of the table's is not uncertain.
    CHECK_FALSE(fr::CaseModelUncertain(fr::DeliveryCaseOf(fr::DeliveryCase::Bouquet)));
}
