#pragma once

// Pure parts of the NPC movement recorder (probe_roles, "Record NPC movement (for mapping new variants)";
// src/mod/RolesProbe.h): behavior types, movement summaries and their
// mover/stationary classification, the good-mover bar, the census labels and
// the GUID values of an event. scripts/gen-mover-table.py turns the census
// lines into src/core/MoverTable.inc and applies the same numbers.

#include "Guid.h"
#include "SceneKinds.h" // kBehaviorTypeEnd, BehaviorName

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fr {

// --- Behaviors (ECompiledBehaviorType; kBehaviorTypeEnd and BehaviorName are in SceneKinds.h) ---

// Movement behaviors: 35-52 (BT_MoveToLocation to BT_AmbientWalk), 58
// (BT_Patrol) and 59 (BT_MoveToPosition).
bool IsMovementBehavior(int32_t type);

// "BT_Patrol x12, BT_Act x3": most first (ties by type), at most 8, then "+N more"; "none" when empty.
std::string BehaviorsText(const std::map<int32_t, size_t>& counts);

// --- Movement census ---

// Sampling runs for the whole mission. The census is logged at kRolesCensusFor
// ("complete"), then over everything sampled so far every
// kRolesWholeCensusEvery after it and once more when the mission ends ("whole
// mission"): an actor that starts walking late (a cutscene, a scripted event)
// counts as a mover there.
constexpr double kRolesSampleEvery = 5.0;        // s of play between samples
constexpr double kRolesCensusFor = 180.0;        // s of play: the first ("complete") census
constexpr double kRolesWholeCensusEvery = 180.0; // s of play between whole-mission censuses after it
constexpr double kMoverCellSize = 2.0;           // m, horizontal grid for visited cells
constexpr double kMoverMinDiagonal = 10.0;       // m, horizontal bounding-box diagonal
constexpr size_t kMoverMinCells = 3;             // distinct cells visited
constexpr size_t kMinSamplesToClassify = 3;
constexpr size_t kMaxCellsCounted = 1'024; // MotionTally stops adding cells here (the bars need 3 and 8)

enum class CensusKind {
    Partial,    // play ended before kRolesCensusFor
    Complete,   // at kRolesCensusFor
    WholeSoFar, // every kRolesWholeCensusEvery after it: everything sampled so far
    WholeFinal, // when the mission ends after kRolesCensusFor: everything sampled
};

// The census's label in its "roles census begin (...)" and "roles census summary (...)" lines
// (scripts/gen-mover-table.py reads them): "partial at 95 s", "complete", "whole mission, 360 s so far",
// "whole mission, 1234 s"; seconds of play, rounded.
std::string CensusWhen(CensusKind kind, double playSeconds);

struct PositionSample {
    double t; // s of play
    float x;
    float y;
    float z;
    std::optional<int32_t> behavior; // empty when unreadable
};

struct TrackSummary {
    size_t samples = 0;
    double traveled = 0.0;        // m, sum of 3D steps between samples
    double lateTraveled = 0.0;    // m, traveled within the last third of the samples (from index 2n/3)
    double maxDisplacement = 0.0; // m, 3D, from the first sample
    double diagonal = 0.0;        // m, horizontal (x, y) bounding box
    size_t cells = 0;             // distinct kMoverCellSize horizontal cells
    size_t behaviorSamples = 0;   // samples with a behavior read
    size_t movingSamples = 0;     // of those, movement behaviors
    std::map<int32_t, size_t> behaviors;

    // movingSamples / behaviorSamples, empty without behavior samples.
    std::optional<double> MovingShare() const;
};

TrackSummary SummarizeTrack(std::span<const PositionSample> samples);

// SummarizeTrack's figures, kept up to date one sample at a time without
// keeping the samples (the census samples for the whole mission): only the
// steps from the last third's start on (lateTraveled; that start only moves
// forward) and the visited cells, up to kMaxCellsCounted. Summary() equals
// SummarizeTrack over every sample added while under that many cells.
class MotionTally {
public:
    void Add(const PositionSample& sample);
    TrackSummary Summary() const;
    size_t Samples() const { return m_Samples; }

private:
    size_t m_Samples = 0;
    PositionSample m_First {};
    PositionSample m_Last {};
    double m_Traveled = 0.0;
    double m_MaxDisplacement = 0.0;
    double m_MinX = 0.0;
    double m_MaxX = 0.0;
    double m_MinY = 0.0;
    double m_MaxY = 0.0;
    std::set<std::pair<int64_t, int64_t>> m_Cells;
    std::deque<double> m_LateSteps; // step j (sample j to j + 1) for j from m_LateFirst on
    size_t m_LateFirst = 0;
    size_t m_BehaviorSamples = 0;
    size_t m_MovingSamples = 0;
    std::map<int32_t, size_t> m_Behaviors;
};

enum class Motion {
    Mover,
    Stationary,
    TooFewSamples,
};

// The position thresholds: diagonal >= kMoverMinDiagonal and cells >= kMoverMinCells.
bool PassesPositionThresholds(const TrackSummary& summary);

// Mover: PassesPositionThresholds. Under kMinSamplesToClassify samples:
// TooFewSamples. Otherwise Stationary. Behaviors are information only (the
// behavior index read BT_Act for almost every actor).
Motion ClassifyMotion(const TrackSummary& summary);

const char* MotionName(Motion motion); // "mover", "stationary", "too few samples"

// The good-mover bar (MoverTier::Good in src/core/MoverTable.inc), stricter
// than the census's mover bar (diagonal 10 m, 3 cells). Over 3 minutes of
// play sampled every 5 s:
// - diagonal >= 15 m: the route spans more than one room; the census's
//   10-15 m movers are mostly pacers looping in place (Taqqee Koroma: 11.6 m
//   across, 98 m walked).
// - traveled >= 60 m: about 45 s of walking; drops one-shot relocations
//   that walk once and stand (Jenette Craig: 25.5 m across, 25.6 m walked).
// - cells >= 8: a real walk of 60 m crosses many 2 m cells; drops spawn
//   teleports (ambient "John Doe": 103 m across in 3 cells).
// - traveled >= 1.5 x diagonal: keeps walking rather than crossing the map
//   once and settling (Calvino Roca 61.3 m walked over 48.4 m across, Duncan
//   Lindsay 150.7 over 127.0); a there-and-back route gives 2 or more.
// - late traveled >= 10 m (the last third of the samples, about 60 s):
//   still on the move when the census ends: half the average good mover's
//   pace, which allows a pause at a stop of the route but not an actor that
//   has settled.
// The numbers were set on 3-minute censuses; a whole-mission census (the
// generator prefers it) applies them over the whole run.
// scripts/gen-mover-table.py applies the same numbers.
constexpr double kGoodMoverMinDiagonal = 15.0; // m
constexpr double kGoodMoverMinTraveled = 60.0; // m
constexpr double kGoodMoverMinWalkRatio = 1.5; // traveled / diagonal
constexpr size_t kGoodMoverMinCells = 8;
constexpr double kGoodMoverMinLateTraveled = 10.0; // m

// The summary passes the good-mover bar (and has enough samples).
bool IsGoodMover(const TrackSummary& summary);

// A census of more than kSuspiciousCensusActors actors with no mover cannot be
// a real scene: the positions are wrong.
constexpr size_t kSuspiciousCensusActors = 50;
bool CensusSuspicious(size_t movers, size_t actors);

// The behavior index is suspect when one type is at least
// kSuspectBehaviorShare of all behavior reads: no real scene runs one
// behavior everywhere.
constexpr double kSuspectBehaviorShare = 0.9;

struct DominantBehavior {
    int32_t type;
    size_t count;
    size_t total; // all behavior reads
    double share; // count / total
};

// The most read type (ties by type) when its share is >= kSuspectBehaviorShare; empty without reads.
std::optional<DominantBehavior> SuspectBehavior(const std::map<int32_t, size_t>& counts);

// --- Events ---

struct GuidValue {
    std::string key;
    Guid guid;
};

// Each "key":"<guid>" string value of the JSON text that parses as a GUID, in
// text order, at most maxCount.
std::vector<GuidValue> GuidValues(std::string_view json, size_t maxCount);

} // namespace fr
