#pragma once

// Door lock shuffle (door_locks, on by default).
//
// What holds a door's lock (HITMAN 3's door templates access_helper_singledoor
// and access_helper_doubledoor, read from their QuickEntity dumps): the door
// entity, ZHM5SingleDoor2 or ZHM5DoubleDoor2, has m_rDoorLocked, a reference
// to the ZValueBool "VB_Locked" (m_bValue: locked) inside the template's
// Access_Helper_DoorLogic; the door template's m_bIsLocked is an alias of that
// value. Its sibling "Can use lockpick" (m_bValue, the template's
// m_CanUseLockpick) gates the lockpick prompt: keycard and keypad doors have it
// false (they open through their reader's UnlockDoor). The door's input pins
// LockDoor and UnlockDoor set the lock at play time. A key is matched by the
// keywords of the DoorLogic's RequiredKey, which this never touches.
//
// In a Freelancer mild mission or showdown, one walk of the loaded bricks (at
// eLoading_SceneAllocated, or eLoading_SceneStarted when there are no doors
// yet) finds every door, its lock value, lockpick and crowbar flags, open
// state and open mode. With the shuffle on and a known
// seed, fr::PlanDoorLocks (randomizer/core/DoorLocks.h) picks which locked lockpickable
// doors unlock and which unlocked ones lock (same count). When the scene
// starts playing, UnlockDoor / LockDoor are signaled on the door entities (the
// game's own lock logic), then the lock values are read back and, for a door
// whose value did not follow the pin, written directly. Every write is logged
// with its read-back; the locked count is logged before and after.
//
// Reopening: every door this mod locked is watched (its open value polled
// every fr::kDoorWatchPollSeconds of game time from the frame update). The
// first time one is seen open, by an NPC or the player, it is unlocked
// (UnlockDoor, with the same value fallback) and no longer watched: it stays
// unlocked for the rest of the mission, as a lockpicked door does in vanilla,
// so nobody follows an NPC through it and is shut in behind it. Doors this
// mod unlocked are not watched. Door log lines name the door by its template
// id (shared by every door of that template), entity pointer (unique in a
// load) and position.

#include "Feature.h"
#include "DoorLocks.h"
#include "Seed.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class DoorLockShuffle final : public Feature {
public:
    // At config load. p_On: the shuffle; p_ShareMin, p_ShareMax: the least and most share
    // of locked doors swapped (door_locks_share_min, _max).
    void Configure(bool p_On, double p_ShareMin, double p_ShareMax);

    // Game thread, from the SetLoadingStage detour. Catches and logs whatever
    // its body throws.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                        const std::optional<fr::SeedResolution>& p_Seed) noexcept;

    // Game thread, at a scene clear: forgets the load (not what was written)
    // and logs the reopening summary.
    void OnSceneClear(const SceneClear&) noexcept override;

    // Game thread, every play-mode frame: polls the watched doors when due.
    void OnFrame(double p_Seconds) noexcept override;

    // One door found by the walk, with the entities its state lives in.
    struct Door {
        ZEntityType** entity = nullptr;
        uint64_t id = 0;
        uint64_t brickRid = 0;
        bool doubleDoor = false;
        ZEntityType** lock = nullptr;     // m_rDoorLocked
        ZEntityType** lockpick = nullptr; // "Can use lockpick"
        std::optional<bool> locked;
        std::optional<bool> lockpickable;
        std::optional<bool> crowbarable;
        ZEntityType** openValue = nullptr;   // m_rDoorOpen
        std::optional<bool> open;            // m_rDoorOpen's value
        std::optional<int32_t> initialState; // m_InitialState
        std::optional<int32_t> openMode;     // m_OpenMode
        std::string why;                     // why the lock state was not read
    };

private:
    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                      const std::optional<fr::SeedResolution>& p_Seed);
    // False when there is nothing to walk yet (tried again at the next stage).
    bool Run(ZEntitySceneContext* p_Context, const std::optional<fr::SeedResolution>& p_Seed, const char* p_Stage);
    void ApplyPins();
    // Whether the doors this load changed still hold the mod's value.
    void CheckAtPlaying();
    // Starts watching a door this mod locked (index into m_Doors).
    void Watch(size_t p_Door);
    void LogWatching();
    void PollWatch();

    bool m_On = false;
    fr::ShareRange m_Shares {fr::kDefaultDoorLockShareMin, fr::kDefaultDoorLockShareMax};

    // This load.
    bool m_Done = false;
    std::string m_Scene;
    std::vector<Door> m_Doors;
    std::vector<fr::DoorMove> m_Pending; // applied at scene playing
    std::vector<size_t> m_Written;       // doors written this load (indices)

    // Reopening, this load: the doors this mod locked, until first seen open.
    struct Watched {
        size_t door;        // index into m_Doors
        uintptr_t openSlot; // m_rDoorOpen's m_bValue
        uintptr_t lockSlot; // VB_Locked's m_bValue
    };
    std::vector<Watched> m_Watch;
    fr::DoorWatchClock m_WatchClock;
    double m_PlayingSeconds = 0.0; // game time since the watch started
    size_t m_Watched = 0;          // doors watched this load
    size_t m_Reopened = 0;         // unlocked when seen open
    size_t m_OpenedUnlocked = 0;   // seen open already unlocked
    size_t m_ReopenFailed = 0;     // seen open, unlock failed

    // Across loads: what this mod wrote, by door and lock entity. A scene
    // whose doors still hold all of them was not rebuilt and is left alone.
    struct Written {
        ZEntityType** door;
        ZEntityType** lock;
        bool value; // false again once the watch unlocked it
    };
    std::vector<Written> m_LastWritten;
};
