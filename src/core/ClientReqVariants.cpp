#include "ClientReqVariants.h"

#include <algorithm>
#include <array>
#include <set>
#include <utility>

namespace fr {

namespace {

// Variants without cameras or a surveillance recorder. Both rule out 33
// Destroy Cameras and 34 Destroy Surveillance Recorder:
// - the_mutiny (Ambrose Island): its bricks delete every camera and recorder.
// - the_entertainer (Marrakesh at night): the map's only 3 cameras and its
//   recorder are in the consulate brick, which the night level does not load,
//   and the variant drops the alerted brick.
// 35 Do not Get Caught on Camera needs nothing: with no camera it passes.
const std::array<VariantReqGap, 2>& Gaps() {
    static const std::array<VariantReqGap, 2> s_Gaps {{
        {"the_mutiny", {33, 34}, "no cameras/recorder"},
        {"the_entertainer", {33, 34}, "no cameras/recorder"},
    }};
    return s_Gaps;
}

constexpr std::string_view kMildPrefix = "Mild";

// The location's codename of a site key ("MildMancala" -> "Mancala").
std::string_view SiteCode(std::string_view key) {
    return key.starts_with(kMildPrefix) ? key.substr(kMildPrefix.size()) : key;
}

bool OffersGap(const VariantMap& map) {
    return std::any_of(map.options.begin(), map.options.end(),
                       [](const VariantOption* option) { return FindVariantReqGap(option->name) != nullptr; });
}

// The map can roll an option of the table: one with a chance above 0 once
// the unavailable full variants count as 0.
bool CanRollGap(const VariantMap& map, const VariantChances& chances, const FullVariantAvailable& available) {
    const VariantChances rolled = AvailableVariantChances(map, chances, available);
    return std::any_of(map.options.begin(), map.options.end(), [&](const VariantOption* option) {
        return FindVariantReqGap(option->name) && ChanceOf(rolled, *option) > 0;
    });
}

} // namespace

std::span<const VariantReqGap> VariantReqGaps() {
    return Gaps();
}

const VariantReqGap* FindVariantReqGap(std::string_view name) {
    for (const VariantReqGap& gap : Gaps()) {
        if (gap.option == name)
            return &gap;
    }
    return nullptr;
}

ClientReqVariantPrediction PredictClientReqVariants(std::span<const ClientReqSite> sites,
                                                    const ClientReqVariantContext& context) {
    ClientReqVariantPrediction out;
    if (!context.variantsOn)
        return out;

    const FullVariantAvailable available =
        context.available ? context.available : FullVariantAvailable([](const FullVariant&) { return true; });

    for (const ClientReqSite& site : sites) {
        const VariantMap* map = FindMildVariantMap(SiteCode(site.key));
        if (!map || !OffersGap(*map))
            continue;

        // With an unknown seed only variant_force decides: its pick does not depend on the roll.
        const VariantPlan plan = PlanAvailableVariant(*map, context.seed.value_or(0), map->scene, context.chances, {},
                                                      context.force, available);
        const bool decided = context.seed || plan.forced;

        if (!plan.forced && !context.settled && CanRollGap(*map, context.chances, available))
            out.unsettled.push_back(site.key);

        if (!decided || !plan.option)
            continue;

        if (const VariantReqGap* gap = FindVariantReqGap(plan.option->name))
            out.exclusions.push_back({site.key, site.destination, map, plan.option, plan.forced, gap});
    }

    return out;
}

std::vector<ClientReqDef> WithVariantExclusions(std::span<const ClientReqDef> defs,
                                                std::span<const ClientReqVariantExclusion> exclusions) {
    std::vector<ClientReqDef> out(defs.begin(), defs.end());

    for (const ClientReqVariantExclusion& exclusion : exclusions) {
        if (!exclusion.gap)
            continue;
        for (ClientReqDef& def : out) {
            const std::vector<int32_t>& ids = exclusion.gap->ids;
            std::vector<int32_t>& blacklist = def.destinationBlacklist;
            if (std::find(ids.begin(), ids.end(), def.id) != ids.end() &&
                std::find(blacklist.begin(), blacklist.end(), exclusion.destination) == blacklist.end())
                blacklist.push_back(exclusion.destination);
        }
    }

    return out;
}

std::string DescribeVariantExclusion(const ClientReqVariantExclusion& exclusion) {
    std::string place(DestinationName(exclusion.destination));
    if (place.empty())
        place = exclusion.map ? std::string(exclusion.map->name) : exclusion.key;

    std::string ids;
    if (exclusion.gap) {
        for (const int32_t id : exclusion.gap->ids)
            ids += (ids.empty() ? "" : ", ") + std::to_string(id);
    }

    return place + (exclusion.forced ? " forced " : " predicted ") +
           std::string(exclusion.option ? exclusion.option->name : "none") + ": " + ids + " excluded (" +
           std::string(exclusion.gap ? exclusion.gap->why : "") + ")";
}

} // namespace fr
