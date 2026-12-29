#pragma once

// Blend starts (Starting locations: even_starting_locations, blend_starts,
// blend_start_chance; the pure parts in randomizer/core/BlendStart.h and
// randomizer/core/BlendStartPlan.h): a Freelancer mission may start 47 already blended
// in at a HIPS setpiece, in his suit, instead of at Freelancer's own start.
//
// At eLoading_SceneAllocated of each Freelancer mission (showdowns included;
// never the safehouse or another mode), after the map variant's start fix,
// the requested entrance is read first, then the gates in order: the mode
// (fr::BlendStartModeOf; off: none), not a full map variant (one that replaces
// the map: fr::BlendStartVariantSkip; Patient Zero, below, goes on), a start pool row
// (fr::BlendStartPoolSize), the entrance read,
// not one of Freelancer's own override blend starts
// (fr::IsFreelancerOwnBlendEntrance), the eligible spots found
// (fr::EligibleBlendSpots, M > 0; on an appended map variant only those its
// rows in BlendVariantSpots.inc allow, and only its open vanilla starts
// count), the roll (fr::DecideBlendStart: seed,
// scene and entrance), and the briefcase veto after the pick
// (fr::BlendBriefcaseVeto). Then the steps below on the picked spot. Every
// write before the spawn is recorded (fr::BlendUndoPlan) and undone when any
// later step fails: 47 then starts at Freelancer's own start. One "blend
// start:" line (Missions) per load says what was decided, and one more once
// play starts says whether he blended in.
//
// Even starting locations makes the mod pick the start (fr::DecideBlendStart):
// uniformly over the map's N vanilla starts (fr::VanillaStartsOf), and over
// the M spots too while Start blended in is on. A vanilla pick other than the
// requested entrance swaps entrance ids so the picked spawn answers the
// request (ArrangeVanilla in BlendStart.cpp: not moved, its intro kept); the
// writes are read back and undone on any failure. Under Even, Freelancer's
// own override blend start is one of the N; only a spot picked on its load
// gives way to it.
//
// The full Patient Zero has a start table of its own (fr::VanillaStartsOf with its option) and no blend spots. Even:
// uniform over its open starts. Even off: an open requested start stays, and a closed one, which the start fix moved to
// the variant's default, goes to one of the open starts evenly (fr::DecideClosedStart). It also deletes what blends 47
// in at two of Hokkaido's starts, the spa chair and the morgue table (fr::VariantStartBlendsOf), so when 47 gets one of
// them (ArmOwnBlend: whatever the settings, under the spawn probe too), the setpiece is signaled as below from step 3
// on, with the spawn left where it is; he counts as there once he stands within fr::kBlendOwnStartReachMeters of it.
// The signal is the setpiece's own EnterSafeZoneNoAnim, not SetTrue on the map's bool that sends it: the clock knows
// that one, sends it once, and skips it when a visibility condition already entered.
//
// The blend start probe (probe_blend_start, "Start at each blend spot in turn", off by
// default) is a debug override of all that: every Freelancer mission takes
// the map's next found spot (on a map variant, the next one its rows allow),
// probe-only spots included (fr::BlendGradeProbeOnly: spots with an NPC
// within 3 m or on a map not yet tested in game, which the feature never
// offers; the log names why), ignoring the settings, the
// seed, the skip list,
// the own-blend-start gate and the veto, and logs every step below ("blend
// probe:" lines):
// 1. The spot: each of the map's spots has its setpiece looked up by entity
//    id in the loaded bricks (one not found is never picked; the probe logs
//    it). The feature picks among the found ones; the probe takes the map's
//    next found spot (a cursor per scene and variant, kept for the session, so each
//    restart takes the next one). The picked setpiece's world
//    transform is read, and its HIPS position (the ZHM5DisguiseSafeZoneEntity's
//    m_pSafeZoneOrigin) when the template has one; the HIPS position is the
//    target, else the setpiece root. Then, before the spawn: is a briefcase
//    expected in 47's hands at the start (RandomLoadout's read,
//    fr::JudgeBriefcaseExpected: a packed briefcase item; the mod's own
//    briefcase item does not count, as the loadout's blend hold keeps it back
//    while the entry is under way, EntryInProgress, and while 47 is blended)?
//    That picks the path (fr::ChooseBlendStart): none
//    expected, the target and EnterSafeZoneNoAnim at once (no hand-out wait);
//    one expected or unknown, the spot's floor hero point (the target's
//    rotation, the research's position) and, after the hand-out wait, the
//    animated entry DEBUG_EnterSafeZone, held or not; on a setpiece root
//    without DEBUG_EnterSafeZone, the target and EnterSafeZoneNoAnim after the
//    wait; on one without EnterSafeZoneNoAnim (Stand_Table_Drink), none
//    expected, the hero point and the animated entry at once. The input
//    signaled is the spot's own (fr::BlendSpotEntry: Stand_Table_Drink's is
//    EnterSafeZone_FrenchMartini).
// 2. Every ZHeroSpawn and every director's HeroSpawnBypass is found in one
//    walk; a director belongs to the spawn its bypass's m_rSpawner names
//    (fr::MatchBypassSpawner). The carrier (fr::ChooseBlendCarrier) is a
//    spawn that neither hangs off nor holds a setpiece, one without an intro
//    first. A third-tier carrier (its director has a spawn sequence) is
//    unhooked from its intro first: its own bypasses' m_rSpawner cleared
//    (logged before and after; the raw bytes kept for the undo, and a bypass
//    whose bytes cannot be read is not cleared), so OnSpawn ->
//    ActiveSpawnPoint -> SequenceDirector Play never fires; any not cleared,
//    "no carrier" (the cleared ones restored). 47 is then
//    traced every 0.5 s for 12 s, and if a sequence plays on him anyway, its
//    SequenceDirector is signaled Stop once. Its Orientation (the
//    herospawn template's spatial part, which the spawn takes 47's start from)
//    is moved there with WriteSpatialTransform, and entrance ids are
//    swapped (fr::PlanCarrierSwap) so the carrier answers the contract's
//    entrance. No carrier, or a move or an entrance write that does not read
//    back: logged, and every write so far undone.
// 3. Once 47 is there (HeroSpawn_Location, or readable for a moment), has
//    been readable for 1 s and no sequence plays on him (his state bits), the
//    setpiece's visibility conditions (fr::BlendVisibilityProperties, read
//    off the setpiece root) are set true: SetTrue on each ValueBool they name,
//    others logged and skipped. Leaving the blend needs them true. 0.5 s
//    later, unless that entered the setpiece (OnEntering, OnEntered or 47's
//    blend state bit: a condition's OnTrue may signal it), the root is
//    signaled its entry input, once only (a second signal can hand 47 a
//    second prop). On the briefcase paths the signal first waits for the
//    packed items' hand-out (RandomLoadout's hand-out watch,
//    fr::JudgeEntryWait): its OnDone, then 1 s for the briefcase that follows
//    it (or until 47 holds it), at most 6 s; nothing packed, no wait. The
//    entry is the path's (fr::ChooseBlendEntry); the briefcase check
//    (fr::JudgeHeroBriefcase, through RandomLoadout's reads) is logged at each
//    change, and a briefcase on the no-briefcase path as UNEXPECTED. The
//    animated entry (the prompt's EnterSafeZone) has 47 set the briefcase
//    down, as when the player blends in, where the no-anim entry sat him down
//    with it inside him.
//    Not entered 3 s after EnterSafeZoneNoAnim, the clock
//    reports its result and stops; after the animated entry it reports to 10 s,
//    with the briefcase check at each report. His position, distance to the spot and state bits are logged at
//    spawn and 1, 3 and 10 s after, his items at spawn and at the end, and
//    every OnEntering / OnEntered / InLoop / OnLeaving / OnLeft / ForceEject
//    from the setpiece's entities as it comes.
//
// The spawn probe (probe_hero_spawn, "Start at each spawn in turn", off by default) is a simpler debug override, ahead
// of all the above, the blend start probe included: every Freelancer mission starts 47 at the loaded scene's next hero
// spawn (fr::NextSpawnInTurn; a cursor per scene and variant, kept for the session), whatever the map or its variant,
// starts closed under the variant (fr::KnownSealedSpawns) included. Entrance ids are swapped as for a vanilla pick, so
// the picked spawn alone answers the contract's entrance; nothing is moved. "spawn probe:" lines say what was picked,
// the whole order, and after fr::kStartCheckPlaySeconds of play where 47 is against the picked spawn.
// Every engine step is guarded; the entry points catch everything.

#include "Feature.h"
#include "../core/BlendStart.h"
#include "../core/BlendStartPlan.h"
#include "../core/HeroStart.h" // fr::HeroSpawnFacts, fr::StartPoint

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class EventText;
struct AppliedVariant;

// The spawn probe's pick on one load, until its check (game thread; the entities live until the scene clears).
struct SpawnProbeWatch {
    std::string tag;   // "<scene label>, <variant>: spawn 3 of 10, <name> <id>", for the log
    size_t picked = 0; // index into the lists below, one entry per hero spawn
    std::vector<fr::HeroSpawnFacts> facts;
    std::vector<std::string> names;
    std::vector<ZEntityType**> points;     // the entity its position is read from
    double played = 0.0;                   // play seconds so far
    std::optional<fr::StartPoint> firstAt; // 47's first readable position in play, not in the sky
    double firstAfter = 0.0;               // play seconds when it was read
};

class BlendStart final : public Feature {
public:
    // 47's state bits as log text (*mask: the bits, empty when unread) and his items as log text (RandomLoadout).
    using StateRead = std::function<std::string(std::optional<uint64_t>* p_Mask)>;
    using InventoryRead = std::function<std::string()>;
    // Does 47 hold a briefcase now (RandomLoadout)?
    using BriefcaseRead = std::function<fr::HeroBriefcaseVerdict()>;
    // The packed items' hand-out this scene (RandomLoadout::BlendHandout), which the entry signal waits for.
    using HandoutRead = std::function<fr::BlendHandoutFacts()>;
    // Is a briefcase expected in 47's hands at the start (RandomLoadout::BlendBriefcaseExpected), before the spawn?
    using ExpectRead = std::function<fr::BriefcaseExpectation()>;

    BlendStart(StateRead p_State, InventoryRead p_Inventory, BriefcaseRead p_Briefcase, HandoutRead p_Handout,
               ExpectRead p_Expect)
        : m_State(std::move(p_State)), m_Inventory(std::move(p_Inventory)), m_Briefcase(std::move(p_Briefcase)),
          m_Handout(std::move(p_Handout)), m_Expect(std::move(p_Expect)) {}

    // At config load: probe_blend_start (p_Probe), probe_hero_spawn (p_SpawnProbe) and the Starting locations
    // settings.
    void Configure(bool p_Probe, bool p_SpawnProbe, const fr::BlendStartSettings& p_Settings) {
        m_On.store(p_Probe, std::memory_order_relaxed);
        m_SpawnProbeOn.store(p_SpawnProbe, std::memory_order_relaxed);
        m_Even.store(p_Settings.even, std::memory_order_relaxed);
        m_BlendOn.store(p_Settings.on, std::memory_order_relaxed);
        m_Chance.store(p_Settings.chance, std::memory_order_relaxed);
    }

    // Game thread, from the SetLoadingStage detour (after the map variants: their start fix comes first). p_Seed: the
    // scene's seed (RandomizerMod::m_SceneSeed); p_Variant: the map variant this load applied.
    void OnLoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context,
                        const std::optional<fr::SeedResolution>& p_Seed, const AppliedVariant& p_Variant) noexcept;

    // Game thread, at a scene clear (a restart allocates the scene again; under a probe it takes the next spot or
    // spawn).
    void OnSceneClear(const SceneClear&) noexcept override;

    // Game thread, every play-mode frame.
    void OnFrame(double p_GameSeconds) noexcept override;

    // Hot paths: one relaxed load while nothing is armed.
    bool EventsWanted() const noexcept { return m_EventsWanted.load(std::memory_order_relaxed); }
    bool OutputPinsOn() const noexcept override { return m_PinsOn.load(std::memory_order_relaxed); }

    // Is an entry under way: armed for this load, until 47's blend state bit shows or the clock gives up or is done
    // (or the scene clears)? RandomLoadout's blend hold keeps its briefcase item back while it is: the
    // entry signal goes frames before the blend state bit, and a briefcase given in between sits 47 down with it.
    bool EntryInProgress() const noexcept { return m_EntryPending.load(std::memory_order_relaxed); }

    // Any sent event: the game's HeroSpawn_Location.
    void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) noexcept override;

    // Any output pin: the setpiece's own (OnEntered and the like).
    bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& /*p_Data*/) noexcept override;

private:
    // probe_blend_start: the probe's "blend probe:" lines are written only while it is on.
    bool On() const { return m_On.load(std::memory_order_relaxed); }
    fr::BlendStartSettings Settings() const;
    void Disarm();
    void Arrange(ZEntitySceneContext* p_Context, const std::optional<fr::SeedResolution>& p_Seed,
                 const AppliedVariant& p_Variant);
    // probe_hero_spawn: starts 47 at the scene's next hero spawn (p_Loaded: the loaded scene's path).
    void ArrangeSpawnProbe(const TArray<SBrickAllocationInfo>& p_Bricks, const std::string& p_Loaded,
                           const std::optional<fr::Guid>& p_Requested, const std::string& p_RequestedText,
                           const AppliedVariant& p_Variant);
    // After Arrange: when the start 47 gets is one the map blends him in at and the loaded variant breaks that blend
    // (fr::VariantStartBlendsOf), arms the entry there. Whatever the settings, the spawn probe's loads included.
    void ArmOwnBlend(ZEntitySceneContext* p_Context, const AppliedVariant& p_Variant);
    // Starts the clock and the watches for m_Path's entry on the setpiece. p_IntroDirectors: a third-tier carrier's.
    void ArmEntry(ZEntityType** p_Setpiece, std::vector<ZEntityType**> p_Watch, bool p_ThirdTier,
                  std::vector<ZEntityType**> p_IntroDirectors, const std::string& p_Requested);
    // The spawn probe's check after fr::kStartCheckPlaySeconds of play.
    void StepSpawnProbe(double p_GameSeconds);
    // The feature's line once play starts (not in probe mode), once per load.
    void LogOutcome(const std::string& p_What);
    void Step(double p_GameSeconds);
    std::string HeroText(std::optional<fr::StartPoint>* p_At);
    void SetVisibilityConditions();

    StateRead m_State;
    InventoryRead m_Inventory;
    BriefcaseRead m_Briefcase;
    HandoutRead m_Handout;
    ExpectRead m_Expect;
    std::atomic<bool> m_On {false};           // probe_blend_start
    std::atomic<bool> m_SpawnProbeOn {false}; // probe_hero_spawn
    std::atomic<bool> m_Even {true};
    std::atomic<bool> m_BlendOn {true};
    std::atomic<double> m_Chance {0.35};

    // The next spot per scene and map variant ("<lower-case scene path>|<option>", the option empty without one), for
    // the session.
    std::map<std::string, size_t> m_Cursor;
    // The spawn probe's next spawn, keyed alike.
    std::map<std::string, size_t> m_SpawnCursor;

    std::optional<SpawnProbeWatch> m_SpawnWatch; // this load's, until its check (game thread)

    // This load (game thread).
    bool m_Armed = false;
    bool m_Probe = false;         // this load is the probe's (else the feature's)
    bool m_OwnStart = false;      // the blend is the start's own (ArmOwnBlend): nothing was moved
    bool m_OutcomeLogged = false; // the feature's outcome line was written
    std::string m_Spot;           // the spot, for the log ("<scene label> <spot name> <id>")
    std::string m_OutcomeTag;     // "<scene label>: <spot name> <id>", the feature's outcome line
    fr::StartPoint m_Target {};   // where the carrier was moved (the hero point, the HIPS position, else the root)
    fr::StartPoint m_Hips {};     // the HIPS position, else the root (the animated entry's reach is measured from it)
    fr::StartPoint m_Root {};     // the setpiece root
    fr::BlendStartPath m_Path = fr::BlendStartPath::NoAnimNow; // fr::ChooseBlendStart's, at the move
    fr::BlendSpotPins m_Pins = fr::kBlendDefaultPins;          // the spot's root entry inputs (fr::BlendSpotEntry)
    fr::BlendStartClock m_Clock;
    double m_Played = 0.0;                            // play seconds since armed
    bool m_BlendBitSeen = false;                      // 47's state bits said "blend spot" at some point
    std::optional<double> m_SignalAt;                 // m_Played at the first signal
    std::optional<fr::HeroBriefcase> m_LastBriefcase; // the briefcase check last logged (a line at each change)
    std::optional<fr::EntryWait> m_LastWait;          // the hand-out wait's verdict last logged (a line at each change)
    std::optional<double> m_LateWatch; // feature, not in by the last report: watch his blend bit until this m_Played
    std::string m_LateOutcome;         // the "did NOT blend in" outcome written when m_LateWatch runs out

    // Shared with the hooks.
    std::atomic<bool> m_EventsWanted {false};
    std::atomic<bool> m_PinsOn {false};
    std::atomic<bool> m_EntryPending {false}; // EntryInProgress
    std::atomic<bool> m_SpawnEvent {false};   // HeroSpawn_Location came
    std::atomic<bool> m_Entered {false};      // the setpiece's OnEntered came
    std::atomic<bool> m_Entering {false};     // the setpiece's OnEntering came
    std::atomic<uint32_t> m_PinLines {0};
    std::mutex m_Mutex;
    ZEntityType** m_Setpiece =
        nullptr; // the setpiece's root, signaled (written under m_Mutex; the game thread reads it)
    std::vector<ZEntityType**> m_Watch;          // the setpiece's entities, sorted (under m_Mutex)
    std::vector<ZEntityType**> m_IntroDirectors; // a third-tier carrier's SequenceDirectors (under m_Mutex)
    std::string m_Requested;                     // the requested entrance as text (under m_Mutex)
};
