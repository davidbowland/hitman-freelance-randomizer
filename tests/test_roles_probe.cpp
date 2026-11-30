#include "doctest.h"

#include "RolesProbe.h"

#include <Glacier/Enums.h>

#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace {

fr::PositionSample At(double t, float x, float y, std::optional<int32_t> behavior = std::nullopt, float z = 0.0f) {
    return {t, x, y, z, behavior};
}

int32_t B(ECompiledBehaviorType type) {
    return static_cast<int32_t>(type);
}

} // namespace

TEST_CASE("IsMovementBehavior") {
    CHECK_FALSE(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_PlayAnimation))); // 34
    CHECK(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_MoveToLocation)));      // 35
    CHECK(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_SituationMoveTo)));
    CHECK(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_AmbientWalk))); // 52
    CHECK_FALSE(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_AmbientStand)));
    CHECK_FALSE(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_Act))); // 57
    CHECK(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_Patrol)));
    CHECK(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_MoveToPosition)));
    CHECK_FALSE(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_AlertedStand))); // 60
    CHECK_FALSE(fr::IsMovementBehavior(B(ECompiledBehaviorType::BT_PlayAct)));
    CHECK_FALSE(fr::IsMovementBehavior(-1));
}

TEST_CASE("BehaviorsText") {
    CHECK(fr::BehaviorsText({}) == "none");
    CHECK(fr::BehaviorsText({{58, 12}, {57, 3}}) == "BT_Patrol x12, BT_Act x3");
    CHECK(fr::BehaviorsText({{57, 3}, {58, 3}}) == "BT_Act x3, BT_Patrol x3"); // ties by type

    std::map<int32_t, size_t> many;

    for (int32_t i = 0; i < 10; ++i)
        many[i] = 1;

    const std::string text = fr::BehaviorsText(many);
    CHECK(text.ends_with(", +2 more"));
    CHECK(text.starts_with("BT_ConditionScope x1, BT_Random x1"));
}

TEST_CASE("SummarizeTrack") {
    SUBCASE("empty") {
        const fr::TrackSummary s = fr::SummarizeTrack({});
        CHECK(s.samples == 0);
        CHECK(s.cells == 0);
        CHECK(s.traveled == 0.0);
        CHECK_FALSE(s.MovingShare());
    }

    SUBCASE("one sample") {
        const std::vector<fr::PositionSample> samples {At(0, 1.0f, 1.0f, 53)};
        const fr::TrackSummary s = fr::SummarizeTrack(samples);
        CHECK(s.samples == 1);
        CHECK(s.cells == 1);
        CHECK(s.diagonal == 0.0);
        CHECK(s.behaviorSamples == 1);
        CHECK(s.movingSamples == 0);
        CHECK(s.MovingShare() == std::optional<double>(0.0));
    }

    SUBCASE("straight walk") {
        const std::vector<fr::PositionSample> samples {At(0, 0, 0, 58), At(5, 3, 4, 58), At(10, 6, 8, 53)};
        const fr::TrackSummary s = fr::SummarizeTrack(samples);
        CHECK(s.traveled == doctest::Approx(10.0));
        CHECK(s.maxDisplacement == doctest::Approx(10.0));
        CHECK(s.diagonal == doctest::Approx(10.0));
        CHECK(s.cells == 3);
        CHECK(s.behaviorSamples == 3);
        CHECK(s.movingSamples == 2);
        CHECK(s.behaviors.at(58) == 2);
        CHECK(s.behaviors.at(53) == 1);
    }

    SUBCASE("back and forth: traveled exceeds displacement") {
        const std::vector<fr::PositionSample> samples {At(0, 0, 0), At(5, 8, 0), At(10, 0, 0), At(15, 8, 0)};
        const fr::TrackSummary s = fr::SummarizeTrack(samples);
        CHECK(s.traveled == doctest::Approx(24.0));
        CHECK(s.maxDisplacement == doctest::Approx(8.0));
        CHECK(s.diagonal == doctest::Approx(8.0));
        CHECK(s.cells == 2);
        CHECK_FALSE(s.MovingShare());
        CHECK(s.lateTraveled == doctest::Approx(8.0)); // the last third starts at sample 4 * 2 / 3 = 2
    }

    SUBCASE("late traveled: only steps within the last third of the samples") {
        const std::vector<fr::PositionSample> samples {At(0, 0, 0),   At(5, 10, 0),  At(10, 20, 0), At(15, 30, 0),
                                                       At(20, 40, 0), At(25, 40, 0), At(30, 43, 0)};
        const fr::TrackSummary s = fr::SummarizeTrack(samples); // the last third starts at sample 7 * 2 / 3 = 4
        CHECK(s.traveled == doctest::Approx(43.0));
        CHECK(s.lateTraveled == doctest::Approx(3.0));
    }

    SUBCASE("height counts for distances, not for the diagonal or cells") {
        const std::vector<fr::PositionSample> samples {At(0, 0, 0, std::nullopt, 0), At(5, 0, 0, std::nullopt, 6)};
        const fr::TrackSummary s = fr::SummarizeTrack(samples);
        CHECK(s.traveled == doctest::Approx(6.0));
        CHECK(s.maxDisplacement == doctest::Approx(6.0));
        CHECK(s.diagonal == 0.0);
        CHECK(s.cells == 1);
    }

    SUBCASE("cells on negative coordinates and boundaries") {
        const std::vector<fr::PositionSample> samples {At(0, -0.5f, -0.5f), At(5, 0.5f, 0.5f), At(10, 1.9f, 1.9f),
                                                       At(15, 2.0f, 0.0f)};
        CHECK(fr::SummarizeTrack(samples).cells == 3); // (-1,-1), (0,0) twice, (1,0)
    }
}

namespace {

void CheckSame(const fr::TrackSummary& a, const fr::TrackSummary& b) {
    CHECK(a.samples == b.samples);
    CHECK(a.traveled == b.traveled); // the same sums in the same order: exactly equal
    CHECK(a.lateTraveled == b.lateTraveled);
    CHECK(a.maxDisplacement == b.maxDisplacement);
    CHECK(a.diagonal == b.diagonal);
    CHECK(a.cells == b.cells);
    CHECK(a.behaviorSamples == b.behaviorSamples);
    CHECK(a.movingSamples == b.movingSamples);
    CHECK(a.behaviors == b.behaviors);
}

} // namespace

TEST_CASE("MotionTally equals SummarizeTrack after every sample") {
    std::vector<fr::PositionSample> samples;
    fr::MotionTally tally;
    CheckSame(tally.Summary(), fr::SummarizeTrack(samples));

    // Stands, walks a loop, pauses, walks on: uneven steps so every late-window start shows.
    for (int i = 0; i < 200; ++i) {
        const float x = i < 40 ? 0.3f * static_cast<float>(i % 2) : static_cast<float>((i * 7) % 23) - 11.0f;
        const float y = i < 40 ? 0.0f : static_cast<float>((i * i) % 17) * 0.9f;
        const std::optional<int32_t> behavior = i % 3 ? std::optional<int32_t>(i % 5 ? 58 : 57) : std::nullopt;
        samples.push_back(At(i * 5.0, x, y, behavior, static_cast<float>(i % 4) * 0.1f));
        tally.Add(samples.back());
        CHECK(tally.Samples() == samples.size());
        CheckSame(tally.Summary(), fr::SummarizeTrack(samples));
    }
}

TEST_CASE("MotionTally stops adding cells at kMaxCellsCounted") {
    fr::MotionTally tally;

    for (size_t i = 0; i < fr::kMaxCellsCounted + 50; ++i)
        tally.Add(At(static_cast<double>(i) * 5.0, static_cast<float>(i) * 3.0f, 0.0f));

    const fr::TrackSummary s = tally.Summary();
    CHECK(s.cells == fr::kMaxCellsCounted);
    CHECK(s.samples == fr::kMaxCellsCounted + 50);
    CHECK(s.diagonal == doctest::Approx(static_cast<double>(fr::kMaxCellsCounted + 49) * 3.0));
}

TEST_CASE("a late starter: stationary for the first census, a mover over the whole mission") {
    // Stands 175 s (a party guest), then a cutscene sends it walking a 40 m route back and forth at 1.4 m/s.
    fr::MotionTally tally;
    fr::TrackSummary atComplete;

    for (int i = 0; i * fr::kRolesSampleEvery <= 600.0; ++i) {
        const double t = i * fr::kRolesSampleEvery;
        float x = 0.2f * static_cast<float>(i % 2);

        if (t > 175.0) {
            const double walked = (t - 175.0) * 1.4;
            const double leg = std::fmod(walked, 80.0);
            x = static_cast<float>(leg < 40.0 ? leg : 80.0 - leg);
        }

        tally.Add(At(t, x, 0.5f * x));

        if (t == fr::kRolesCensusFor)
            atComplete = tally.Summary();
    }

    CHECK(fr::ClassifyMotion(atComplete) == fr::Motion::Stationary); // 7 m walked by 180 s
    const fr::TrackSummary whole = tally.Summary();
    CHECK(fr::ClassifyMotion(whole) == fr::Motion::Mover);
    CHECK(fr::IsGoodMover(whole));
    CHECK(whole.lateTraveled > fr::kGoodMoverMinLateTraveled); // still walking in the last third
}

TEST_CASE("CensusWhen: the labels scripts/gen-mover-table.py reads") {
    CHECK(fr::CensusWhen(fr::CensusKind::Partial, 94.6) == "partial at 95 s");
    CHECK(fr::CensusWhen(fr::CensusKind::Complete, 180.02) == "complete");
    CHECK(fr::CensusWhen(fr::CensusKind::WholeSoFar, 360.01) == "whole mission, 360 s so far");
    CHECK(fr::CensusWhen(fr::CensusKind::WholeFinal, 1234.4) == "whole mission, 1234 s");
}

TEST_CASE("ClassifyMotion thresholds") {
    fr::TrackSummary s;
    s.samples = fr::kMinSamplesToClassify;
    s.diagonal = fr::kMoverMinDiagonal;
    s.cells = fr::kMoverMinCells;

    SUBCASE("mover at every threshold, no behaviour read") {
        CHECK(fr::ClassifyMotion(s) == fr::Motion::Mover);
    }

    SUBCASE("too few samples") {
        s.samples = fr::kMinSamplesToClassify - 1;
        CHECK(fr::ClassifyMotion(s) == fr::Motion::TooFewSamples);
    }

    SUBCASE("diagonal under the threshold") {
        s.diagonal = fr::kMoverMinDiagonal - 0.01;
        CHECK(fr::ClassifyMotion(s) == fr::Motion::Stationary);
    }

    SUBCASE("cells under the threshold") {
        s.cells = fr::kMoverMinCells - 1;
        CHECK(fr::ClassifyMotion(s) == fr::Motion::Stationary);
    }

    SUBCASE("behaviours do not hold a mover back") {
        s.behaviorSamples = 36;
        s.movingSamples = 0; // BT_Act everywhere, as on Colombia R-0
        CHECK(fr::ClassifyMotion(s) == fr::Motion::Mover);
    }

    SUBCASE("position thresholds alone") {
        CHECK(fr::PassesPositionThresholds(s));
        s.samples = 0; // samples are not a position threshold
        CHECK(fr::PassesPositionThresholds(s));
        s.diagonal = fr::kMoverMinDiagonal - 0.01;
        CHECK_FALSE(fr::PassesPositionThresholds(s));
        s.diagonal = fr::kMoverMinDiagonal;
        s.cells = fr::kMoverMinCells - 1;
        CHECK_FALSE(fr::PassesPositionThresholds(s));
    }

    SUBCASE("a summarized patrol and a stander") {
        std::vector<fr::PositionSample> patrol;
        std::vector<fr::PositionSample> stander;

        for (int i = 0; i < 37; ++i) {
            patrol.push_back(At(i * 5.0, static_cast<float>((i % 10) * 3), 0.0f, 58));
            stander.push_back(At(i * 5.0, 0.3f * static_cast<float>(i % 2), 0.0f, 57));
        }

        CHECK(fr::ClassifyMotion(fr::SummarizeTrack(patrol)) == fr::Motion::Mover);
        CHECK(fr::ClassifyMotion(fr::SummarizeTrack(stander)) == fr::Motion::Stationary);
    }

    CHECK(std::string(fr::MotionName(fr::Motion::Mover)) == "mover");
    CHECK(std::string(fr::MotionName(fr::Motion::Stationary)) == "stationary");
    CHECK(std::string(fr::MotionName(fr::Motion::TooFewSamples)) == "too few samples");
}

TEST_CASE("GuidValues") {
    const std::string json =
        R"({"Name":"AddSyndicateTarget","Value":{"repoID":"4f03f5e1-9d59-4787-b345-1f01c72efdf4","x":1,)"
        R"("name_metricvalue" : "B5F024A7-3488-4121-A385-600422D7B304","Note":"not-a-guid",)"
        R"("Esc":"a\"b","RepositoryId":"c50937f8-394f-4563-8218-61704698cc24"}})";
    const std::vector<fr::GuidValue> values = fr::GuidValues(json, 16);
    REQUIRE(values.size() == 3);
    CHECK(values[0].key == "repoID");
    CHECK(fr::FormatGuid(values[0].guid) == "4f03f5e1-9d59-4787-b345-1f01c72efdf4");
    CHECK(values[1].key == "name_metricvalue");
    CHECK(fr::FormatGuid(values[1].guid) == "b5f024a7-3488-4121-a385-600422d7b304");
    CHECK(values[2].key == "RepositoryId");

    CHECK(fr::GuidValues(json, 1).size() == 1);
    CHECK(fr::GuidValues("", 16).empty());
    CHECK(fr::GuidValues(R"({"a":"unterminated)", 16).empty());
    // A GUID in an array is not a key's value.
    CHECK(fr::GuidValues(R"({"Targets":["4f03f5e1-9d59-4787-b345-1f01c72efdf4"]})", 16).empty());
}

TEST_CASE("CensusSuspicious") {
    CHECK(fr::CensusSuspicious(0, fr::kSuspiciousCensusActors + 1));
    CHECK(fr::CensusSuspicious(0, 335));                               // the Colombia R-0 census
    CHECK_FALSE(fr::CensusSuspicious(0, fr::kSuspiciousCensusActors)); // a small scene may really stand still
    CHECK_FALSE(fr::CensusSuspicious(1, 335));
    CHECK_FALSE(fr::CensusSuspicious(0, 0));
}

TEST_CASE("SuspectBehavior") {
    CHECK_FALSE(fr::SuspectBehavior({}));
    CHECK_FALSE(fr::SuspectBehavior({{57, 0}}));

    SUBCASE("one type at 90% and over") {
        const auto d = fr::SuspectBehavior({{57, 9}, {58, 1}});
        REQUIRE(d);
        CHECK(d->type == 57);
        CHECK(d->count == 9);
        CHECK(d->total == 10);
        CHECK(d->share == doctest::Approx(0.9));
        CHECK(fr::SuspectBehavior({{57, 10}}));
    }

    SUBCASE("under 90%") {
        CHECK_FALSE(fr::SuspectBehavior({{57, 89}, {58, 11}}));
        CHECK_FALSE(fr::SuspectBehavior({{57, 5}, {58, 5}}));
    }

    SUBCASE("the Colombia R-0 reads") {
        const auto d = fr::SuspectBehavior({{57, 304 * 36}, {fr::kBehaviorTypeEnd - 1, 2 * 36}});
        REQUIRE(d);
        CHECK(d->type == 57);
    }
}
TEST_CASE("IsGoodMover: diagonal, distance walked, walk ratio, cells and late movement together") {
    fr::TrackSummary s;
    s.samples = 37;
    s.diagonal = 15.0;
    s.traveled = 60.0;
    s.cells = 8;
    s.lateTraveled = 10.0;
    CHECK(fr::IsGoodMover(s));

    auto longWalk = s; // crosses the map once (Duncan Lindsay)
    longWalk.diagonal = 127.0;
    longWalk.traveled = 150.7;
    CHECK_FALSE(fr::IsGoodMover(longWalk));
    longWalk.traveled = 1.5 * 127.0;
    CHECK(fr::IsGoodMover(longWalk));

    auto settled = s; // stopped walking before the last minute
    settled.lateTraveled = 9.9;
    CHECK_FALSE(fr::IsGoodMover(settled));

    auto pacer = s; // walks a lot within one room
    pacer.diagonal = 11.6;
    pacer.traveled = 97.7;
    CHECK_FALSE(fr::IsGoodMover(pacer));

    auto once = s; // walks once, then stands
    once.diagonal = 25.5;
    once.traveled = 25.6;
    CHECK_FALSE(fr::IsGoodMover(once));

    auto teleport = s; // spawned far away
    teleport.diagonal = 103.0;
    teleport.traveled = 418.0;
    teleport.cells = 3;
    CHECK_FALSE(fr::IsGoodMover(teleport));

    auto few = s;
    few.samples = 2;
    CHECK_FALSE(fr::IsGoodMover(few));
}
