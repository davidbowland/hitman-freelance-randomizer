#include "DialRows.h"

#include "DialInfo.h"

#include <Glacier/Enums.h>

#include <algorithm>
#include <map>

namespace fr {

namespace {

bool IsProfessional(const DialEntry& entry) {
    return entry.tiers && (*entry.tiers & kProfessional);
}

} // namespace

std::vector<DialSummary> SummarizeDials(std::span<const DialEntry> entries) {
    std::vector<DialSummary> out;
    std::map<int32_t, size_t> index;

    for (const DialEntry& entry : entries) {
        const auto [it, added] = index.emplace(entry.param, out.size());

        if (added) {
            out.push_back({entry.param,
                           entry.multiplier,
                           false,
                           FreelancerValue::Missing,
                           0,
                           0,
                           std::nullopt,
                           std::nullopt,
                           {},
                           {}});
        }

        out[it->second].entries.push_back(entry);
    }

    for (DialSummary& summary : out) {
        const DialEntry* only = nullptr;  // the only professional entry
        const DialEntry* match = nullptr; // the only professional entry feeding this parameter
        size_t matches = 0;
        const DialEntry* unknown = nullptr;
        const DialEntry* uncollected = nullptr; // the first uncollected entity
        bool sameStatus = true;

        for (const DialEntry& entry : summary.entries) {
            if (IsProfessional(entry)) {
                ++summary.professionalEntries;
                only = &entry;

                if (entry.feeds == summary.param) {
                    ++matches;
                    match = &entry;
                }
            }

            if (entry.uncollected) {
                ++summary.uncollectedEntries;

                if (!uncollected)
                    uncollected = &entry;
            }
            else if (!entry.tiers && !unknown) {
                unknown = &entry;
            }

            summary.multipliersDiffer |= entry.multiplier != summary.entries.front().multiplier;
            sameStatus &= entry.status == summary.entries.front().status;
        }

        const DialEntry* chosen = nullptr;

        if (summary.professionalEntries == 1)
            chosen = only;
        else if (summary.professionalEntries > 1 && matches == 1)
            chosen = match;

        const std::vector<double> repoValues = ProfessionalRepoValues(summary.param);
        const bool repoZero =
            !repoValues.empty() && std::all_of(repoValues.begin(), repoValues.end(), [](double v) { return v == 0.0; });

        if (chosen)
            summary.freelancer = FreelancerValue::Written;
        else if (summary.professionalEntries > 1)
            summary.freelancer = FreelancerValue::Ambiguous;
        else if (uncollected)
            summary.freelancer = FreelancerValue::Uncollected;
        else if (repoZero)
            summary.freelancer = FreelancerValue::Zero;
        else if (unknown)
            summary.freelancer = FreelancerValue::TierUnknown;
        else
            summary.freelancer = FreelancerValue::Missing;

        const DialEntry* shown = summary.freelancer == FreelancerValue::Written       ? chosen
                                 : summary.freelancer == FreelancerValue::Uncollected ? uncollected
                                 : summary.freelancer == FreelancerValue::TierUnknown ? unknown
                                                                                      : nullptr;

        if (shown) {
            summary.multiplier = shown->multiplier;
            summary.before = shown->base;
            summary.after = shown->written;
        }

        if (chosen)
            summary.status = chosen->status;
        else if (summary.freelancer == FreelancerValue::Uncollected && summary.uncollectedEntries == 1)
            summary.status = uncollected->status;
        else
            summary.status = sameStatus ? summary.entries.front().status : "mixed";
    }

    return out;
}

bool NoEffect(const DialSummary& summary) {
    return summary.freelancer == FreelancerValue::Zero || summary.freelancer == FreelancerValue::Missing;
}

std::string FreelancerValueText(const DialSummary& summary, bool withUnit) {
    const auto change = [&] {
        const DialInfo* info = FindDialInfo(summary.param);
        const DialUnit unit = info ? info->unit : DialUnit::Count;

        if (withUnit && info)
            return FormatDialChange(*summary.before, *summary.after, unit, info->unitBasis);

        return FormatDialValues(*summary.before, *summary.after, unit);
    };

    switch (summary.freelancer) {
        case FreelancerValue::Written: return change();
        case FreelancerValue::Ambiguous: return std::to_string(summary.professionalEntries) + " Professional copies";
        case FreelancerValue::Uncollected: {
            if (summary.uncollectedEntries <= 1)
                return change() + " (level copy, may have no effect)";

            const DialInfo* info = FindDialInfo(summary.param);
            const DialUnit unit = info ? info->unit : DialUnit::Count;
            std::string values;

            for (const DialEntry& entry : summary.entries) {
                if (entry.uncollected)
                    values += (values.empty() ? "" : ", ") + FormatDialValues(entry.base, entry.written, unit);
            }

            // The unit as FormatDialChange adds it: its text after the bare values.
            std::string suffix;

            if (withUnit && info) {
                const std::string full = FormatDialChange(*summary.before, *summary.after, unit, info->unitBasis);
                suffix = full.substr(FormatDialValues(*summary.before, *summary.after, unit).size());
            }

            return values + suffix + " (" + std::to_string(summary.uncollectedEntries) +
                   " level copies, may have no effect)";
        }
        case FreelancerValue::Zero: return "Professional value is 0 (unchanged)";
        case FreelancerValue::TierUnknown: return change() + " (difficulty unknown)";
        case FreelancerValue::Missing: break;
    }

    return "no professional entry";
}

} // namespace fr
