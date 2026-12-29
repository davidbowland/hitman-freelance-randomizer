#include "RepoEntries.h"

#include <Glacier/Enums.h>

#include <string_view>
#include <utility>

namespace fr {

namespace {

struct TierEntry {
    std::string_view guid;
    uint8_t tiers;
    int32_t param;
    int32_t feeds; // EDP_Invalid when in no collection
    double value;
};

constexpr int32_t P(EDifficultyParameter param) {
    return static_cast<int32_t>(param);
}

using enum EDifficultyParameter;

// Every pro.repo entry whose Parameter names a difficulty parameter, with the
// difficulty collections it is in ("Easy" eDL_EASY, "Default" eDL_NORMAL,
// "Hard" eDL_HARD), the parameter of the collection entity built from it, and
// its Value, as measured in game. Fixed game data; it changes only
// if an update rebuilds pro.repo.
constexpr TierEntry kTiers[] = {
#include "RepoTiers.inc"
};

const TierEntry* Find(const Guid& guid) {
    const std::string text = FormatGuid(guid);

    for (const auto& entry : kTiers) {
        if (entry.guid == text)
            return &entry;
    }

    return nullptr;
}

} // namespace

std::optional<RepoEntryInfo> FindRepoEntry(const Guid& guid) {
    const TierEntry* entry = Find(guid);

    if (!entry)
        return std::nullopt;

    const bool inCollection = entry->feeds != P(EDP_Invalid);
    return RepoEntryInfo {entry->tiers, entry->param, inCollection ? std::optional(entry->feeds) : std::nullopt,
                          entry->value};
}

std::vector<double> ProfessionalRepoValues(int32_t param) {
    std::vector<double> values;

    for (const auto& entry : kTiers) {
        if (entry.param == param && (entry.tiers & kProfessional))
            values.push_back(entry.value);
    }

    return values;
}

std::string RepoTierLabel(uint8_t tiers) {
    constexpr std::pair<uint8_t, const char*> kNames[] = {
        {kCasual, "casual"}, {kProfessional, "professional"}, {kMaster, "master"}};
    std::string label;

    for (const auto& [bit, name] : kNames) {
        if (tiers & bit)
            label += (label.empty() ? "" : "+") + std::string(name);
    }

    return label.empty() ? "other" : label;
}

} // namespace fr
