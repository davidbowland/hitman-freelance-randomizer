#include "doctest.h"

#include "ClientReqVariants.h"
#include "ClientReqs.h"
#include "FullVariant.h"
#include "Variants.h"

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

// IEvergreenTerritoryDefinition.EDestination (fr::DestinationName).
constexpr int32_t kAmbrose = 0;
constexpr int32_t kMarrakesh = 11;
constexpr int32_t kSapienza = 18;

// The contract's scene, as Variants::LoadScene rolls it.
constexpr const char* kMarrakeshMild = "assembly:/_pro/scenes/missions/Marrakesh/scene_spider_mild_mancala.entity";

// Every client requirement, no blacklists.
std::vector<fr::ClientReqDef> AllDefs() {
    std::vector<fr::ClientReqDef> defs;
    for (const int32_t id : fr::ClientReqIds())
        defs.push_back({id, {}});
    return defs;
}

fr::ClientReqSite Site(std::string key, int32_t destination, std::vector<int32_t> picks = {38, 43, 4}) {
    return {std::move(key), destination, std::move(picks)};
}

// Marrakesh, Ambrose Island and Sapienza (whose variants all have cameras).
std::vector<fr::ClientReqSite> Sites() {
    return {Site("MildMancala", kMarrakesh), Site("MildPoker", kAmbrose), Site("MildBingo", kSapienza)};
}

fr::ClientReqVariantContext Context(std::optional<int32_t> seed, bool settled = true) {
    fr::ClientReqVariantContext context;
    context.seed = seed;
    context.settled = settled;
    context.available = [](const fr::FullVariant&) { return true; };
    return context;
}

bool HasAny(const std::vector<int32_t>& picks, std::initializer_list<int32_t> ids) {
    return std::any_of(ids.begin(), ids.end(),
                       [&](int32_t id) { return std::find(picks.begin(), picks.end(), id) != picks.end(); });
}

const fr::ClientReqVariantExclusion* ExclusionOf(const fr::ClientReqVariantPrediction& prediction,
                                                 std::string_view key) {
    for (const fr::ClientReqVariantExclusion& exclusion : prediction.exclusions) {
        if (exclusion.key == key)
            return &exclusion;
    }
    return nullptr;
}

} // namespace

TEST_CASE("client req variants: the table") {
    const auto gaps = fr::VariantReqGaps();
    REQUIRE(gaps.size() == 2);
    std::set<std::string_view> names;
    for (const fr::VariantReqGap& gap : gaps) {
        names.insert(gap.option);
        CAPTURE(gap.option);
        // A real option, offered on a mild map.
        CHECK(fr::FindVariantOption(gap.option) != nullptr);
        CHECK(gap.ids == std::vector<int32_t> {33, 34});
        CHECK(gap.why == "no cameras/recorder");
        CHECK(fr::FindVariantReqGap(gap.option) == &gap);
    }
    CHECK(names == std::set<std::string_view> {"the_entertainer", "the_mutiny"});
    CHECK(fr::ClientReqName(33) == "Destroy Cameras");
    CHECK(fr::ClientReqName(34) == "Destroy Surveillance Recorder");
    // 35 Do not Get Caught on Camera passes with no camera: never ruled out.
    for (const fr::VariantReqGap& gap : gaps)
        CHECK(std::find(gap.ids.begin(), gap.ids.end(), 35) == gap.ids.end());
    CHECK(fr::FindVariantReqGap("the_fixer") == nullptr);
    CHECK(fr::FindVariantReqGap("") == nullptr);
}

TEST_CASE("client req variants: mild maps by location") {
    const fr::VariantMap* marrakesh = fr::FindMildVariantMap("Mancala");
    REQUIRE(marrakesh != nullptr);
    CHECK(marrakesh->name == "Marrakesh mild");
    CHECK(marrakesh == fr::FindVariantMap(kMarrakeshMild));
    CHECK(fr::FindMildVariantMap("mancala") == marrakesh);
    CHECK(std::find(marrakesh->options.begin(), marrakesh->options.end(), &fr::kTheEntertainer) !=
          marrakesh->options.end());
    const fr::VariantMap* ambrose = fr::FindMildVariantMap("Poker");
    REQUIRE(ambrose != nullptr);
    CHECK(ambrose->name == "Ambrose Island mild");
    CHECK(std::find(ambrose->options.begin(), ambrose->options.end(), &fr::kTheMutiny) != ambrose->options.end());
    CHECK(fr::FindMildVariantMap("Bingo")->name == "Sapienza mild");
    CHECK(fr::FindMildVariantMap("Blackjack") == nullptr); // Hawke's Bay: no variants
    CHECK(fr::FindMildVariantMap("") == nullptr);
    // Both are full variants: their availability counts.
    CHECK(fr::FullVariantOf("the_entertainer", "Marrakesh mild") != nullptr);
    CHECK(fr::FullVariantOf("the_mutiny", "Ambrose Island mild") != nullptr);
}

TEST_CASE("client req variants: the prediction is the plan LoadScene makes") {
    const fr::VariantMap& map = *fr::FindVariantMap(kMarrakeshMild);
    const auto sites = Sites();
    bool sawEntertainer = false;
    bool sawOther = false;

    for (int32_t seed = 1; seed <= 400; ++seed) {
        CAPTURE(seed);
        const fr::VariantPlan plan = fr::PlanVariant(map, seed, kMarrakeshMild, fr::DefaultVariantChances(), {});
        const fr::ClientReqVariantPrediction prediction = fr::PredictClientReqVariants(sites, Context(seed));
        CHECK(prediction.unsettled.empty());
        CHECK(ExclusionOf(prediction, "MildBingo") == nullptr);

        const fr::ClientReqVariantExclusion* marrakesh = ExclusionOf(prediction, "MildMancala");
        if (plan.option == &fr::kTheEntertainer) {
            sawEntertainer = true;
            REQUIRE(marrakesh != nullptr);
            CHECK(marrakesh->destination == kMarrakesh);
            CHECK(marrakesh->option == &fr::kTheEntertainer);
            CHECK_FALSE(marrakesh->forced);
            CHECK(fr::DescribeVariantExclusion(*marrakesh) ==
                  "Marrakesh predicted the_entertainer: 33, 34 excluded (no cameras/recorder)");
        }
        else {
            sawOther = true;
            CHECK(marrakesh == nullptr);
        }
    }

    CHECK(sawEntertainer);
    CHECK(sawOther);
}

TEST_CASE("client req variants: a predicted variant blacklists its requirements for the campaign") {
    fr::ClientReqVariantContext context = Context(1234);
    context.force = "the_entertainer";
    const std::vector<fr::ClientReqSite> sites {Site("MildMancala", kMarrakesh), Site("MildBingo", kSapienza)};
    const fr::ClientReqVariantPrediction prediction = fr::PredictClientReqVariants(sites, context);
    REQUIRE(prediction.exclusions.size() == 1);
    CHECK(prediction.exclusions[0].key == "MildMancala");
    CHECK(prediction.exclusions[0].forced);
    CHECK(fr::DescribeVariantExclusion(prediction.exclusions[0]) ==
          "Marrakesh forced the_entertainer: 33, 34 excluded (no cameras/recorder)");

    const std::vector<fr::ClientReqDef> defs = fr::WithVariantExclusions(AllDefs(), prediction.exclusions);
    fr::ClientReqOptions options;
    options.mode = fr::ClientReqMode::Mission;
    bool sapienzaGotOne = false;

    for (int32_t seed = 1; seed <= 300; ++seed) {
        const auto plans = fr::PlanClientReqCampaign(seed, defs, sites, options).plans;
        REQUIRE(plans.size() == 2);
        CHECK_FALSE(plans[0].fallback);
        CHECK_FALSE(HasAny(plans[0].picks, {33, 34}));
        sapienzaGotOne |= HasAny(plans[1].picks, {33, 34});
    }

    // Only Marrakesh loses them.
    CHECK(sapienzaGotOne);
}

TEST_CASE("client req variants: a variant with cameras leaves the requirements alone") {
    fr::ClientReqVariantContext context = Context(1234);
    context.force = "the_fixer"; // Marrakesh, cameras and all (Ambrose Island rolls its own: not checked here)
    CHECK(ExclusionOf(fr::PredictClientReqVariants(Sites(), context), "MildMancala") == nullptr);

    context.force = "none";
    CHECK(fr::PredictClientReqVariants(Sites(), context).exclusions.empty());

    // Map variants off: nothing rolls.
    fr::ClientReqVariantContext off = Context(1234);
    off.force = "the_entertainer";
    off.variantsOn = false;
    const auto none = fr::PredictClientReqVariants(Sites(), off);
    CHECK(none.exclusions.empty());
    CHECK(none.unsettled.empty());

    // No exclusion: the definitions are unchanged.
    const auto defs = AllDefs();
    const auto same = fr::WithVariantExclusions(defs, {});
    REQUIRE(same.size() == defs.size());
    for (size_t i = 0; i < defs.size(); ++i)
        CHECK(same[i].destinationBlacklist.empty());
}

TEST_CASE("client req variants: unavailable full variants never roll") {
    fr::ClientReqVariantContext context = Context(std::nullopt);
    context.available = [](const fr::FullVariant&) { return false; };

    for (int32_t seed = 1; seed <= 200; ++seed) {
        context.seed = seed;
        context.force.clear();
        CHECK(fr::PredictClientReqVariants(Sites(), context).exclusions.empty());
        // Forcing one that is unavailable falls back to the chances, as LoadScene does.
        context.force = "the_mutiny";
        CHECK(fr::PredictClientReqVariants(Sites(), context).exclusions.empty());
    }

    bool unavailable = false;
    const fr::VariantMap& map = *fr::FindMildVariantMap("Poker");
    const fr::VariantPlan plan = fr::PlanAvailableVariant(map, 7, map.scene, fr::DefaultVariantChances(), {},
                                                          "the_mutiny", context.available, &unavailable);
    CHECK(unavailable);
    CHECK_FALSE(plan.forced);
    CHECK(plan.option == nullptr); // its only option, at chance 0
}

TEST_CASE("client req variants: a seed that is not settled is checked again") {
    // Unknown seed: only variant_force decides.
    const auto unknown = fr::PredictClientReqVariants(Sites(), Context(std::nullopt, false));
    CHECK(unknown.exclusions.empty());
    CHECK(unknown.unsettled == std::vector<std::string> {"MildMancala", "MildPoker"});

    fr::ClientReqVariantContext forced = Context(std::nullopt, false);
    forced.force = "the_mutiny";
    const auto byForce = fr::PredictClientReqVariants(Sites(), forced);
    REQUIRE(byForce.exclusions.size() == 1);
    CHECK(byForce.exclusions[0].key == "MildPoker");
    CHECK(byForce.unsettled == std::vector<std::string> {"MildMancala"}); // the force is not offered there

    // A provisional seed still predicts, and is checked again.
    fr::ClientReqVariantContext provisional = Context(1234, false);
    provisional.force = "the_entertainer";
    const auto both = fr::PredictClientReqVariants(Sites(), provisional);
    CHECK(ExclusionOf(both, "MildMancala") != nullptr);
    CHECK(both.unsettled == std::vector<std::string> {"MildPoker"});

    // A map whose table options are all at 0 can't roll one: nothing to wait for.
    fr::ClientReqVariantContext zero = Context(std::nullopt, false);
    fr::SetChance(zero.chances, fr::kTheEntertainer, 0);
    fr::SetChance(zero.chances, fr::kTheMutiny, 0);
    CHECK(fr::PredictClientReqVariants(Sites(), zero).unsettled.empty());
}

TEST_CASE("client req variants: the repair catches a campaign picked before") {
    // Picked without the prediction: Marrakesh holds 33 Destroy Cameras.
    const std::vector<fr::ClientReqSite> sites {Site("MildMancala", kMarrakesh, {33, 5, 6}),
                                                Site("MildBingo", kSapienza, {34, 7, 8})};
    const auto plain = AllDefs();
    CHECK(fr::ClientReqSitesToRepair(sites, {}, plain).empty());
    CHECK(fr::ClientReqSitesToRepair(sites, {}).empty());

    fr::ClientReqVariantContext context = Context(1234);
    context.force = "the_entertainer";
    const auto prediction = fr::PredictClientReqVariants(sites, context);
    const auto defs = fr::WithVariantExclusions(plain, prediction.exclusions);
    const std::vector<size_t> toRepair = fr::ClientReqSitesToRepair(sites, {}, defs);
    REQUIRE(toRepair == std::vector<size_t> {0});

    // The repair's plan for it leaves both out, and then nothing is left to repair.
    const std::vector<fr::ClientReqSite> repair {sites[0]};
    for (int32_t seed = 1; seed <= 100; ++seed) {
        const auto plan = fr::PlanClientReqTypeCampaign(seed, defs, repair, {}, std::string("Organ Trafficking"));
        REQUIRE(plan.plans.size() == 1);
        CHECK_FALSE(plan.plans[0].fallback);
        CHECK_FALSE(HasAny(plan.plans[0].picks, {33, 34}));
        const std::vector<fr::ClientReqSite> after {Site("MildMancala", kMarrakesh, plan.plans[0].picks)};
        CHECK(fr::ClientReqSitesToRepair(after, {}, defs).empty());
    }
}

TEST_CASE("client req variants: the blacklist is added once") {
    std::vector<fr::ClientReqDef> defs = AllDefs();
    defs.push_back({33, {kSapienza}}); // a duplicate definition with its own blacklist
    fr::ClientReqVariantContext context = Context(1234);
    context.force = "the_entertainer";
    const auto prediction = fr::PredictClientReqVariants(std::vector {Site("MildMancala", kMarrakesh)}, context);
    std::vector<fr::ClientReqVariantExclusion> twice = prediction.exclusions;
    twice.insert(twice.end(), prediction.exclusions.begin(), prediction.exclusions.end());

    for (const fr::ClientReqDef& def : fr::WithVariantExclusions(defs, twice)) {
        CAPTURE(def.id);
        const auto& list = def.destinationBlacklist;
        const auto count = std::count(list.begin(), list.end(), kMarrakesh);
        CHECK(count == (def.id == 33 || def.id == 34 ? 1 : 0));
        if (def.id == 33 && list.size() == 2)
            CHECK(list[0] == kSapienza);
    }
}
