#pragma once

// The target stash probe (logging only, under log_targets; every line starts
// with "target stash probe:"). The target pool swap (TargetPoolSwap.h) runs
// after the game marked the picker's original m_aActors as potential targets
// that cannot be stashed alive: a replaced candidate stays unstashable and a
// swapped-in actor can be stashed alive (a softlock). The probe looks for
// that mark (core/StashProbe.h):
// - at eLoading_AssetsLoaded, read only: whether the mission brick's template
//   factory (its STemplateEntityFactory) holds m_aActors as a property value
//   ("target stash probe: template");
// - at eLoading_SceneAllocated, before the swap writes anything: ZActor bytes
//   0x1140-0x11C0 of every pool-original actor (at most 50) and about 20
//   non-pool actors as controls, and the bytes and bits of 0x1170-0x1180 that
//   tell the two groups apart; after the swap, the replaced and swapped-in actors;
// - at eLoading_ScenePlaying and 10 s into play, each swap pair and up to 5
//   controls (at most 40 actors);
// - each pool actor whose m_bContractTarget turns on (polled once a second of
//   play): its bytes when it was picked.
// Every read is guarded; nothing is written.

#include "../core/StashProbe.h"

#include <Glacier/ZScene.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

class TargetStashProbe {
public:
    static bool Wanted();

    // Game thread, at eLoading_AssetsLoaded of a Freelancer mission: the read-only template check.
    void OnAssetsLoaded(ZEntitySceneContext* p_Context);

    // Game thread, before the swap writes: the pool as read and candidate controls.
    void BeforeSwap(const std::string& p_Scene, const std::vector<const void*>& p_Pool,
                    const std::vector<const void*>& p_Others);

    // Game thread, after the swap was written and read back: each (replaced,
    // swapped-in) pair and the pool as written.
    void AfterSwap(const std::vector<std::pair<const void*, const void*>>& p_Pairs,
                   const std::vector<const void*>& p_Pool);

    // Game thread.
    void OnScenePlaying();
    void Tick(double p_Dt);
    // Forgets the actors (another scene, or a load that is not a mild mission).
    void Forget();

private:
    static constexpr size_t kMaxPoolDumps = 50;
    static constexpr size_t kMaxControlDumps = 20;
    static constexpr size_t kMaxTimedActors = 40;
    static constexpr size_t kMaxTimedControls = 5;
    static constexpr size_t kMaxPairs = 17;
    static constexpr size_t kMaxLines = 400;
    static constexpr double kSecondDumpAt = 10.0;
    static constexpr double kPollEvery = 1.0;
    static constexpr double kPollFor = 900.0; // game seconds the pick is watched for

    // Logs one actor's bytes; false when they could not be read.
    bool Dump(const char* p_When, const char* p_Label, const void* p_Actor, fr::StashProbeBytes* p_Out = nullptr);
    void Timed(const char* p_When);
    void PollPicks();
    bool TakeLine();

    std::string m_Scene;
    std::vector<std::pair<const void*, const void*>> m_Pairs;
    std::vector<const void*> m_Controls;
    std::vector<const void*> m_Pool;
    std::vector<bool> m_Picked;
    bool m_Playing = false;
    bool m_SecondDone = false;
    double m_Seconds = 0.0;
    double m_NextPoll = 0.0;
    size_t m_Lines = 0;
};
