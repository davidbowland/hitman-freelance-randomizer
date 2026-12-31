#pragma once

// The engine reads behind the suspect tell checks (suspect_look_marks; the pure part is qol/core/SuspectTells.h,
// namespace fr::tells): what a suspect is acting out now, and the bytes the camera's rows are drawn from. Also the
// search for the suspects logic, which all the marks need: without it, SuspectView.h cannot read the STATUS box.
//
// The game stages every tell and meeting with instances of two templates in the map's brick: a target drama per suspect
// and place, which knows its suspect by target number, and organizer dramas, whose roles are cast with actors. A target
// drama has a bool per tell, an organizer drama one per agenda and role, each true while a suspect performs it. The
// suspects logic is found in the same search, so the bricks are walked once.
//
// Game thread only. Every read is guarded (Guard.h) and nothing is written. What faults is left out, and reported to
// the callback with its step (ReadProperty logs a getter's fault itself); the owner decides what to log. It holds
// entity pointers, so its owner drops it whole when the scene goes.

#include "../core/SuspectTells.h"

#include <Glacier/ZEntity.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class TellReads {
public:
    // A step that gave nothing, and why.
    using Report = std::function<void(const char* p_Step, const std::string& p_Why)>;

    // What the search found.
    struct Found {
        size_t targetDramas = 0;
        size_t unnumbered = 0; // target dramas with no readable suspectID: left out
        size_t organizerDramas = 0;
        size_t bools = 0;
        size_t getters = 0; // of the bools, those read through the engine
        size_t missing = 0; // bools left out: not there, not readable, or with no role to say whose they are
        size_t slices = 0;
        double seconds = 0.0;
        double worstSlice = 0.0; // seconds
    };

    // The template instance that holds the suspects' tagging helpers (SuspectView.h).
    struct SuspectsLogic {
        ZEntityType** entity = nullptr; // null: not found
        ZEntityBlueprintFactoryBase* factory = nullptr;
    };

    explicit TellReads(Report p_Report) : m_Report(std::move(p_Report)) {}

    // Searches the loaded bricks for the dramas and their bools, then for the suspects logic if it has not come by, for
    // about 1 ms; call it once a frame until it returns true.
    bool SearchSlice();
    const Found& Result() const { return m_Found; }
    const SuspectsLogic& Logic() const { return m_Logic; }

    // What the suspect with this target number, whose actor is p_Suspect, is performing now, by the bools found so far.
    fr::tells::ActSet Performing(int p_Target, ZEntityType** p_Suspect) const;

    // The bytes of the camera's rows, for fr::tells::ParseRows. Their entity is looked up at the first call.
    std::optional<std::array<int8_t, 7>> RowBytes();

private:
    enum class Search : uint8_t { Bricks, Dramas, Logic, Done };

    struct Drama {
        ZEntityType** entity;
        ZEntityBlueprintFactoryBase* factory;
        bool organizer;
    };

    // One act's bool in one drama.
    struct Bool {
        ZEntityType** entity;
        uintptr_t address; // of its m_bValue; 0: read through its getter
        fr::tells::Act act;
        int32_t target;     // a target drama's suspectID
        ZEntityType** role; // an organizer drama's role for this bool; null in a target drama
    };

    bool SearchBricks(double p_Until);
    void Resolve(const Drama& p_Drama);
    bool IsTrue(const Bool& p_Bool) const;
    ZEntityType** FindRows() const;

    Report m_Report;
    Found m_Found;

    // The search. The brick list is read again each slice; only the place in it is kept.
    Search m_Search = Search::Bricks;
    size_t m_Brick = 0;     // index in the list
    uint64_t m_BrickId = 0; // the brick last seen there
    int m_Next = 0;         // its next sub-entity
    int m_BrickFaults = 0;  // its sub-entities skipped because their reads faulted
    std::vector<Drama> m_Dramas;
    size_t m_Resolved = 0; // dramas whose bools are looked up
    SuspectsLogic m_Logic;

    std::vector<Bool> m_Bools;

    bool m_RowsSearched = false;
    ZEntityType** m_Rows = nullptr;
};
