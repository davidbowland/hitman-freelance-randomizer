#pragma once

// The blend start feature's pure decision layer: whether a Freelancer mission load starts 47 blended in at one of
// the map's blend spots (randomizer/core/BlendStart.h, BlendSpots), and at which one.
//
// - N, the map's Freelancer start pool (BlendStartPools.inc, from docs/research/random-starts/existing-starts.md),
//   and M, the eligible spots (EligibleBlendSpots: the scene's table spots found in the loaded bricks, minus the
//   skip list), give the odds (BlendStartOdds): M/(N+M) under Even starting locations, else the Blend start chance.
// - DecideBlendStart rolls them with fr::DialHash from the campaign seed, the scene and the requested entrance, so
//   a restart repeats the result. Nothing is kept for the session. Under Even starting locations the mod picks the
//   start itself, uniformly over the N vanilla starts (VanillaStartsOf) and, with Start blended in on, the M spots.
// - On an appended map variant's load (a full one replaces the map and is skipped, BlendStartVariantSkip, unless it
//   has a start table of its own, see below), only the vanilla starts open under it count (VariantVanillaStarts: not
//   sealed, not deleted, found in the loaded bricks; a closed requested one is dropped too), and only the spots its
//   rows in BlendVariantSpots.inc allow (M 0 for an option with no rows, such as the Reflection). Even: 1/(open N +
//   allowed M) each; Chance: the chance over the allowed spots. ChooseVanillaCarrier then finds a picked vanilla
//   start's spawn: by its id when that spawn answers the picked or the requested entrance, else by the picked entrance.
// - The full Patient Zero has a start table of its own (VanillaStartsOf with its option), no blend spots (M 0, none was
//   audited there), and the map's own start blends to restore (VariantStartBlendsOf). Even: 1/N over its open starts.
//   Even off: DecideClosedStart keeps an open requested start and spreads a closed one evenly over the open ones.
// - After the pick: BlendBriefcaseVeto (a spot without the animated entry cannot take a briefcase), and the undo
//   plan the mod restores from when a pre-spawn write fails (BlendUndoPlan).

#include "BlendStart.h"
#include "Guid.h"
#include "RandomizerConfig.h"
#include "Seed.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// --- settings and mode ----------------------------------------------------------------------------------------

enum class BlendStartMode : uint8_t {
    Off,         // Freelancer's own start, always
    Chance,      // Start blended in: the Blend start chance
    Even,        // both on: a spot counts as one more start, M/(N+M)
    EvenNoBlend, // Even starting locations without Start blended in: one of the N vanilla starts, 1/N each
};

// "off", "chance", "even", "even over Freelancer's starts".
const char* BlendStartModeName(BlendStartMode mode);

// The pure input from the Starting locations settings (RandomizerConfig's evenStartingLocations, blendStarts and
// blendStartChance, a fraction 0..1).
struct BlendStartSettings {
    bool even = true;
    bool on = true;
    double chance = 0.35;
};

// The settings as loaded: even from evenStartingLocations (even_starting_locations), on from blendStarts
// (blend_starts), chance from blendStartChance (blend_start_chance, clamped to 0..1 at load).
BlendStartSettings BlendStartSettingsOf(const RandomizerConfig& config);

// Start blended in is the master switch for blend starts: off gives Off, or EvenNoBlend when Even starting locations
// is on (no blend start; the mod picks one of Freelancer's starts evenly). On, Even starting locations gives Even
// (the chance ignored), else Chance.
BlendStartMode BlendStartModeOf(const BlendStartSettings& s);

// --- the start pool table (BlendStartPools.inc) ---------------------------------------------------------------

// One of Freelancer's own starts on a map (a vanilla start): an entrance Freelancer can request there.
struct VanillaStart {
    std::string_view sceneKey; // BlendSceneKey's key ("mongoose")
    std::string_view map;      // "Mumbai"
    std::string_view entrance; // the entrance GUID as text (the spawn's m_sRepositoryId)
    uint64_t spawn;            // the herospawn template instance id that answers it (spawns.json "id")
    std::string_view name;     // the spawn's name, for the log
    std::string_view note;     // its verdict in existing-starts.md ("IN POOL (seen 8)"), or a variant's walk of it
};

// The loaded variant's option as the start fix and KnownSealedSpawns name it: an appended variant's option as it is, a
// full variant's key with " (full version)" ("patientzero (full version)", as randomizer/mod/Variants.cpp arms them).
std::string VariantOptionName(std::string_view option, bool full);

// A map's vanilla starts, in table order; empty: no rows (unknown maps are gated off). option: the loaded variant
// (VariantOptionName); a full variant with a start table of its own (Patient Zero) gives that table instead, every
// other option the map's.
std::vector<VanillaStart> VanillaStartsOf(std::string_view sceneKey, std::string_view option = {});

// N, the number of VanillaStartsOf(sceneKey); empty: no rows.
std::optional<uint32_t> BlendStartPoolSize(std::string_view sceneKey);

// --- the vanilla starts open under a map variant ----------------------------------------------------------------

// A vanilla start's spawn an appended map variant deletes (by the option and the herospawn instance's entity id),
// from tools/variants/variant_audit.py's "Starts of Freelancer's scene the option deletes" (build-variants/audit).
struct VariantDeletedStart {
    std::string_view option;   // "snow_festival"
    std::string_view sceneKey; // "snowcrane"
    uint64_t spawn;            // VanillaStart::spawn
    std::string_view name;     // for the log
};

std::span<const VariantDeletedStart> VariantDeletedStarts();

// Why a vanilla start is not open under the loaded variant.
enum class VanillaDropWhy : uint8_t {
    Sealed,   // FindSealedSpawn flags its spawn under the option (randomizer/core/HeroStart.h)
    Deleted,  // the option deletes its spawn (VariantDeletedStarts)
    NotFound, // its spawn is not in the loaded bricks (read at runtime)
};

// "sealed", "deleted by the variant", "not in the loaded bricks".
const char* VanillaDropWhyText(VanillaDropWhy why);

struct VanillaDrop {
    size_t start; // index into VanillaStartsOf(sceneKey, option)
    VanillaDropWhy why;
};

// The vanilla starts open under an appended map variant, or a full one with a start table of its own.
struct VariantVanillaPool {
    std::string option;
    std::vector<size_t> open;         // indices into VanillaStartsOf(sceneKey, option), in table order
    std::vector<VanillaDrop> dropped; // the others, in table order
};

// The vanilla starts of sceneKey open under the variant option: drops those whose spawn FindSealedSpawn flags, those
// the option deletes (deleted) and those not found in the loaded bricks (found[i] for VanillaStartsOf's i-th row;
// a row past found's end counts as found). The requested start gets no exception: when it is closed, the start fix
// already put 47 at another spawn, often another start of the pool, which would then count twice. That start's spawn
// answers the requested entrance, so when the roll picks that start, ArrangeVanilla writes nothing for it (only a
// duplicate answering the requested entrance too is re-pointed: fr::PlanCarrierSwap).
VariantVanillaPool VariantVanillaStarts(std::string_view sceneKey, std::string_view option,
                                        std::span<const bool> found = {},
                                        std::span<const VariantDeletedStart> deleted = VariantDeletedStarts());

// "HeroSpawn_Kashmirian (sealed), HeroSpawn_Restaurant (deleted by the variant)"; empty when none was dropped.
// option: the pool's (VariantVanillaPool::option).
std::string VanillaDropsText(std::string_view sceneKey, std::span<const VanillaDrop> dropped,
                             std::string_view option = {});

// Whether a map-variant load gets no Starting locations pick (empty: it goes on). option: the loaded variant (empty:
// none, go on), as AppliedVariant has it (a full one's key); full: a full version, which replaces the map: skipped
// unless it has a start table of its own. An appended variant goes on in every mode, over its open vanilla starts and
// its allowed spots (BlendVariantSpots).
std::optional<std::string> BlendStartVariantSkip(std::string_view option, bool full);

// --- the map's own start blends a variant breaks ----------------------------------------------------------------

// A start the map itself blends 47 in at, whose trigger the variant deletes while the setpiece stays: the mod signals
// the setpiece as the map would (BlendStart::ArmOwnBlend), whenever 47 gets that start.
struct VariantStartBlend {
    std::string_view option; // VariantOptionName's
    uint64_t spawn;          // the herospawn instance's entity id
    std::string_view start;  // the spawn's name, for the log
    uint64_t setpiece;       // the setpiece's entity id
    std::string_view name;   // the setpiece's name (its entry inputs: BlendSpotEntry)
};

// The option's rows, in table order; empty for most.
std::vector<VariantStartBlend> VariantStartBlendsOf(std::string_view option);

// --- the blend spots on map variants (BlendVariantSpots.inc) ---------------------------------------------------

// One blend spot audited under an appended map variant (docs/research/blend-starts/variant-spots, the strict NPC
// rule: no NPC within 3 m, 8 m in a trespassing area). One row per (option, spot of the option's map).
struct BlendVariantSpot {
    std::string_view option; // "illusions_of_grandeur"
    uint64_t setpiece;       // BlendSpot::id
    bool allowed;            // the spot counts on the option's loads
    std::string_view why;    // "kept ...", or why it is dropped ("new NPC 1.58 m away ...")
};

std::span<const BlendVariantSpot> BlendVariantSpots();

// The row of (option, setpiece), or null: a spot with no row does not count under the option.
const BlendVariantSpot* FindBlendVariantSpot(std::string_view option, uint64_t setpiece,
                                             std::span<const BlendVariantSpot> rows = BlendVariantSpots());

// The scene's spots not allowed under option, for the log: "Setpiece_Hips_Sit_Read Newspaper06 66a9bcdbade1dc01
// (NPC 1.58 m (< 3 m): Catherine D. Feller), ..." (a spot with no row: "no row under <option> (excluded or not
// audited)"); empty when every spot is allowed or option is empty.
std::string BlendVariantDropsText(std::string_view sceneKey, std::string_view option,
                                  std::span<const BlendVariantSpot> rows = BlendVariantSpots());

// --- the vanilla carrier ----------------------------------------------------------------------------------------

// One hero spawn of the loaded scene, for ChooseVanillaCarrier.
struct VanillaSpawnFacts {
    uint64_t id = 0;              // the herospawn instance's entity id; 0 when unread
    std::optional<Guid> entrance; // m_sRepositoryId; empty when unread
    bool sealed = false;          // FindSealedSpawn flags it under the loaded variant's option
};

enum class VanillaCarrierHow : uint8_t {
    None,       // no spawn can carry the pick
    ById,       // the table's spawn, by its instance id (answering the picked or the requested entrance)
    ByEntrance, // no such spawn: the first spawn answering the picked entrance
};

struct VanillaCarrier {
    std::optional<size_t> spawn; // index into the spawns
    VanillaCarrierHow how = VanillaCarrierHow::None;
    bool answersRequested = false; // the carrier answers the requested entrance already (the start fix re-pointed it)
    bool sealedById = false;       // None: the table's spawn was found, but sealed
};

// The spawn that carries a vanilla pick: the table's spawn (tableSpawn) by id, only when it answers the picked or the
// requested entrance (ids are shared across scenario bricks), preferring one answering the picked entrance; else the
// first spawn answering the picked entrance.
// A sealed spawn never carries; a sealed table spawn with no unsealed one answering gives None (no entrance search).
VanillaCarrier ChooseVanillaCarrier(std::span<const VanillaSpawnFacts> spawns, uint64_t tableSpawn, const Guid& picked,
                                    const Guid& requested);

// --- the skip list --------------------------------------------------------------------------------------------

// A spot found bad in game, never picked by the feature.
struct BlendSpotSkip {
    std::string_view sceneKey;
    uint64_t id;          // the setpiece's entity id (BlendSpot::id)
    std::string_view why; // "2026-12-xx: 47 clips through the bench"
};

std::span<const BlendSpotSkip> BlendSpotSkips();

// Whether the spot is on BlendSpotSkips() (the probe marks it "(spot 3 of 9, on the skip list)").
bool BlendSpotSkipped(std::string_view sceneKey, uint64_t id);

// --- Freelancer's own override blend starts -------------------------------------------------------------------

// A requested entrance whose vanilla Freelancer start is itself an override NoAnim blend start (Bangkok's atrium
// bar, Berlin's bar and rooftop, Dartmoor's balcony, Mendoza's fermentation overlook, New York's waiting hall): that
// load gets no blend start.
struct FreelancerBlendEntrance {
    std::string_view sceneKey;
    Guid entrance;
};

bool IsFreelancerOwnBlendEntrance(std::string_view sceneKey, const Guid& entrance);

// --- showdowns ------------------------------------------------------------------------------------------------

// Whether the feature never starts 47 at a blend spot on this scene's loads: a showdown (Freelancer's "hot" scene,
// scene_<key>_hot_*.entity, fr::IsShowdownScene), where some spots stand where a lookout spawns and a blend start
// there loses the showdown at once. M is then 0 (DecideBlendStart): Chance gives no blend start, Even picks among
// Freelancer's starts alone (its own blend starts among them). The probe (probe_blend_start) still runs there.
bool BlendSpotsBarred(std::string_view scene);

// --- the eligible spots and the odds --------------------------------------------------------------------------

// The eligible spots, M = the result's size: indices into BlendSpots(), in table order. The candidates are the table
// rows whose sceneKey matches; found[i] says whether the i-th of them was found in the loaded bricks (a missing entry
// counts as not found). Drops those not found, the probe-only ones (BlendGradeProbeOnly: never the feature's) and
// those on skips. The briefcase plays no part in M or the pick.
// option: the loaded appended map variant (empty: none, the above alone); a spot then counts only when its row in
// variantSpots says allowed, so an option with no rows gives M 0.
std::vector<size_t> EligibleBlendSpots(std::string_view sceneKey, std::span<const bool> found,
                                       std::span<const BlendSpotSkip> skips = BlendSpotSkips(),
                                       std::string_view option = {},
                                       std::span<const BlendVariantSpot> variantSpots = BlendVariantSpots());

struct BlendOdds {
    double share = 0.0; // the blend share, 0..1
    std::string why;    // "3/(4+3) = 43% (Even starting locations, N 4 from the start table)"
};

// n: BlendStartPoolSize's N (empty: no row, share 0); m: the eligible spots; chance: the Blend start chance
// (clamped to 0..1).
BlendOdds BlendStartOdds(BlendStartMode mode, std::optional<uint32_t> n, size_t m, double chance);

// --- the decision ---------------------------------------------------------------------------------------------

struct BlendStartDecision {
    bool blend = false;
    std::optional<size_t> spot;    // index into the eligible spots, when blended
    std::optional<size_t> vanilla; // index into VanillaStartsOf(key): the mod's even pick (Even, EvenNoBlend)
    std::optional<double> roll;    // the roll in [0, 1), for the log; empty: none (seed unknown)
    BlendOdds odds;
    std::string why; // when not blended: "roll 0.71 >= 43%", "seed unknown", "no start table row", ...
};

// seed: the scene's SeedResolution (empty, Fallback or 0: no blend start, no pick); scene: SceneOf's path, whose key
// (BlendSceneKey) gives N (BlendStartPoolSize). DialHash lower-cases the path, so mild and hot roll apart and case
// does not matter. entrance: the requested entrance; eligible: M.
// - Chance: roll u < the chance blends, at spot floor(u2 * M) (a second hash), else Freelancer's own start.
// - Even: one roll u picks k = floor(u * (N + M)): k < M blends at spot k (so u < M/(N+M) blends), else vanilla start
//   k - M. Each of the N + M starts gets exactly 1/(N+M); M may be 0.
// - EvenNoBlend: the same roll picks vanilla start floor(u * N), 1/N each.
// The same seed, scene and entrance always give the same result, so a restart repeats it.
// variant: on an appended map variant's load (or a full one's with a start table of its own, eligible then 0), the
// vanilla starts open under it (VariantVanillaStarts), and eligible is the spots allowed under it (EligibleBlendSpots
// with the option). With the same rolls: Even picks uniformly over the allowed spots then the open starts
// (1/(open N + M) each); EvenNoBlend over the open starts; Chance blends at one of the allowed spots (none when M is
// 0). vanilla indexes VanillaStartsOf(key, variant.option). The odds line names the option and the counts. Null:
// no variant (as before).
// A showdown (BlendSpotsBarred) counts as M 0 whatever eligible says: Chance gives no blend start ("showdown", no
// roll), Even picks among the (open) vanilla starts alone, 1/N each.
BlendStartDecision DecideBlendStart(const std::optional<SeedResolution>& seed, std::string_view scene,
                                    const Guid& entrance, size_t eligible, const BlendStartSettings& settings,
                                    const VariantVanillaPool* variant = nullptr);

// With Even starting locations off, on a full variant with a start table of its own. variant: its open starts
// (VariantVanillaStarts). The requested start, when it is one of them, is kept: no pick, no roll. Any other (closed
// under the variant, or not in its table) goes to one of the open starts, 1/N each, by EvenNoBlend's roll, so a restart
// repeats it. vanilla stays empty with no usable seed or no open start: the start fix's pick stands.
BlendStartDecision DecideClosedStart(const std::optional<SeedResolution>& seed, std::string_view scene,
                                     const Guid& entrance, const VariantVanillaPool& variant);

// After the pick: "the spot can't take a briefcase" when the picked spot cannot take the animated entry
// (animatedForwarded false: BlendSpotEntry's animated pin is null) and a briefcase is expected or unknown. Empty
// otherwise.
std::optional<std::string> BlendBriefcaseVeto(BriefcaseExpected expected, bool animatedForwarded);

// --- the undo plan --------------------------------------------------------------------------------------------

// What one attempted write changed; slot indexes the mod's own array of saved values of that kind (raw bypass
// bytes, a SpatialTransform, an entrance id).
enum class BlendUndoKind : uint8_t { BypassBytes, Transform, Entrance };

struct BlendUndoStep {
    BlendUndoKind kind;
    size_t slot;
    std::string what; // for the log
};

class BlendUndoPlan {
public:
    // When a write is attempted, whether it took or not.
    void Push(BlendUndoStep step);
    // The records newest first, the order to restore them in.
    std::vector<BlendUndoStep> RestoreOrder() const;
    bool Empty() const;

private:
    std::vector<BlendUndoStep> m_Steps;
};

} // namespace fr
