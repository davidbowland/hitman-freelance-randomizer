#pragma once

// Pure part of blend starts (randomizer/mod/BlendStart.h; the decision in
// BlendStartPlan.h) and of the blend start probe (probe_blend_start,
// "Start at each blend spot in turn"): 47 starts a Freelancer mission already
// blended in at a HIPS setpiece, in his suit.
//
// A load takes one of its map's blend spots (BlendSpots, from the research's
// blend spot table: the spots graded "clean" or "trespass-ok"; the feature's
// pick, or under the probe the next one), picks a hero spawn to carry 47
// there (ChooseBlendCarrier: not hanging off or holding a setpiece; one with
// an intro sequence last, unhooked from its director first), moves it onto
// the setpiece, swaps entrance ids so the carrier
// answers the contract's entrance (PlanCarrierSwap), and once 47 is there
// sets the setpiece's visibility conditions true (BlendVisibilityProperties)
// and, unless that already entered it (a condition's OnTrue may enter the
// setpiece, as Hokkaido's VBB_HMStartedAsNinja does), signals its entry
// input, once (BlendStartClock; which input: ChooseBlendEntry).
//
// A briefcase in 47's hands changes the entry: the no-anim entry sits him
// down with it, and on Mumbai the ICA Briefcase the game gave him at spawn
// (holding a packed Oil Canister) ended up inside him on the bench. That
// briefcase is made natively by evergreen_setup's
// "EvergreenGearPersistenceHelper" at its Process input, after the last packed
// id (docs/research/blend-starts/briefcase-holdback.md). Whether one is
// expected is decided before the spawn, when the carrier is moved
// (JudgeBriefcaseExpected, from the departure's packed items; the mod's own
// briefcase item is held back by the loadout's blend hold while the entry is
// under way and while 47 is blended, so it does not count; ChooseBlendStart):
// none expected, the carrier stands on the setpiece root and the no-anim
// entry goes at once; one expected (or unknown), the
// carrier stands on the spot's floor hero point, the entry signal waits for
// the packed items' hand-out to finish (JudgeEntryWait: its OnDone and a short
// settle for that briefcase, at most kBlendHandoutWaitSeconds), and the
// animated entry goes (ChooseBlendEntry): 47 sets the briefcase down, as when
// the player blends in, or walks in from the floor without one.

#include "Guid.h"
#include "HeroStart.h" // StartPoint

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

enum class BlendGrade : uint8_t {
    Clean,        // no requirement or the suit's, public, no NPC on it
    TrespassOk,   // the same, in a trespassing area
    NpcProbeOnly, // no requirement, but an NPC within 3 m (and >= 0.7 m): only the probe cycles through it
    // clean or trespass-ok by the research, on a map not yet swept in game: only the probe cycles through it until a
    // sweep moves it to Clean or TrespassOk (or the skip list). No row has it now (New York's were swept 2026-12-02).
    UntestedProbeOnly,
};

// "clean", "trespass-ok", "probe only (NPC within 3 m)", "probe only (map not tested in game)": a probe-only name
// says why.
std::string_view BlendGradeName(BlendGrade grade);

// Whether only the probe (probe_blend_start) takes spots of this grade: NpcProbeOnly, UntestedProbeOnly. The
// feature (Even, Chance) never offers them (EligibleBlendSpots, BlendStartPlan.h).
bool BlendGradeProbeOnly(BlendGrade grade);

// One blend spot: a HIPS (or LIP) setpiece placed in a map's bricks.
struct BlendSpot {
    std::string_view map;      // "Mumbai"
    std::string_view sceneKey; // "mongoose": the scenes scene_<key>_mild_*.entity and scene_<key>_hot_*.entity
    std::string_view brick;    // the brick the research found it in ("scenario_mongoose.brick"), for the log
    uint64_t id;               // the setpiece instance's entity id in that brick
    std::string_view name;
    BlendGrade grade;
    StartPoint hero; // the research's hero point (the setpiece's HIPS position), for the log
};

// The 51 blend spots, map by map in the research table's order, then Haven's 6 spots of the inventory's "npc" grade (no
// requirement; swept in game 2026-12-02: 3 Clean, 3 left NpcProbeOnly and on the skip list), then New York's 7 (all
// Clean, swept in game 2026-12-02; BlendSpots.inc says which it leaves out), then 5 on Paris, Marrakesh, Berlin and
// Chongqing (Clean, probed in game 2026-12-02), then 78 probe-only candidates on every map (2026-12-02, the 0.7 m rule;
// BlendSpots.inc says which it leaves out). Left out: the 12 spots an existing game
// start drives (inventory_mild.tsv's vanilla_start / nearest_start: they duplicate the game's own starts; Chongqing,
// Berlin and Ambrose Island keep none), two a story drives (Hokkaido's 5eaa958e480121cf Ninja_Pose, the _Vintor_A
// cinematic; Mendoza's 00ed2af11f71241c railing, the Diana briefing), and Haven's two "npc" spots named START LOCATION
// (42cb2540534948a6; bf3a5ae53e2bc231, the sunbed '47 Spawned in Pool' drives).
std::span<const BlendSpot> BlendSpots();

// The scene key of a scene path ("assembly:/.../scene_mongoose_mild_ludo.entity": "mongoose"), any case; empty
// when the path names no scene_<key>_mild_ or scene_<key>_hot_ file.
std::string BlendSceneKey(std::string_view scenePath);

// The spots of a scene (indices into spots, in order), by its scene key.
std::vector<size_t> BlendSpotsOfScene(std::string_view scenePath, std::span<const BlendSpot> spots = BlendSpots());

// The spot this load takes: cycling from cursor (any number; taken modulo the
// scene's spot count) over the scene's spots, skipping the ones whose setpiece
// was not found (found[i] for the scene's spot i).
struct BlendSpotPick {
    std::optional<size_t> spot;  // index into the scene's spots; empty: none found (or none at all)
    std::vector<size_t> skipped; // the scene's spots passed over (not found), in the order tried
    size_t nextCursor = 0;       // the cursor for the next load: the spot after the one taken
};

BlendSpotPick PickBlendSpot(size_t cursor, std::span<const bool> found);

// The setpiece instance's properties naming its visibility conditions (arrays of entity references): the
// setpiece helper's m_aValuesconditionsvisible and m_aValuesothercond, and VisibilityConditions (wrappers such
// as Psychiatrist_Session and Sit_Bed). Leaving the blend needs them true (its exit button's
// ValueBool_OtherConditions_Visible), and a story start sets them with SetTrue as it signals EnterSafeZoneNoAnim; the
// blend start does the same.
std::span<const std::string_view> BlendVisibilityProperties();

// A visibility condition of this class (as the engine names it) is a ValueBool taking SetTrue: ZValueBool,
// ZValueBool_Basic (or ZValueBoolBasic), ZValueBool_Set; any case. Operations, polls, inverted conditions and the
// like are not (they are skipped; the probe logs them).
bool BlendConditionTakesSetTrue(std::string_view className);

// The hero spawns whose own start puts 47 on a setpiece, by the herospawn
// instance's entity id: never a carrier. The vanilla blend starts (their spawn
// hangs off the setpiece, the setpiece off the spawn, or the spawn's director
// enters it: Chongqing's Rat_Entrance_Sign, Sgail's Default Effigy, Miami's
// Start_Main Expo Entrance, Sapienza's MainSquare_HeroSpawn, Haven's 47 HUT and
// Pool) and Freelancer's
// override NoAnim blend starts (Bangkok, Berlin, Dartmoor, Mendoza; the
// entrances in BlendStartPlan.h's IsFreelancerOwnBlendEntrance).
std::span<const uint64_t> KnownBlendStartSpawns();

// One hero spawn of the loaded scene, as the blend start reads it.
struct CarrierFacts {
    uint64_t id = 0;                 // the herospawn instance's entity id in its brick (0: unread)
    std::optional<Guid> entrance;    // m_sRepositoryId; empty when unreadable
    bool orientation = false;        // its spatial template mate (Orientation), the one moved, was found
    size_t directors = 0;            // HeroSpawnBypass entities (of a director template) whose m_rSpawner names it
    size_t directorsWithIntro = 0;   // of those, with a spawn sequence (or whose sequences could not be read)
    bool parentedToSetpiece = false; // its Orientation hangs off a setpiece (Sgail, Miami)
    bool parentOfSetpiece = false;   // the picked setpiece hangs off it (Chongqing)
};

enum class CarrierKind : uint8_t {
    Bare,         // no director at all
    NoSequence,   // directors, none with a spawn sequence
    WithSequence, // directors with a spawn sequence: their bypasses are unhooked (m_rSpawner cleared)
};

// "no director", "a director without a spawn sequence", "a director with a spawn sequence (unhooked)".
std::string_view CarrierKindText(CarrierKind kind);

struct CarrierChoice {
    std::optional<size_t> spawn; // index into the spawns; empty: none can carry
    CarrierKind kind = CarrierKind::Bare;
    std::string why; // when none: what ruled each spawn out, counted
};

// The carrier: a spawn whose entrance was read, whose Orientation was found,
// not parented to a setpiece, not holding the picked setpiece, not a known
// vanilla blend start (KnownBlendStartSpawns). By tier: no director, else
// directors without a spawn sequence, else directors with one (the blend start
// unhooks their ZHeroSpawnBypass from the spawn, so its OnSpawn ->
// ActiveSpawnPoint -> SequenceDirector Play never fires; the intro would play
// at the moved spot with world-space camera curves). Within a tier, one
// already answering the requested entrance (no swap), then the first.
CarrierChoice ChooseBlendCarrier(std::span<const CarrierFacts> spawns, const std::optional<Guid>& requested,
                                 std::span<const uint64_t> knownBlendStarts = KnownBlendStartSpawns());

// One entrance id to write into a spawn.
struct EntranceWrite {
    size_t spawn = 0;
    Guid entrance;
};

// An entrance id no contract requests ("fee1b1e0-0000-4000-8000-000000000047"): a spawn answering the requested
// entrance beside a carrier that answers it already takes it when no other entrance was read.
inline constexpr Guid kParkedEntrance {0xfee1b1e0, 0x0000, 0x4000, {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x47}};

// The writes that make the carrier the only spawn answering the requested
// entrance: the carrier takes the requested id, and every other spawn
// answering it takes the carrier's old id (an entrance swap, as the start
// fix's sealed swap). When the carrier answers it already (a map variant's
// start fix re-pointed it), every other spawn answering it (a duplicate the
// fix left, sealed or not) takes the first other entrance read, else
// kParkedEntrance. Empty when the carrier alone answers it, or its own
// entrance is unread (the carrier's write comes first). Afterwards exactly
// one spawn answers the request (AnsweringAfter).
std::vector<EntranceWrite> PlanCarrierSwap(std::span<const std::optional<Guid>> entrances, size_t carrier,
                                           const Guid& requested);

// How many spawns answer the requested entrance once the writes are made.
size_t AnsweringAfter(std::span<const std::optional<Guid>> entrances, std::span<const EntranceWrite> writes,
                      const Guid& requested);

// Whether, once the writes are made, the carrier and no other spawn answers the requested entrance (the check the
// mod makes before writing; false fails the start).
bool OnlyCarrierAnswersAfter(std::span<const std::optional<Guid>> entrances, std::span<const EntranceWrite> writes,
                             size_t carrier, const Guid& requested);

// A hero spawn as a director's ZHeroSpawnBypass may name it in m_rSpawner: the ZHeroSpawn itself, or the root of
// the herospawn template instance holding it (addresses; 0 when none).
struct SpawnLinks {
    uintptr_t spawn = 0;
    uintptr_t owner = 0;
};

struct BypassMatch {
    std::optional<size_t> spawn; // index into the spawns; empty: matched none
    bool viaTemplate = false;    // m_rSpawner named the spawn's template root, not the ZHeroSpawn
    std::string why;             // when none
};

// The spawn a bypass's m_rSpawner (spawner) names: the ZHeroSpawn itself first; else a template root that holds
// exactly one spawn and is not a loaded brick's root (a spawn placed straight in a brick has the brick root as its
// owner, which other entities also name). Never the spawn's Orientation.
BypassMatch MatchBypassSpawner(uintptr_t spawner, std::span<const SpawnLinks> spawns,
                               std::span<const uintptr_t> brickRoots);

// Play seconds with 47 readable before he counts as spawned when no
// HeroSpawn_Location came (a spawn without a director sends none).
constexpr double kBlendSpawnSettleSeconds = 0.5;
// Play seconds in a row with 47 readable before the signal (an intro sets his
// sequence bit a moment after he becomes readable).
constexpr double kBlendSignalSettleSeconds = 1.0;
// Play seconds after the visibility conditions are set true before the signal:
// a condition's OnTrue may enter the setpiece itself (then no signal).
constexpr double kBlendConditionsSettleSeconds = 0.5;
// Play seconds to wait for 47 (or for his intro to end) before giving up.
constexpr double kBlendSpawnWaitSeconds = 30.0;
// A start's own blend (BlendStartPlan.h, VariantStartBlendsOf): 47 counts as there only this close (m) to the spawn. He
// is first readable at the scene's placeholder, far off, for a moment.
constexpr double kBlendOwnStartReachMeters = 3.0;
// Seconds after the start (the signal, or the conditions when they entered the
// setpiece): the reports. Not entered by the second one after EnterSafeZoneNoAnim,
// the clock ends there (the entry is never signaled twice: a second one can
// hand 47 a second prop).
constexpr double kBlendReportSeconds[] = {1.0, 3.0, 10.0};
constexpr double kBlendEnterWaitSeconds = 3.0;
// The third tier's trace (47's sequence bit and position, to see whether an intro still plays): every this many
// play seconds, for the first kBlendTraceSeconds.
constexpr double kBlendTraceEverySeconds = 0.5;
constexpr double kBlendTraceSeconds = 12.0;

// --- a briefcase in 47's hands --------------------------------------------------------
//
// What the mod can see of it, without new reverse engineering:
// - evergreen_setup's "Hero Holding Suitcase" (a1361b9db769df3d), the game's
//   own condition (its OnTrue -> Once -> Evergreen_Gear_SuitcasePickup): its
//   m_bValue when the class has one, and its OnTrue / OnFalse pins this scene;
// - the item events: ICA Briefcases (kIcaBriefcaseId) 47 carries by the item
//   ledger (ItemPickedUp and the like).
struct HeroBriefcaseFacts {
    bool conditionFound = false;        // "Hero Holding Suitcase" was found in this scene
    std::optional<bool> conditionValue; // its m_bValue now (empty: not read)
    std::optional<bool> conditionPin;   // its last OnTrue (true) or OnFalse (false) this scene (empty: none came)
    size_t ledgerBriefcases = 0;        // ICA Briefcases 47 carries by the item events
};

enum class HeroBriefcase : uint8_t {
    No,      // no source says he holds one
    Holding, // a source says he holds one
    Unknown, // no source to ask (the condition not found, and no briefcase in the item events)
};

// "no briefcase", "HOLDS A BRIEFCASE", "unknown".
const char* HeroBriefcaseName(HeroBriefcase held);

struct HeroBriefcaseVerdict {
    HeroBriefcase held = HeroBriefcase::Unknown;
    std::string why; // the sources, for the log
};

// Holding when any source says so: the condition's value or its last pin true,
// or a briefcase in the item events. A wrong "holding" only costs the animated
// entry; a wrong "no" sits 47 down with a briefcase, so any one source is enough. No
// when the condition was found (no OnTrue since the scene started counts as
// not held) or the value was read, and nothing says held. Else Unknown.
HeroBriefcaseVerdict JudgeHeroBriefcase(const HeroBriefcaseFacts& facts);

// --- which entry input the blend start signals ------------------------------------------------
//
// The setpiece root's entry inputs (every HIPS / LIP root in the research's template dumps:
// docs/research/blend-starts/hips_tmpl.txt:135-138, random-starts/blend/tmpl_lip_roleplay_lean.txt:57-59,
// random-starts/blend/tmpl_railings_and_helpers.txt:61,112, random-starts/unblend/spot_tmpls.txt):
// - EnterSafeZoneNoAnim -> SetpieceHelper_*_Logic EnterSafeZoneNoAnim -> HM5DisguiseSafeZone01
//   (ZHM5DisguiseSafeZoneEntity) EnterSafeZoneNoAnim: 47 is put straight into the loop. On the newspaper and
//   tablet templates the root also sends it to HeroAccessoryItemAction AttachRightHand.
// - DEBUG_EnterSafeZone -> SetpieceHelper_*_Logic DEBUG_EnterSafeZone -> HM5DisguiseSafeZone01 EnterSafeZone
//   (random-starts/blend/tmpl_logic.txt:322; tmpl_focusedinteraction_logic.txt:253 for LIP). That is the same
//   native input the player's prompt ends in: Subaction_BlendIn Completed -> HM5DisguiseSafeZone01 EnterSafeZone
//   (tmpl_logic.txt:294; LIP: Subaction_EnterFocusedInteraction Completed, tmpl_focusedinteraction_logic.txt:241).
//   The prompt itself (the Subaction) is not exposed on the root; only this pin reaches the animated entry. The
//   props then come from the animation's events (helper ObjectEvent01 -> AttachRightHand, hips_tmpl.txt:120),
//   not from the root.
// Caveats from the data: the prompt is gated by SetpieceHelper_HasValidItem (HasInvalidItem, "Visible Items Not
// Allowed", tmpl_logic.txt:12,87: items in hands that cannot be holstered), so the game never plays this entry
// with a briefcase in hand by itself; DEBUG_EnterSafeZone bypasses that gate, and what the animation does with
// the briefcase is for the game test.
//
// Not every template's root has both inputs, so the pins are per template (BlendSpotEntry):
// - Setpiece_Hips_Stand_Table_Drink (002E8BEA9BE908E2, spot_tmpls.txt:1-78; Isle of Sgail) has NO
//   EnterSafeZoneNoAnim: its root forwards only EnterSafeZone_FrenchMartini -> helper DEBUG_EnterSafeZone (and
//   DEBUG_ExitSafeZone). An EnterSafeZoneNoAnim signal there goes nowhere and 47 stays standing; its one entry is the
//   animated one, under that name. The glass is the template's own (no item needed).
// - setpiece_hips_lie_deckchair_b (Haven) has only DEBUG_EnterSafeZone.
// - Setpiece_HIPS_Kneel_Leaves (Whittleton Creek, Dartmoor), Setpiece_Hips_Meditate_Ground and
//   Setpiece_Opulent_Hips_Lie_Massage (Haven) have only EnterSafeZoneNoAnim: an animated signal does nothing.
// - Every other template the blend spots use has both.
enum class BlendEntry : uint8_t {
    NoAnim,   // EnterSafeZoneNoAnim
    Animated, // DEBUG_EnterSafeZone (the prompt's EnterSafeZone), or the template's own name for it
};

// The generic input's name: "EnterSafeZoneNoAnim", "DEBUG_EnterSafeZone" (a spot's own: BlendSpotEntryPin).
const char* BlendEntryInput(BlendEntry entry);

// A setpiece root's entry inputs, by name; null: the root has no such input.
struct BlendSpotPins {
    const char* kind = "";          // the template kind matched in the spot's name, lower case ("stand_table_drink")
    const char* noAnim = nullptr;   // the no-anim entry (EnterSafeZoneNoAnim)
    const char* animated = nullptr; // the animated entry (DEBUG_EnterSafeZone, EnterSafeZone_FrenchMartini)
};

// Both inputs, as most templates have them (also the mod's fallback for a spot of an unknown template).
inline constexpr BlendSpotPins kBlendDefaultPins {"default", "EnterSafeZoneNoAnim", "DEBUG_EnterSafeZone"};

// The spot's root inputs, by its setpiece name (any case): the template kind is found in the name (the blend spots are
// named after their template, "Setpiece_Hips_Stand_Table_Drink_05"). Empty for a name of no known kind, so a spot of a
// new template has to be added here (a test runs every BlendSpots.inc row through it).
std::optional<BlendSpotPins> BlendSpotEntry(std::string_view spotName);

// The input to signal for the entry on these pins: its own one, else the other (the only one the root has).
const char* BlendSpotEntryPin(const BlendSpotPins& pins, BlendEntry entry);

// --- a briefcase expected, decided before the spawn ----------------------------------------
//
// At eLoading_SceneAllocated, when the carrier is moved, 47 has nothing yet. What will put a briefcase in his hands
// at the start: a packed briefcase item (the departure's InventoryItems judged with the loadout's briefcase rule,
// fr::IsBriefcaseItem: the game hands it out inside an ICA Briefcase, or puts a long melee weapon like the croquet
// mallet on his back, which counts as expected too). The mod's own briefcase delivery (the random
// loadout with random_loadout_holsterable_only off) does not count: the loadout's blend hold (fr::JudgeBlendHold) keeps
// it back while the blend start's entry is under way and then while 47 is blended, so it is only named in the log.
enum class BriefcaseExpected : uint8_t { No, Yes, Unknown };

// "no", "yes", "unknown".
const char* BriefcaseExpectedName(BriefcaseExpected expected);

struct BriefcaseExpectFacts {
    std::optional<std::string> unread;         // why the packed items could not be judged; empty: judged
    std::vector<std::string> packedBriefcases; // the packed briefcase items, by name
    size_t packedUnjudged = 0;                 // packed ids not in pro.repo
    bool modDelivers = false;                  // the mod may deliver a briefcase item this mission (log only)
    std::optional<std::string> modBriefcase;   // the briefcase item the mod's plan picks, when made (log only)
};

struct BriefcaseExpectation {
    BriefcaseExpected expected = BriefcaseExpected::Unknown;
    std::string why; // for the log
};

// Yes: a packed briefcase item. Else Unknown: the packed items unread, or a packed id not in pro.repo. Else No. The
// mod's own briefcase item never makes it Yes (the loadout's blend hold keeps it out of the blend); it is noted.
BriefcaseExpectation JudgeBriefcaseExpected(const BriefcaseExpectFacts& facts);

// How this load starts 47 on the setpiece.
enum class BlendStartPath : uint8_t {
    NoAnimNow,            // no briefcase expected: the setpiece root, EnterSafeZoneNoAnim with no hand-out wait
    AnimatedAfterHandout, // one expected (or unknown): the floor hero point, the hand-out wait, DEBUG_EnterSafeZone
    NoAnimAfterHandout,   // the same on a root without DEBUG_EnterSafeZone: the root, the wait, EnterSafeZoneNoAnim
    AnimatedNow,          // none expected, on a root without EnterSafeZoneNoAnim: the hero point, the animated entry
                          // with no hand-out wait
};

// "no-anim entry at once", "animated entry after the hand-out", "no-anim entry after the hand-out",
// "animated entry at once".
const char* BlendStartPathName(BlendStartPath path);

// The research's hero point is used only this close to the setpiece root (a farther one is taken as wrong data).
constexpr double kBlendHeroPointMaxDistance = 3.0;

struct BlendStartChoice {
    BlendStartPath path = BlendStartPath::NoAnimNow;
    bool heroPoint = false; // the carrier stands on the spot's hero point (else on the target, as before)
    std::string why;        // for the log
};

// expected: JudgeBriefcaseExpected's verdict; pins: BlendSpotEntry's; heroPointDistance: the spot's hero point's
// distance from the setpiece root (empty: the spot has none). No: NoAnimNow on the root, or AnimatedNow on the hero
// point when the root has no no-anim entry. Yes or Unknown: AnimatedAfterHandout on the hero point, or
// NoAnimAfterHandout on the root when the root has no animated entry. The hero point is used when the spot has one
// within kBlendHeroPointMaxDistance (else the root).
BlendStartChoice ChooseBlendStart(BriefcaseExpected expected, const BlendSpotPins& pins,
                                  std::optional<double> heroPointDistance);

struct BlendEntryChoice {
    BlendEntry entry = BlendEntry::NoAnim;
    std::string why; // for the log: "animated entry: 47 holds a briefcase", ...
};

// The entry the path chose, and why, given the briefcase check on the signal's frame: NoAnimNow and
// NoAnimAfterHandout EnterSafeZoneNoAnim (a briefcase held is noted as unexpected or unavoidable);
// AnimatedAfterHandout DEBUG_EnterSafeZone, held or not (47 stands on the floor, so the animation looks natural);
// AnimatedNow the animated entry (the root has no other).
BlendEntryChoice ChooseBlendEntry(BlendStartPath path, HeroBriefcase held);

// The prompt's reach: Subaction_BlendIn's float 0xB44AE60B (1.5, tmpl_logic.txt:110) read as its interaction
// range (unverified). 47 farther than this from the HIPS position when the animated entry is signaled is logged
// as a warning; the signal still goes (the hero point is about 1 m from it, so it should not happen).
constexpr double kBlendAnimatedEntryReach = 1.5;

// --- waiting for the packed items' hand-out ------------------------------------------------
//
// The packed items come from evergreen_setup's "Inventory items" one id at a time (RandomLoadout's hand-out watch);
// after the last id (its OnDone) the game makes the packed briefcase and puts it in 47's hands
// (docs/research/blend-starts/briefcase-holdback.md). On Miami the probe signaled EnterSafeZoneNoAnim while items
// #6-#9 were still being handed out; OnDone came 0.8 s later and "Hero Holding Suitcase" OnTrue 0.2 s after that,
// with 47 already blended. So once the signal would go, it waits: for OnDone, then kBlendHandoutSettleSeconds
// (or until 47 holds the briefcase, whichever first), at most kBlendHandoutWaitSeconds.

// Game seconds after the hand-out's OnDone before the signal, for the briefcase that follows it.
constexpr double kBlendHandoutSettleSeconds = 1.0;
// Game seconds the signal waits for the hand-out at most (counted from when it would otherwise have gone).
constexpr double kBlendHandoutWaitSeconds = 6.0;

// The packed items' hand-out this scene, as RandomLoadout reads it.
struct BlendHandoutFacts {
    std::optional<size_t> packed = 0; // the departure's InventoryItems; empty: unknown (waited for)
    size_t handedOut = 0;             // ids "Inventory items" handed out so far
    std::optional<double> sinceDone;  // game seconds since its OnDone (empty: none yet)
    bool stalled = false;             // the hand-out watch reported a stall
};

// "packed 9, handed out 7, no OnDone yet", "packed 9, handed out 9, OnDone 0.3 s ago, STALLED", for the log.
std::string DescribeBlendHandout(const BlendHandoutFacts& facts);

enum class EntryWait : uint8_t {
    Wait,            // the hand-out has not finished: no signal yet
    Settle,          // OnDone came: the briefcase may still follow
    GoNothingPacked, // nothing packed: no wait
    GoBriefcase,     // 47 holds a briefcase (it came): the animated entry now
    GoSettled,       // kBlendHandoutSettleSeconds after OnDone
    GoStalled,       // the hand-out stalled (no OnDone will come)
    GoTimeout,       // kBlendHandoutWaitSeconds waited without the hand-out finishing
};

// waited: game seconds since the signal would otherwise have gone. In order: nothing packed; a briefcase held;
// settled; the cap; stalled; settling; else wait.
EntryWait JudgeEntryWait(const BlendHandoutFacts& facts, double waited, HeroBriefcase briefcase);
// The signal goes now (a Go verdict).
bool EntryWaitGoes(EntryWait wait);
// For the log: "waiting for the packed items' hand-out (its OnDone)", ...
const char* EntryWaitName(EntryWait wait);

// Why the clock gave up (BlendStartStep::giveUp).
enum class BlendGiveUp : uint8_t {
    NeverReadable,  // 47 was not there, or not readable for a second in a row, within kBlendSpawnWaitSeconds
    SequenceStayed, // 47 was readable, but a sequence still played on him after kBlendSpawnWaitSeconds
};

// What a frame of the blend start does (BlendStartClock::Advance).
struct BlendStartStep {
    bool trace = false;                // the third tier's trace line (from the first frame, every 0.5 s for 12 s)
    bool stopIntro = false;            // the third tier: a sequence plays on 47 after all; stop it (once)
    bool spawned = false;              // 47 counts as spawned this frame: the spawn report (position, inventory)
    bool conditions = false;           // set the visibility conditions true now
    bool enteredByConditions = false;  // they entered the setpiece (no signal); the reports count from here
    bool handoutWait = false;          // the signal would go now: the wait for the hand-out starts this frame
    std::optional<EntryWait> wait;     // while waiting (and on the signal's frame): JudgeEntryWait's verdict
    bool signal = false;               // signal the entry input now (once per load): entry says which
    BlendEntryChoice entry;            // with signal: which entry input, and why
    std::optional<double> report;      // a report (position, state) this many seconds after the start
    bool last = false;                 // the last report (with the inventory and the result); the clock is done
    std::optional<std::string> giveUp; // why the clock stopped without signaling
    BlendGiveUp giveUpKind = BlendGiveUp::NeverReadable; // with giveUp: which of the two
};

// The blend start's clock over play frames, once the carrier is in place.
class BlendStartClock {
public:
    // thirdTier: a third-tier carrier (its bypass unhooked) traces 47 (BlendStartStep::trace), and a sequence seen
    // on him asks once for the director's Stop (BlendStartStep::stopIntro). path: ChooseBlendStart's (NoAnimNow and
    // AnimatedNow signal once the conditions settle, with no hand-out wait).
    explicit BlendStartClock(bool thirdTier = false, BlendStartPath path = BlendStartPath::NoAnimNow)
        : m_Path(path), m_Trace(thirdTier), m_StopIntro(thirdTier) {}

    // dt: this frame's game seconds; spawnEvent: HeroSpawn_Location came (now or before); heroReadable: 47's
    // position is readable this frame; introActive: a sequence plays on 47; entered: the setpiece said OnEntered,
    // OnEntering, or 47's state bits say he is in a blend spot (now or before); briefcase: JudgeHeroBriefcase's
    // verdict this frame; handout: the packed items' hand-out now (the default: nothing packed, no wait). Once the
    // conditions have settled, the signal goes at once (NoAnimNow, AnimatedNow) or waits for the hand-out (the
    // other paths: JudgeEntryWait; entered meanwhile still counts as entered by the conditions). The path picks the
    // entry (ChooseBlendEntry, with the verdict on the signal's frame for the log). Either way the conditions are set
    // and one signal goes. After the animated entry the reports run to the last one even when not entered by
    // kBlendEnterWaitSeconds (its animation takes longer); still never a second signal.
    BlendStartStep Advance(double dt, bool spawnEvent, bool heroReadable, bool introActive, bool entered,
                           HeroBriefcase briefcase = HeroBriefcase::No, const BlendHandoutFacts& handout = {});

    bool Done() const { return m_Phase == Phase::Done; }
    bool Signaled() const { return m_Signaled; }
    // The entry signaled (meaningful once Signaled()).
    BlendEntry Entry() const { return m_Entry; }
    bool EnteredByConditions() const { return m_ByConditions; }
    // Game seconds the signal has waited for the hand-out (meaningful from BlendStartStep::handoutWait on).
    double HandoutWaited() const { return m_HandoutWaited; }
    // Trace lines are still to come (the blend start keeps ticking after Done for them).
    bool Tracing() const { return m_Trace && m_Played < kBlendTraceSeconds; }

private:
    enum class Phase : uint8_t { WaitSpawn, WaitIntro, Conditions, Handout, Watch, Done };

    Phase m_Phase = Phase::WaitSpawn;
    BlendStartPath m_Path = BlendStartPath::NoAnimNow;
    double m_Waited = 0.0;        // WaitSpawn / WaitIntro: play seconds waited
    double m_HandoutWaited = 0.0; // Handout: seconds the signal has waited for the hand-out
    double m_Readable = 0.0;      // play seconds in a row with 47 readable
    double m_Since = 0.0;         // Conditions: seconds since they were set; Watch: seconds since the start
    size_t m_Reports = 0;         // reports given
    bool m_Signaled = false;
    BlendEntry m_Entry = BlendEntry::NoAnim;
    bool m_ByConditions = false;
    bool m_Trace = false;
    bool m_StopIntro = false;
    bool m_StopSent = false;
    double m_Played = 0.0;    // play seconds since the first frame
    double m_NextTrace = 0.0; // the next trace line's play time
};

} // namespace fr
