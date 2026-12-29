#include "MoverTable.h"

#include "Scene.h" // ToLower
#include "SceneAlias.h"
#include "Variants.h" // IsLightingOnlyVariant

#include <map>
#include <string>
#include <utility>

namespace fr {

namespace {

struct MoverRow {
    const char* scene; // lower case
    const char* repo;  // dashed GUID
    MoverTier tier;
    const char* variant {""}; // the map variant's option name; empty for the normal map
};

constexpr MoverRow kMoverRows[] = {
#include "MoverTable.inc"
};

constexpr TargetDecisionRow kTargetDecisions[] = {
#include "TargetDecisions.inc"
};

// Built once: the recorded rows, then the user's decisions. Malformed ids are
// skipped (the generator writes only parsed ones); an id listed twice in one
// table keeps its higher tier.
const MoverTables& Table() {
    static const MoverTables table = [] {
        MoverTables out;

        for (const MoverRow& row : kMoverRows) {
            if (const auto guid = ParseGuid(row.repo); guid && !guid->IsEmpty()) {
                auto [it, added] = out[{ToLower(row.scene), row.variant}].emplace(*guid, row.tier);

                if (!added && row.tier > it->second)
                    it->second = row.tier;
            }
        }

        ApplyTargetDecisions(out, kTargetDecisions);
        return out;
    }();
    return table;
}

} // namespace

std::span<const TargetDecisionRow> TargetDecisions() {
    return kTargetDecisions;
}

void ApplyTargetDecisions(MoverTables& tables, std::span<const TargetDecisionRow> rows) {
    for (const TargetDecisionRow& row : rows) {
        const auto guid = ParseGuid(row.repo);

        if (row.decision != TargetDecision::Prefer || !guid || guid->IsEmpty())
            continue;

        const std::string scene = ToLower(row.scene);

        for (auto& [key, movers] : tables) {
            if (key.first == scene && row.versions.Include(key.second))
                movers[*guid] = MoverTier::GoodWalker;
        }
    }
}

const char* TargetPoolTierTag(std::optional<MoverTier> tier) {
    if (!tier)
        return "stands";

    switch (*tier) {
        case MoverTier::Stopper: return "table stopper: stands";
        case MoverTier::Walker: return "table walker";
        case MoverTier::GoodWalker: return "table good walker";
    }
    return "stands";
}

std::optional<std::map<Guid, MoverTier>> SceneMovers(std::string_view scene, std::string_view variant) {
    const auto& table = Table();
    const auto it = table.find({ToLower(scene), std::string(variant)});

    if (it == table.end())
        return std::nullopt;

    return it->second;
}

std::optional<std::set<Guid>> KnownMovers(std::string_view scene, MoverTier minTier, std::string_view variant) {
    const auto movers = SceneMovers(scene, variant);

    if (!movers)
        return std::nullopt;

    std::set<Guid> out;

    for (const auto& [repo, tier] : *movers) {
        if (tier >= minTier)
            out.insert(repo);
    }

    return out;
}

TargetPoolWalkerSets TargetPoolWalkers(const std::map<Guid, MoverTier>& movers) {
    TargetPoolWalkerSets out;

    for (const auto& [repo, tier] : movers) {
        if (tier == MoverTier::Stopper)
            continue;

        out.all.insert(repo);

        if (tier == MoverTier::GoodWalker)
            out.good.insert(repo);
    }

    return out;
}

MoverTableChoice ChooseMoverTable(std::string_view scene, std::span<const std::string_view> loadedVariants) {
    MoverTableChoice out;

    if (loadedVariants.empty())
        return out;

    out.loaded = loadedVariants.front();
    bool crowdChanged = false;

    for (const std::string_view variant : loadedVariants) {
        // A lighting-only variant has the normal map's crowd (and no rows of its own).
        if (variant.empty() || IsLightingOnlyVariant(variant))
            continue;

        if (!crowdChanged)
            out.loaded = variant;

        crowdChanged = true;

        if (Table().contains({ToLower(scene), std::string(variant)})) {
            out.variant = variant;
            return out;
        }
    }

    out.fallback = crowdChanged;
    out.lightingOnly = !crowdChanged;
    return out;
}

std::string MoverTableScene(const SceneAlias* p_Alias, std::string_view p_Scene, bool p_LoadedHasRows) {
    if (IsAliasedScene(p_Alias, p_Scene) && p_Alias->sharesCrowd && !p_LoadedHasRows && !p_Alias->logical.empty())
        return p_Alias->logical;

    return std::string(p_Scene);
}

} // namespace fr
