#pragma once

// Client requirements shuffle (client_reqs, on by default). A Freelancer campaign gives each mild location up to three
// optional client requirements, saved in the CPD as Mild<Loc>_ClientReq01..03
// (CpdSet). In the safehouse brick (snug/mission_vanilla.brick, the layout
// Freelancer Variations' HB addon copies), each location's
// ZEvergreenTerritoryStatusEntity "TerritoryStatus_<Loc>" lists in
// m_idsBonusRequirements its "<Loc> Req 0N" ValueInts, which the board reads;
// each mirrors the CPD helper's exposed "ClientReq0N" int through a
// "ValueInt_Changed" child (m_rValueEntity -> the CPD int; OnValue ->
// "ValueInt_Set" -> the mirror). The requirements themselves are
// ZEvergreenBonusRequirementDefinitionEntity entities (m_id,
// m_destinationBlacklist -> ZEvergreenDestination, m_crimeSectorBlacklist ->
// ZEvergreenCrimeSectorDefinition).
//
// ZEvergreenCampaignManager generates a campaign (OnGenerate) when the
// safehouse offers the next campaigns, but the game writes the CPD picks only
// when the player chooses one, which can be minutes later, or in a later
// session (the player quits at the selection screen). It then writes every
// location of the campaign in one burst (~10 ms, the
// ZEvergreenTerritoryDefinitionReceiverEntity signals). So the safehouse
// brick (1.4M entities, 1-2 s) is walked once per safehouse scene, at
// eLoading_SceneStarted while the loading screen is up (else, in play, 1 s
// after a generation or the visit's first frame update), and kept until the
// scene clears; a generation in play (Abort Campaign, the hardcore toggle)
// reuses it. The walk reads every definition and location, caches the slots'
// entities (the CPD int, the
// board's mirror and the ValueInt_Changed between them; each mirror's slot is
// told by its entity id, fr::ClientReqMirrorSlot, since
// m_idsBonusRequirements is not in slot order) and then only re-reads those
// values: every second, and at the next frame update after any of the cached
// entities signals an output pin (SignalOutputPin hook). Once the picks have
// held for fr::kClientReqSettleMs it plans new picks
// (fr::PlanClientReqTypeCampaign, from the campaign seed and the chosen
// campaign type: in campaign mode one pool for the campaign, logged, that the
// locations pick from). With client_reqs on, it writes each changed slot into
// the CPD int (SetValue input pin, else the m_nValue property with change
// handlers), checks that the board's mirror followed (signals its SetValue if
// not), and then checks the next CpdSet carries the written values. For the
// rest of the visit it keeps reading the slots (fr::ClientReqWriteGuard): if
// the game writes them again, the plan is applied again once they settle.
//
// A generation not yet picked survives scene changes and is persisted
// ([campaign] client_reqs_pending, with the campaign seed), so a later visit
// or session still catches the pick. A watch carried over that way acts only
// on picks that appear while it watches (fr::ClientReqPickWatch); picks
// already there at its first read are left alone. The picks are drawn from
// the seed, never from the values in the CPD, so they cannot compound.
// Anything unreadable leaves the game's picks.
//
// Map variants: a location whose map variant is predicted to have no cameras
// or recorder (fr::PredictClientReqVariants, from the seed its mission will
// roll with) gets those requirements blacklisted for its destination, for this
// campaign only (fr::WithVariantExclusions); the plan then picks others.
//
// Repair: once per campaign (until [campaign] client_reqs_checked holds
// fr::ClientReqCheckedText of the campaign seed), a safehouse visit with no
// pick awaited walks the brick and rewrites, from the same plan, every
// location holding an id the rules never allow (a prestige objective id >=
// 100, an excluded id, one its destination blacklists, a predicted variant's
// included). After a restart of the game the campaign seed is its missions'
// seed, so the repair plans from the seed the campaign was generated with
// (SetPlanSeed), which the previewed pools came from. A prediction that may
// still change (the campaign's mission seed not known yet) leaves the campaign
// unchecked, so a later visit repairs it.
//
// The campaign pool depends on the campaign type (the book's name,
// fr::ClientReqCampaignKey), so each book gets its own. Right after the walk
// it previews the pools for the current seed (logged, and in the overlay:
// DrawOverlay): the books on offer in their campaign order when the walk read
// every book's crime sector (ReadBooks), else all eight crime sectors (those
// read first, the others alphabetically), so the chosen book's pool is always
// among them. After the pick it reads the chosen type from the
// CPD_CrimeSectorName string the game sets, or CPDCrimeSectorIndex
// (fr::ResolveClientReqCampaignType), and shows what each location got.
//
// The safehouse's campaign books show the same lists (CampaignBookLists.h),
// before the pick and on later visits while the campaign is under way. The
// game draws a campaign's own objectives from the arrays swapped for that, so
// its lists are put back (RestoreBooks) before anything else at a campaign
// generation, before a walk (which reads the arrays) and at a scene clear. A
// preview can run inside the generation, before the game's draw, so lists are
// only queued there (QueueBooks) and written by the next OnFrame.

#include "Feature.h"
#include "CampaignBookLists.h"
#include "CampaignBookText.h"
#include "ClientReqVariants.h"
#include "ClientReqs.h"
#include "Debounce.h"
#include "PinWatchTable.h"
#include "SyndicateSettings.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

class EventText;

class ClientReqShuffle final : public Feature {
public:
    // At config load, and when one of these settings changed in the menu
    // (OnSettingsChanged follows). On writes the picks; off, they are only
    // logged. They count for the next campaign picked: one under way keeps the
    // settings it was picked with (Current).
    void Configure(fr::ClientReqSettings p_Settings);
    // Game thread, after a Configure between scene loads: while a pick is
    // awaited, the preview and the books follow the new settings at once.
    void OnSettingsChanged() noexcept;
    // Whether the campaign being picked, or under way, uses the settings as
    // they are now.
    bool UsesLatestSettings() const { return Current() == m_Settings; }

    // At init: the settings the last campaigns were picked with ([campaign]
    // client_reqs_settings), and how to store them.
    void SetKept(std::string_view p_Text, std::function<void(const std::string&)> p_Persist);
    // At init, last: a campaign under way with none kept (picked with an
    // earlier build, or unseen) keeps the settings as they are now.
    void KeepUnknownSettings();

    // At init: stores a generation whose picks are still awaited (0: none)
    // in [campaign] client_reqs_pending.
    void SetPersist(std::function<void(int32_t)> p_Persist);

    // At init: told the campaign seed when the player's campaign pick is seen
    // (the picks settled, or were already there at a carried-over watch's
    // first read). Runs whether or not client_reqs is on. False: that was no
    // pick (the game went on with an earlier campaign, see ContinueCampaign),
    // so nothing is planned and the watch ends.
    void SetOnPicked(std::function<bool(int32_t)> p_OnPicked) { m_OnPicked = std::move(p_OnPicked); }

    // At init: the persisted campaign seed (the campaign under way, or the
    // last generated one), the persisted [campaign] client_reqs_checked text,
    // and how to store it (a campaign whose locations hold only allowed ids;
    // 0 clears it).
    void SetCampaign(std::optional<int32_t> p_Seed, std::string p_CheckedText,
                     std::function<void(int32_t)> p_PersistChecked);

    // Game thread: the game continues an earlier campaign instead of the last
    // generated one. Its seed and client_reqs_checked text replace the current
    // ones, and a pick still awaited is dropped (client_reqs_pending too). The
    // watch is kept (its pick state starts over), since OnPicked may call this
    // while the watch is in use.
    void ContinueCampaign(int32_t p_Seed, std::string p_CheckedText);

    // At init: what the campaign's missions will roll their map variants
    // with, read at each plan (after the pick's seed adoption).
    void SetVariantContext(std::function<fr::ClientReqVariantContext()> p_Context) {
        m_VariantContext = std::move(p_Context);
    }

    // At init: the seed a campaign was generated with, given its campaign
    // seed (that seed itself when no other is known): it keys the campaign's
    // kept settings, and its books' lists and repairs are planned from it. Set
    // before KeepUnknownSettings.
    void SetPlanSeed(std::function<int32_t(int32_t)> p_PlanSeed) { m_PlanSeed = std::move(p_PlanSeed); }

    // At init: a generation of an earlier session whose picks were never seen
    // (fr::ResumableClientReqSeed); watched at the next safehouse visit.
    void Resume(int32_t p_Seed) noexcept;
    bool Waiting() const { return m_Pending.has_value(); }

    // Puts the game's own lists (and text) back into the campaign books and
    // drops the ones still to show. Game thread, first thing in the
    // OnGenerate detour (the game's draw reads them); also at the start of a
    // scene clear and at the mod's unload.
    void RestoreBooks(const char* p_When) noexcept;
    void Restore(const char* p_When) noexcept override { RestoreBooks(p_When); }

    // Game thread, from the OnGenerate detour: a campaign was generated with
    // this seed (empty or 0: unknown, nothing is planned).
    void OnCampaignGenerated(std::optional<int32_t> p_Seed) noexcept;

    // Game thread, at each loading stage: a safehouse scene's brick is walked
    // at eLoading_SceneStarted (cached for the scene); the watch starts 1 s
    // after eLoading_ScenePlaying (the generation fires before it).
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;

    // Game thread, every frame update.
    void OnFrame(double) noexcept override;

    // Game thread, at a scene clear: the books are restored, then the cached
    // entities are dropped; a generation not yet picked is watched again at the
    // next safehouse visit.
    void OnSceneClear(const SceneClear&) noexcept override;

    // SignalOutputPin hook (hot): one relaxed load when nothing is watched;
    // otherwise a lock-free pointer lookup that marks the values for a re-read.
    bool OutputPinsOn() const noexcept override { return m_PinsOn.load(std::memory_order_relaxed); }
    bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& /*p_Data*/) noexcept override;

    // From the sent-events hook, on any thread: checks the first CpdSets after
    // a write. Reads only what m_VerifyMutex guards.
    void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) noexcept override;

    // Render thread, inside the overlay window: the common objectives section
    // of the next syndicate (each campaign type's list before the pick) or of
    // this one (each location's objectives after it). Draws nothing before a generation.
    void DrawOverlay();
    // Render thread: DrawOverlay draws something.
    bool HasOverlay();

private:
    // One slot's entities.
    struct Slot {
        ZEntityType** mirror = nullptr;  // "<Loc> Req 0N", which the board reads
        ZEntityType** cpd = nullptr;     // the CPD int it mirrors
        ZEntityType** changed = nullptr; // the child that follows the CPD int (ValueInt_Changed)
        uint64_t cpdId = 0;              // the CPD int's entity id (one per slot for every location)
        std::string cpdWhy;              // why there is no CPD int
        std::optional<int32_t> mirrorValue;
        std::optional<int32_t> cpdValue;
    };

    struct Location {
        const fr::ClientReqLocation* known;
        ZEntityType** entity;
        int32_t destination;
        std::array<Slot, 3> slots;
        std::string notWritable; // non-empty: never written (why)
    };

    // One safehouse visit's walk: what the plan needs, and the entities whose
    // values are re-read.
    struct Watch {
        ZEntitySceneContext* context = nullptr;
        std::vector<fr::ClientReqDef> defs;
        std::vector<std::string> unreadable;           // definitions or blacklists not read
        ZEntityType** sectorNameHelper = nullptr;      // helper_evergreen_cpd_string_CPD_CrimeSectorName
        std::vector<ZEntityType**> sectorNameChildren; // its sub-entities
        std::vector<std::string> sectorNamesAtWalk;    // its strings at the walk (before the pick)
        ZEntityType** sectorIndexInt = nullptr;        // ValueInt_Set_CPDCrimeSectorIndex's target
        std::vector<Location> locations;
        // The books on offer as read at the walk (ReadBooks), and the
        // campaign types the last preview listed.
        std::vector<fr::ClientReqBook> books;
        std::set<std::string> previewed;
        fr::ClientReqPickWatch picks;
        std::chrono::steady_clock::time_point nextRead;
        std::chrono::steady_clock::time_point watchedSince;
        size_t entities = 0; // pin-watched entities
        // After the pick's writes: the campaign, its type and what the slots must hold.
        int32_t guardSeed = 0;
        fr::ClientReqTypeChoice type;
        std::optional<fr::ClientReqWriteGuard> guard;
        bool loggedGuardChange = false;
    };

    // One safehouse scene's walk, kept until the scene clears: the Watch as
    // the walk built it (entities and definitions; no values read) and the
    // campaign entities ReadBooks reads. Each watch starts from a copy.
    struct Walked {
        Watch watch;
        std::vector<std::pair<ZEntityType**, std::string>> campaign;
        std::string when; // at loading or in play (logged)
    };

    struct Pending {
        int32_t seed;
        bool thisVisit; // generated during the current safehouse visit
    };

    // What the campaign books are to show, by CrimeType, and from when.
    struct BooksQueued {
        std::map<int32_t, std::vector<int32_t>> lists;
        bool showText = false; // CampaignBookText instead of lists (mission mode)
        std::chrono::steady_clock::time_point due;
    };

    // Why Apply runs: the pick, a rewrite after the game changed the written
    // slots, or a repair of a campaign's invalid ids.
    enum class ApplyKind { Pick, Rewrite, Repair };
    struct ApplyOutcome {
        std::vector<int32_t> flat; // every slot after the writes
        bool complete = false;     // every campaign location holds only allowed ids
    };

    // The definitions with the destinations of the campaign's predicted map
    // variants blacklisted (logged); p_Unsettled set when a prediction may
    // still change.
    std::vector<fr::ClientReqDef> VariantDefs(const std::vector<fr::ClientReqSite>& p_Sites, bool& p_Unsettled);

    // Starts m_Watch from this scene's walk, walking the safehouse brick
    // first when none is cached; false when there is nothing to watch.
    bool Walk(ZEntitySceneContext* p_Context);
    // Walks the safehouse brick into m_Walked; false when there is nothing to watch.
    bool WalkBrick(ZEntitySceneContext* p_Context, std::string_view p_When);
    // m_Watch from m_Walked, with the values a watch starts from (the
    // CPD_CrimeSectorName strings, the books) read now.
    void StartWatch();
    // The campaign entities the walk found (entity, class): reads the books on
    // offer into m_Watch->books (fr::ReadClientReqBook on each book text
    // entity's properties).
    void ReadBooks(const std::vector<std::pair<ZEntityType**, std::string>>& p_Entities);
    // Re-reads every cached slot; false when a value that read before no longer does.
    bool ReadSlots(std::vector<int32_t>& p_Flat, std::string& p_Why);
    // p_Seed: the campaign seed; a repair plans from m_PlanSeed's seed for it.
    ApplyOutcome Apply(int32_t p_Seed, ApplyKind p_Kind);
    bool WriteSlot(const std::string& p_Key, Slot& p_Slot, int32_t p_Value);
    void TickPick(const std::vector<int32_t>& p_Flat, bool p_ByPin, uint32_t p_Pin);
    void TickGuard(const std::vector<int32_t>& p_Flat);
    void TickCheck(const std::vector<int32_t>& p_Flat);
    bool CheckDue() const;
    void MarkChecked(int32_t p_Seed);
    void PublishPins();
    void ClearPins() noexcept;
    void DropWatch() noexcept;
    void Finish(const char* p_Why, bool p_KeepWatch = false);
    // OnPicked said no: the watch ends, and nothing is checked this visit.
    void NotAPick();
    void SetPending(int32_t p_Seed, bool p_ThisVisit);
    // The settings that count now: with a pick awaited the latest (once the
    // picks appeared, the ones from then), else the ones the campaign under way
    // was picked with. Every plan, write and check goes by these.
    const fr::ClientReqSettings& Current() const;
    // The seed a campaign was generated with (m_PlanSeed), which keys its settings.
    int32_t GeneratedSeed(int32_t p_Seed) const;
    void KeepSettings(int32_t p_Seed, const fr::ClientReqSettings& p_Settings);
    // The options every plan starts from (Current).
    fr::ClientReqOptions BaseOptions() const;
    // Previews each campaign type's pool for this seed (logged, overlay).
    void Preview(int32_t p_Seed);
    // Queues every campaign type's list for this seed (the previewed ones) for
    // the books; in mission mode, their text (CampaignBookText.h). Nothing
    // with client_reqs off, without a walk, or when no pick will be written.
    void QueueBooks(int32_t p_Seed, std::chrono::steady_clock::time_point p_Due);
    // QueueBooks for the campaign under way, when no pick is awaited: the seed
    // it was generated with, as a repair's.
    void QueueCurrentBooks() noexcept;
    // Shows the queued lists or text once due (OnFrame only).
    void ShowDueBooks() noexcept;
    // The books' entities are gone: nothing is written.
    void ForgetBooks() noexcept;
    // The strings of the CPD_CrimeSectorName helper and its sub-entities.
    std::vector<std::string> ReadSectorNameStrings() const;

    // What the overlay shows, published by the game thread.
    struct OverlayType {
        std::string name; // the label
        std::vector<int32_t> pool;
    };
    struct OverlayLocation {
        std::string destination;
        std::vector<int32_t> picks;
        std::vector<std::string> notes; // empty: written (or unchanged)
    };
    struct Overlay {
        enum class Stage { None, Reading, Preview, Applied, Left } stage = Stage::None;
        int32_t seed = 0;
        std::vector<std::string> notes;
        std::vector<OverlayType> types; // Preview
        std::string type;               // Applied: the campaign's type
        std::vector<int32_t> pool;      // Applied
        std::vector<OverlayLocation> locations;
    };
    void PublishOverlay(Overlay p_Overlay);
    void SetOverlayStage(Overlay::Stage p_Stage, int32_t p_Seed, std::vector<std::string> p_Notes);
    // A collapsible heading inside the section, open by default, toggled
    // with the tap debounce; true when open.
    bool Fold(const std::string& p_Label, const std::string& p_Id, bool p_DefaultOpen);

    fr::ClientReqSettings m_Settings;                  // the ini's, as last read
    std::optional<fr::ClientReqSettings> m_ChosenWith; // the awaited picks appeared: m_Settings then
    fr::SyndicateSettings m_Kept;                      // by generated seed
    std::function<void(const std::string&)> m_PersistKept;

    std::function<void(int32_t)> m_Persist;
    std::function<void(int32_t)> m_PersistChecked;
    std::function<bool(int32_t)> m_OnPicked;
    std::function<fr::ClientReqVariantContext()> m_VariantContext;
    std::function<int32_t(int32_t)> m_PlanSeed;
    std::optional<int32_t> m_CampaignSeed;
    std::string m_CheckedText;
    bool m_CheckedThisVisit = false; // a check ran (or cannot run) this safehouse visit
    std::optional<Pending> m_Pending;
    std::optional<Watch> m_Watch;
    std::optional<Walked> m_Walked; // this safehouse scene's walk
    std::set<int32_t> m_DoneSeeds;  // generations handled this session
    CampaignBookLists m_BookLists;
    CampaignBookText m_BookText;
    std::optional<BooksQueued> m_BooksQueued;
    // The current campaign's objectives are the game's, so the books keep its
    // lists: the last generation's seed is unknown (m_CampaignSeed is an older
    // campaign's) or already handled, or the pick was made before the mod
    // watched. Kept over a scene clear: the campaign stays the same.
    bool m_NoListsForCampaign = false;
    std::chrono::steady_clock::time_point m_NextWalk {};
    bool m_ScenePlaying = false; // eLoading_ScenePlaying seen since the last scene clear
    int m_WalksThisVisit = 0;    // walks (and failed reads) since the last scene clear
    bool m_LoggedNotSafehouse = false;
    bool m_LoggedPicksAppeared = false;

    // The pin-watched entities (value 1), written by the game thread with
    // m_PinsOn false, read by the pin hook.
    std::atomic<bool> m_PinsOn {false};
    std::atomic<bool> m_Dirty {false};
    std::atomic<uint32_t> m_DirtyPin {0};
    fr::PinWatchTable<1024> m_PinEntities;

    std::mutex m_OverlayMutex;
    Overlay m_Overlay;
    bool m_HeaderOpen = true;
    std::map<std::string, bool> m_FoldOpen; // render thread: Fold states by id
    fr::Debounce m_HeaderDebounce {fr::kTapDebounceSeconds};

    // Written values awaiting the CpdSet check, by CPD key: (game's pick, written).
    std::mutex m_VerifyMutex;
    std::map<std::string, std::pair<int32_t, int32_t>> m_Verify;
    int m_VerifyCpdSets = 0; // CpdSets seen without any of the keys
};
