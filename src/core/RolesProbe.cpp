#include "RolesProbe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <set>
#include <utility>

namespace fr {

namespace {

constexpr size_t kMaxBehaviorsListed = 8;

// A JSON string starting at the opening quote at pos: its contents (escapes
// kept as written) and the index after its closing quote; empty when unterminated.
std::optional<std::pair<std::string_view, size_t>> ReadString(std::string_view text, size_t pos) {
    for (size_t i = pos + 1; i < text.size(); ++i) {
        if (text[i] == '\\') {
            ++i;
            continue;
        }

        if (text[i] == '"')
            return std::pair {text.substr(pos + 1, i - pos - 1), i + 1};
    }

    return std::nullopt;
}

size_t SkipSpace(std::string_view text, size_t pos) {
    while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\r' || text[pos] == '\n'))
        ++pos;

    return pos;
}

} // namespace

bool IsMovementBehavior(int32_t type) {
    return (type >= 35 && type <= 52) || type == 58 || type == 59;
}

std::string BehaviorsText(const std::map<int32_t, size_t>& counts) {
    if (counts.empty())
        return "none";

    std::vector<std::pair<int32_t, size_t>> sorted(counts.begin(), counts.end());
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second > b.second; });

    std::string text;

    for (size_t i = 0; i < sorted.size() && i < kMaxBehaviorsListed; ++i) {
        if (!text.empty())
            text += ", ";

        text += BehaviorName(sorted[i].first) + " x" + std::to_string(sorted[i].second);
    }

    if (sorted.size() > kMaxBehaviorsListed)
        text += ", +" + std::to_string(sorted.size() - kMaxBehaviorsListed) + " more";

    return text;
}

std::optional<double> TrackSummary::MovingShare() const {
    if (behaviorSamples == 0)
        return std::nullopt;

    return static_cast<double>(movingSamples) / static_cast<double>(behaviorSamples);
}

TrackSummary SummarizeTrack(std::span<const PositionSample> samples) {
    TrackSummary summary;
    summary.samples = samples.size();

    if (samples.empty())
        return summary;

    const PositionSample& first = samples.front();
    double minX = first.x;
    double maxX = first.x;
    double minY = first.y;
    double maxY = first.y;
    std::set<std::pair<int64_t, int64_t>> cells;
    const size_t lateStart = samples.size() * 2 / 3;

    for (size_t i = 0; i < samples.size(); ++i) {
        const PositionSample& s = samples[i];

        if (i > 0) {
            const PositionSample& p = samples[i - 1];
            const double step = std::hypot(double(s.x) - p.x, double(s.y) - p.y, double(s.z) - p.z);
            summary.traveled += step;

            if (i - 1 >= lateStart)
                summary.lateTraveled += step;
        }

        summary.maxDisplacement = std::max(
            summary.maxDisplacement, std::hypot(double(s.x) - first.x, double(s.y) - first.y, double(s.z) - first.z));
        minX = std::min<double>(minX, s.x);
        maxX = std::max<double>(maxX, s.x);
        minY = std::min<double>(minY, s.y);
        maxY = std::max<double>(maxY, s.y);
        cells.emplace(static_cast<int64_t>(std::floor(s.x / kMoverCellSize)),
                      static_cast<int64_t>(std::floor(s.y / kMoverCellSize)));

        if (s.behavior) {
            ++summary.behaviorSamples;
            summary.movingSamples += IsMovementBehavior(*s.behavior) ? 1 : 0;
            ++summary.behaviors[*s.behavior];
        }
    }

    summary.diagonal = std::hypot(maxX - minX, maxY - minY);
    summary.cells = cells.size();
    return summary;
}

std::string CensusWhen(CensusKind kind, double playSeconds) {
    char text[48];

    switch (kind) {
        case CensusKind::Partial: std::snprintf(text, sizeof(text), "partial at %.0f s", playSeconds); break;
        case CensusKind::Complete: return "complete";
        case CensusKind::WholeSoFar:
            std::snprintf(text, sizeof(text), "whole mission, %.0f s so far", playSeconds);
            break;
        case CensusKind::WholeFinal: std::snprintf(text, sizeof(text), "whole mission, %.0f s", playSeconds); break;
        default: return "unknown";
    }

    return text;
}

void MotionTally::Add(const PositionSample& s) {
    if (m_Samples == 0) {
        m_First = s;
        m_MinX = m_MaxX = s.x;
        m_MinY = m_MaxY = s.y;
    }
    else {
        // The same sums, in the same order, as SummarizeTrack.
        const PositionSample& p = m_Last;
        const double step = std::hypot(double(s.x) - p.x, double(s.y) - p.y, double(s.z) - p.z);
        m_Traveled += step;
        m_LateSteps.push_back(step); // step m_Samples - 1
    }

    m_Last = s;
    ++m_Samples;

    // Steps before the last third's start are never late again: the start only moves forward.
    const size_t lateStart = m_Samples * 2 / 3;

    while (m_LateFirst < lateStart && !m_LateSteps.empty()) {
        m_LateSteps.pop_front();
        ++m_LateFirst;
    }

    m_MaxDisplacement = std::max(m_MaxDisplacement,
                                 std::hypot(double(s.x) - m_First.x, double(s.y) - m_First.y, double(s.z) - m_First.z));
    m_MinX = std::min<double>(m_MinX, s.x);
    m_MaxX = std::max<double>(m_MaxX, s.x);
    m_MinY = std::min<double>(m_MinY, s.y);
    m_MaxY = std::max<double>(m_MaxY, s.y);

    if (m_Cells.size() < kMaxCellsCounted)
        m_Cells.emplace(static_cast<int64_t>(std::floor(s.x / kMoverCellSize)),
                        static_cast<int64_t>(std::floor(s.y / kMoverCellSize)));

    if (s.behavior) {
        ++m_BehaviorSamples;
        m_MovingSamples += IsMovementBehavior(*s.behavior) ? 1 : 0;
        ++m_Behaviors[*s.behavior];
    }
}

TrackSummary MotionTally::Summary() const {
    TrackSummary summary;
    summary.samples = m_Samples;

    if (m_Samples == 0)
        return summary;

    summary.traveled = m_Traveled;

    for (const double step : m_LateSteps)
        summary.lateTraveled += step;

    summary.maxDisplacement = m_MaxDisplacement;
    summary.diagonal = std::hypot(m_MaxX - m_MinX, m_MaxY - m_MinY);
    summary.cells = m_Cells.size();
    summary.behaviorSamples = m_BehaviorSamples;
    summary.movingSamples = m_MovingSamples;
    summary.behaviors = m_Behaviors;
    return summary;
}

bool PassesPositionThresholds(const TrackSummary& summary) {
    return summary.diagonal >= kMoverMinDiagonal && summary.cells >= kMoverMinCells;
}

Motion ClassifyMotion(const TrackSummary& summary) {
    if (summary.samples < kMinSamplesToClassify)
        return Motion::TooFewSamples;

    return PassesPositionThresholds(summary) ? Motion::Mover : Motion::Stationary;
}

bool IsGoodMover(const TrackSummary& summary) {
    return summary.samples >= kMinSamplesToClassify && summary.diagonal >= kGoodMoverMinDiagonal &&
           summary.traveled >= kGoodMoverMinTraveled && summary.traveled >= kGoodMoverMinWalkRatio * summary.diagonal &&
           summary.cells >= kGoodMoverMinCells && summary.lateTraveled >= kGoodMoverMinLateTraveled;
}

bool CensusSuspicious(size_t movers, size_t actors) {
    return movers == 0 && actors > kSuspiciousCensusActors;
}

std::optional<DominantBehavior> SuspectBehavior(const std::map<int32_t, size_t>& counts) {
    size_t total = 0;
    const std::pair<const int32_t, size_t>* top = nullptr;

    for (const auto& entry : counts) {
        total += entry.second;

        if (!top || entry.second > top->second) // map order: ties keep the lower type
            top = &entry;
    }

    if (total == 0 || !top)
        return std::nullopt;

    const double share = static_cast<double>(top->second) / static_cast<double>(total);

    if (share < kSuspectBehaviorShare)
        return std::nullopt;

    return DominantBehavior {top->first, top->second, total, share};
}

const char* MotionName(Motion motion) {
    switch (motion) {
        case Motion::Mover: return "mover";
        case Motion::Stationary: return "stationary";
        case Motion::TooFewSamples: return "too few samples";
    }

    return "unknown";
}

std::vector<GuidValue> GuidValues(std::string_view json, size_t maxCount) {
    std::vector<GuidValue> out;
    size_t pos = 0;

    while (out.size() < maxCount && (pos = json.find('"', pos)) != std::string_view::npos) {
        const auto key = ReadString(json, pos);

        if (!key)
            break;

        pos = key->second;
        size_t next = SkipSpace(json, pos);

        if (next >= json.size() || json[next] != ':')
            continue;

        next = SkipSpace(json, next + 1);

        if (next >= json.size() || json[next] != '"')
            continue;

        const auto value = ReadString(json, next);

        if (!value)
            break;

        if (const auto guid = ParseGuid(value->first))
            out.push_back({std::string(key->first), *guid});

        pos = value->second;
    }

    return out;
}

} // namespace fr
