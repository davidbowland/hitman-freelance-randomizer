#pragma once

// Client requirements a map variant makes impossible. The requirements are
// picked in the safehouse when a campaign is chosen; each mission rolls its map
// variant later, at its LoadScene (src/mod/Variants.cpp), but from the same
// inputs: the seed, the mild scene, the chance settings, variant_force and the
// full variants' availability. So the pick predicts each location's variant
// (PlanAvailableVariant) and, for one in the table below, blacklists the
// requirements it can't support at that location's destination, for this
// campaign only. The per-destination blacklist then picks others, and a repair
// (ClientReqSitesToRepair with the adjusted definitions) replaces them in a
// campaign picked before.

#include "ClientReqs.h"
#include "Variants.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// A map variant without cameras or a surveillance recorder, and the client
// requirements it rules out.
struct VariantReqGap {
    std::string_view option; // VariantOption::name
    std::vector<int32_t> ids;
    std::string_view why; // for the log
};

// The table: the_mutiny and the_entertainer, each ruling out 33 Destroy Cameras
// and 34 Destroy Surveillance Recorder.
std::span<const VariantReqGap> VariantReqGaps();

// The row of the option named name, or null.
const VariantReqGap* FindVariantReqGap(std::string_view name);

// What a mission's LoadScene will roll its variant with.
struct ClientReqVariantContext {
    bool variantsOn = true; // "Map variants" (variants)
    // The seed the campaign's next mission resolves at its LoadScene (no live
    // seed then: generated > persisted); empty: unknown.
    std::optional<int32_t> seed;
    // seed is the campaign's own mission seed, so every later mission rolls
    // with it too (not a generated seed the first live read replaces).
    bool settled = false;
    VariantChances chances = DefaultVariantChances();
    std::string force;              // variant_force (ParseVariantForce's result; empty: none)
    FullVariantAvailable available; // null: every full variant available
};

// A campaign location whose predicted variant rules out requirements.
struct ClientReqVariantExclusion {
    std::string key; // the site's ("MildMancala")
    int32_t destination = -1;
    const VariantMap* map = nullptr;
    const VariantOption* option = nullptr;
    bool forced = false; // variant_force picked it
    const VariantReqGap* gap = nullptr;
};

struct ClientReqVariantPrediction {
    std::vector<ClientReqVariantExclusion> exclusions;
    // Site keys whose map can roll an option of the table (its chance, after
    // availability, is above 0) while the seed is not settled (or unknown) and
    // variant_force does not decide: the prediction may change, so the
    // campaign is checked again at a later safehouse visit.
    std::vector<std::string> unsettled;
};

// Each site's variant as its mission's LoadScene will roll it (the site's
// mild map, FindMildVariantMap of its key without "Mild"; its scene as the
// contract names it), and an exclusion for each one in the table. Nothing
// with variants off. With an unknown seed only variant_force can decide.
ClientReqVariantPrediction PredictClientReqVariants(std::span<const ClientReqSite> sites,
                                                    const ClientReqVariantContext& context);

// defs with each exclusion's destination added to the destination blacklist
// of every definition of its ids (once). Ids without a definition are never
// picked anyway.
std::vector<ClientReqDef> WithVariantExclusions(std::span<const ClientReqDef> defs,
                                                std::span<const ClientReqVariantExclusion> exclusions);

// For the log: "Marrakesh predicted the_entertainer: 33, 34 excluded (no
// cameras/recorder)" (the destination's name, else the map's place; "forced"
// for a variant_force pick).
std::string DescribeVariantExclusion(const ClientReqVariantExclusion& exclusion);

} // namespace fr
