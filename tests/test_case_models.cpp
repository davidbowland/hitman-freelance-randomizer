#include "doctest.h"

#include "CaseModels.h"
#include "Guid.h"

#include <set>
#include <string>

TEST_CASE("case models: one cycle shows every model once, then starts over") {
    const uint32_t count = static_cast<uint32_t>(fr::CaseModels().size());
    std::set<std::string> shown;
    std::set<uint64_t> runtimes;

    for (uint32_t step = 0; step < count; ++step) {
        shown.insert(std::string(fr::CaseModelAt(step).id));
        runtimes.insert(fr::CaseModelAt(step).runtime);
    }

    CHECK(shown.size() == count);
    CHECK(runtimes.size() == count);
    CHECK(&fr::CaseModelAt(count) == &fr::CaseModelAt(0));
    CHECK(&fr::CaseModelAt(count + 3) == &fr::CaseModelAt(3));
    CHECK(&fr::CaseModelAt(UINT32_MAX) == &fr::CaseModelAt(UINT32_MAX % count));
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
