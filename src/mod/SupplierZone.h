#pragma once

// supplier_small_zone: each supplier helper's busy box (its privateVolume,
// a ZBoxVolumeEntity) fitted to fr::kSupplierZoneTarget (pure part in
// core/SupplierZoneMath.h) at eLoading_SceneStarted of every Freelancer mission.
// - The supplier walk (SupplierSites.h) collects the package helpers (TBLU
//   fr::kSupplierPackageTblu) and every box, and calls Apply right after it.
// - Each write is read back, and rolled back when it doesn't.
// - The originals are kept per box for the session (cleared at the main
//   menu), so a restart with the bricks still loaded doesn't compound, and a
//   load with the switch off restores them.
// - Log-only diagnostics count the NPCs inside the vanilla box and inside the
//   mod's while 47 is near a supplier, and at each visit, leaving out the
//   supplier's own (m_rActorProvider and the helper's exclusionList).
// Lines start with "supplier zone". Game thread, except NeedsWalk (any
// thread) and RestoreAll at the mod's unload (any thread, after the detours
// are removed). Every engine read and write is guarded; the entry points catch
// whatever their body throws.

#include "../core/SupplierZoneMath.h"

#include <Glacier/ZEntity.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class SupplierZone {
public:
    // At config load.
    void Configure(bool p_On) { m_On.store(p_On, std::memory_order_relaxed); }

    bool On() const { return m_On.load(std::memory_order_relaxed); }

    // On, or boxes to restore are remembered. Any thread.
    bool NeedsWalk() const { return On() || m_Remembered.load(std::memory_order_relaxed) > 0; }

    // Right after the walk: the package helpers and every ZBoxVolumeEntity it saw.
    void Apply(std::string_view p_Scene, const std::vector<ZEntityType**>& p_Helpers,
               const std::vector<ZEntityType**>& p_Boxes, size_t p_Bricks) noexcept;

    // From scene playing on: p_Play is the play time (s). Proximity diagnostics.
    void Tick(double p_Play) noexcept;

    // A SupplierVisited event: diagnostics for the helper nearest 47.
    void OnSupplierVisited() noexcept;

    // The per-scene state, and which remembered boxes are in the loaded scene (each Apply finds them again); the
    // session memory stays.
    void OnSceneClear() noexcept;

    // The main menu: the session memory too.
    void ForgetSession() noexcept;

    // Freelancer Essentials pausing, or the mod unloading: each remembered box the last Apply found (in the scene
    // still loaded) that still reads as the mod wrote it gets its original back (as supplier_small_zone off does at
    // the next walk), then the whole memory is forgotten. Only those boxes are read: the others' pointers may be
    // stale (their bricks unloaded), and reading one could write into reused memory. A box that reads otherwise
    // (written by something else, or a stale cached transform: nothing is refreshed here) is left alone.
    // p_GameThread: the caller is on the game thread (Essentials pausing), so each write is read back; false (the
    // mod's unload, any thread): nothing is refreshed through the engine, and a write that reports success counts.
    void RestoreAll(const char* p_Why, bool p_GameThread) noexcept;

private:
    // One box the diagnostics test: as the game had it, and as it is now.
    struct WatchedBox {
        fr::CrateBox vanilla;
        fr::CrateBox now;
    };

    struct Watched {
        ZEntityType** helper = nullptr;
        uint64_t id = 0;
        fr::WorldPoint at {};
        // His own NPCs, left out of the counts: m_rActorProvider and every exclusionList entry.
        std::vector<ZEntityType**> excluded;
        std::string excludedFrom;    // how the list was read, for the once-per-helper line
        bool excludedLogged = false; // that line went out (at the first count)
        std::vector<WatchedBox> boxes;
        std::optional<double> lastCheck; // play time of the last proximity count
        std::string lastCounts;
    };

    // A summary's counts.
    struct Tally {
        size_t resized = 0, already = 0, within = 0, restored = 0, foreign = 0, notWritten = 0, leftWritten = 0;
    };

    struct Smallest {
        std::array<double, 3> size;
        std::string label;
    };

    void ApplyBody(std::string_view p_Scene, const std::vector<ZEntityType**>& p_Helpers,
                   const std::vector<ZEntityType**>& p_Boxes, size_t p_Bricks);
    std::vector<ZEntityType**> BoxesOf(ZEntityType** p_Helper, const std::vector<ZEntityType**>& p_Boxes,
                                       std::string* p_Via);
    void ApplyBox(bool p_On, const std::string& p_Prefix, ZEntityType** p_Box, Watched& p_Watched, Tally& p_Tally);
    void Remember(ZEntityType** p_Box, std::optional<fr::SupplierZoneMemory> p_Memory);
    void NoteOriginal(const std::array<double, 3>& p_Size, const std::string& p_Label);
    void Check(Watched& p_Watched, const std::string& p_Why, bool p_OnlyChanged);
    void Line(const std::string& p_Text);

    std::atomic<bool> m_On {false};
    std::atomic<size_t> m_Remembered {0}; // m_Memory.size()

    // Game thread, session.
    std::map<ZEntityType**, fr::SupplierZoneMemory> m_Memory;
    // The boxes the last Apply read since the last scene clear: entities of the loaded scene. Only these are safe
    // to read outside Apply (RestoreAll).
    std::set<ZEntityType**> m_Loaded;
    std::optional<Smallest> m_SmallestSession;

    // Game thread, per scene.
    std::string m_Scene;
    std::optional<Smallest> m_SmallestHere;
    std::vector<Watched> m_Watched;
    size_t m_Lines = 0;
};
