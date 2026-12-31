#pragma once

// Suspect look marks and tell checks (suspect_look_marks; the pure parts are qol/core/SuspectLooks.h, namespace
// fr::looks, qol/core/SuspectTells.h, namespace fr::tells, and qol/core/SuspectView.h, namespace fr::view). In a
// showdown, while 47 looks through the camera, the game lists the leader's looks as clue rows; this puts a check or an X
// beside each row's icon for the suspect the camera's STATUS box is about, or on screen shapes the rows were not
// measured on, a row of marks and clue names under the game's STATUS line. The game lists the leader's agenda and tells
// too, on the left: a row there gets a check once the player has seen that suspect do it through the camera this
// showdown (never on the unmeasured screen shapes). When the box is about nobody, or whom is unknown, or it cannot be
// read, nothing is drawn; when it cannot be read, no suspect earns a check either.
//
// Game thread (OnFrame, every frame of play; polls 4 times a real second, as photo mode stops the game's clock):
// - Once per scene: IsPhotoModeActive (evergreen_setup) and where its m_bValue is; the keyword names, for the look ids,
//   EVERGREEN_SUSPECT_TARGET's and the target numbers' (EVERGREEN_TARGET_01 to _12).
// - Every frame between polls while the camera was up at the last one: IsPhotoModeActive.m_bValue, so the marks go
//   the frame after the camera comes down.
// - Each poll: IsPhotoModeActive.m_bValue. Only while it is true: the suspects (by outfit, cached, the cache checked
//   against the activated actor list before each read, scanned again by fr::looks::ScanDue: at once when one left,
//   every few real seconds while one may be missing; at most fr::looks::kMaxSuspects, none marked when there are more);
//   their looks (one keyword -> holders read, the look, target and target number ids only, until every suspect's looks
//   are known and the leader is found, retried as fr::looks::HolderRetry says; a suspect's looks are kept once two
//   reads in a row count and agree, fr::looks::LooksAgreement, with the target number that read found, and given up on
//   after kMaxLooksReads reads that do not; while no leader is found, every suspect's hold on the target keyword is
//   read again each time); the leader (fr::looks::LeaderOf) and the clue list, and from them each suspect's marks,
//   standing, knocked out or dead (its looks still tell it apart).
// - Each poll that finds the clue list (PollTells; the reads are TellReads', SuspectTells.h): for each suspect the game
//   has in view (the last PollView since the camera came up), what that suspect is performing (its dramas' bools, and
//   those of the meetings with the roles of the true ones) is noted under its target number (fr::tells::Earn); then the
//   camera's row bytes, used only when their looks are our clue list (fr::tells::ParseRows), give each suspect's tell
//   checks. The notes last until the scene is forgotten.
// - Every frame while the camera is up, after the poll, until done: a slice of about 1 ms of the search for those
//   bools, then of the lookup of the game's tagging helpers.
// - 10 times a real second while the camera is up (PollView; the reads are SuspectView's, SuspectView.h): which
//   suspects the game has in view, and from that and the actor the camera was last handed, the suspect its STATUS box
//   is about, held steady (fr::view::SteadyBox) and matched to the list by actor. A read that fails ends these reads
//   for the scene, and so the marks.
// - After each poll and each PollView (Publish): that suspect's marks and tell checks to Cache, under m_CacheMutex.
// - No ImGui here: it is render-thread only.
//
// Render thread (Draw): with the setting on, the camera up, an OnFrame within kStaleSeconds (real time) and a usable
// viewport, every frame copies Cache (no heap) and draws what it holds on ImGui's foreground draw list.
//
// Any thread (OnOutputPin): the actor the camera is handed for its box, kept as a pointer that is only compared.
//
// Every entity pointer is dropped at the scene clear and when a load begins (a restart can skip the clear). Engine
// reads are guarded (Guard.h); a tell's bool that faults gives nothing and leaves the look marks alone, but when the
// search for the suspects logic fails, there are no marks for the scene. The log ("suspect marks:", log_loadout): the
// suspect count, the leader or why none, the clue list, marks shown or why not (fr::looks::MarksLog: on change, at most
// once a second and 120 times a scene), faults once per step, the keyword -> holders read time and holder counts once
// per scene; for the tells and the box, what the search found once per scene, once per scene why the box cannot be
// read, the camera's agenda and tell rows on change or once why they are not used, and each act noted. No GUIDs, event
// JSON or actor names.

#include "Feature.h"
#include "SuspectTells.h"
#include "SuspectView.h"
#include "../core/SuspectLooks.h"
#include "../core/SuspectTells.h"
#include "../core/SuspectView.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

class ZActor;

class SuspectLookMarks final : public Feature {
public:
    // At config load.
    void Configure(bool p_On) { m_On.store(p_On, std::memory_order_relaxed); }

    // Game thread, from the SetLoadingStage detour.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;

    // Game thread: every entity is forgotten, the marks cleared.
    void OnSceneClear(const SceneClear&) noexcept override;

    // Game thread, every frame of play.
    void OnFrame(double) noexcept override;

    // Any thread: in a showdown, with the setting on.
    bool OutputPinsOn() const override { return m_PinsOn.load(std::memory_order_relaxed); }
    bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) override;

    // Render thread.
    void Draw() override;

private:
    // Real seconds without an OnFrame before Draw hides the marks (menus, loading).
    static constexpr double kStaleSeconds = 0.5;
    // Keyword -> holders reads per suspect per scene that may leave its looks incomplete before it is given up on.
    static constexpr size_t kMaxLooksReads = 20;

    using MarkList = fr::looks::FixedList<fr::looks::Mark, fr::looks::kMaxMarks>;

    struct Suspect {
        ZEntityType** entity = nullptr;
        const ZActor* actor = nullptr;
        bool contractTarget = false;
        bool alive = false; // neither dead nor knocked out
        bool holdsTarget = false;
        std::optional<fr::looks::LookSet> looks; // kept once two reads in a row agree (fr::looks::LooksAgreement)
        fr::looks::LooksAgreement agreement;     // the reads so far, until looks is kept
        size_t looksReads = 0;                   // keyword -> holders reads that tried this suspect's looks
        std::optional<int> targetNumber;         // from the read its looks were kept from; none: no tell checks

        // At the last poll.
        MarkList marks;                    // empty: looks unread
        std::array<bool, 3> tellChecks {}; // the camera's agenda and tell rows it was seen doing, top to bottom

        // Looks not read yet, and reads left to try (kMaxLooksReads per scene).
        bool LooksToRead() const { return !looks && looksReads < kMaxLooksReads; }
    };

    // Game thread -> render thread: what is drawn, for the suspect the STATUS box is about. Fixed size, so Draw's copy
    // allocates nothing.
    struct Cache {
        MarkList marks;
        std::array<bool, 3> tellChecks {};
    };

    // What one scene gathers; dropped whole at its end.
    struct Scene {
        fr::looks::PollTimer poll {0.25};
        bool photoSearched = false;
        ZEntityType** photo = nullptr; // IsPhotoModeActive
        uintptr_t photoValue = 0;      // its m_bValue's storage, when it has no getter
        bool photoGetter = false;      // m_bValue is read through the engine

        bool namesRead = false;
        double namesReadAt = -1'000.0;
        size_t nameReads = 0;
        std::map<int32_t, fr::looks::Look> lookIds;
        std::optional<int32_t> targetId;
        std::map<int32_t, int> targetNumbers; // keyword id -> the number it gives a suspect

        std::vector<Suspect> suspects;
        bool overCap = false; // the last scan found more than kMaxSuspects suspects: no marks, as some go uncounted
        bool ready = false;   // the last poll found all it needs for the marks; Clear resets it
        double lastScanAt = -1'000.0;
        bool leaderFound = false; // at the last poll
        bool holdersTimed = false;
        fr::looks::HolderRetry holders;

        std::optional<TellReads> tells; // made by Tells()
        bool tellsSearched = false;
        fr::tells::Notes notes; // what each suspect was seen doing, by target number

        std::optional<SuspectView> view; // made once the search is done
        bool viewSearched = false;
        fr::looks::PollTimer viewPoll {0.1};
        // Since the camera came up; Clear drops both.
        std::optional<SuspectView::Helpers> helpers; // the last reading
        fr::view::SteadyBox box;

        std::set<std::string> faults;
        std::optional<size_t> loggedSuspects;
        std::string loggedLeader;
        std::string loggedClues;
        std::string loggedRows;
        fr::looks::MarksLog marksLog;
    };

    void Poll(double p_Now);
    std::optional<bool> ReadPhoto();
    void FindPhoto();
    void ReadKeywordIds(double p_Now);
    void RefreshSuspects(double p_Now);
    void ReadLooks(double p_Now);
    std::optional<std::string> LeaderClues(std::vector<fr::looks::Look>* p_Clues);
    fr::looks::LeaderPick PickLeader() const;
    TellReads& Tells();
    void SearchTells();
    void PollView(double p_Now);
    void FindView();
    void DropView();
    void StopView(std::string p_Why);
    std::optional<size_t> BoxIndex() const;
    void PollTells(const std::vector<fr::looks::Look>& p_Clues);
    void NoteActs(size_t p_Index);
    std::optional<fr::tells::Rows> ReadRows(const std::vector<fr::looks::Look>& p_Clues);
    void LogMarks(const std::string& p_Text);
    void Publish();
    void Clear(const std::string& p_Why);
    void Forget();
    void Fault(const char* p_Step, uint32_t p_Code);
    void Fault(const char* p_Step, const std::string& p_Why);

    std::atomic<bool> m_On {true};
    std::atomic<int64_t> m_LastTick {0}; // steady_clock ticks of the last OnFrame
    std::atomic<bool> m_CameraUp {false};

    // Any thread (OnOutputPin).
    std::atomic<bool> m_PinsOn {false};                 // a showdown is being played with the setting on
    std::atomic<bool> m_BoxPinOff {false};              // a pin read faulted: none for the rest of the session
    std::atomic<bool> m_BoxPinLogged {false};           // this scene
    std::atomic<ZEntityType**> m_CameraActor {nullptr}; // the actor the camera was last handed; compared only

    // Game thread.
    bool m_Playing = false; // a showdown is being played
    bool m_WasOff = false;  // the setting was off at the last OnFrame: clear the marks before polling again
    Scene m_Scene;

    std::mutex m_CacheMutex;
    Cache m_Cache;
};
