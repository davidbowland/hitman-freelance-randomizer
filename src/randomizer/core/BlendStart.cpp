#include "BlendStart.h"

#include "Scene.h" // ToLower

#include <algorithm>
#include <array>
#include <cstdio>
#include <iterator>

namespace fr {

namespace {

constexpr BlendSpot kSpots[] = {
#include "BlendSpots.inc"
};

// Never a carrier: a spawn whose own start pulls 47 into a setpiece would fight the entry.
// - The vanilla blend starts: Chongqing scenario_rat Rat_Entrance_Sign, Sgail scenario_magpie Default Effigy, Miami
//   location Start_Main Expo Entrance (docs/research/blend-starts/README.md); and Sapienza agencymarkup_octopus
//   MainSquare_HeroSpawn, whose own HeroSpawnSequenceDirector(01) signals EnterSafeZoneNoAnim on the newspaper bench
//   b3186276cd9ef7aa 0.2 m from it (random-starts/blend-spots.md, blend/out/nopins_mild.txt); and Haven
//   scenario_stingray stingray_Entrance_47 HUT and stingray_Entrance_Pool, whose '47 Spawned in hut' and '47 Spawned
//   in Pool' signal EnterSafeZoneNoAnim on the deckchair baef894c53bccde3 and the sunbed bf3a5ae53e2bc231
//   (blend-spots.md; spawn ids from random-starts/haven-dubai/spawns.json). Likewise Haven stingray_Entrance_Kitchen
//   and stingray_Entrance_GYM, whose spawns hang off their own start setpieces ('47 Spawned in Kitchen' / 'at Gym').
//   Likewise New York scenario_raccoon's disguise starts Start_DepositBoxRoom, Start_MaintenanceWorker, Start_Audit
//   Area and Start_Investment Floor, each parented to the setpiece its 'START as ...' bool NoAnims 47 onto
//   (random-starts/new-york/spawns.json, blend/out/nopins_mild.txt).
// - Suit starts whose NoAnim intro puts 47 on an adjacent setpiece (random-starts/existing-starts.md, spawns.json):
//   Hokkaido agencymarkup_snowcrane HeroSpawn_Morgue (the morgue table), Mumbai scenario_mongoose
//   HeroSpawn_Slums_Skywalk and Miami location Start_Marina (the Marina bench).
// This id list is the guard: the mod's parentedToSetpiece name check (LooksLikeSetpiece on the Orientation's
// parent) can't fire at runtime, since NameOf returns "<id> (<type>)" rather than the entity's name.
// - Freelancer's override NoAnim blend starts (fr::IsFreelancerOwnBlendEntrance; spawn ids from
//   random-starts/spawns.json): Bangkok override_sicbo HeroSpawn_AtriumBar, Berlin override_meyer
//   Start_Evergreen_Bar and Start_Evergreen_Biker_Rooftop, Dartmoor override_bridge Start Evergreen_AlexaBalcony,
//   Mendoza override_sapo Start Evergreen_FermentationOverlook, New York override_blackjack Start_WaitingHall (its
//   sequence NoAnims 47 onto the newspaper sofa 81e6714c2c47ac8f).
constexpr std::array<uint64_t, 21> kKnownBlendStarts = {
    0x0749b33fc8a0fc80, 0xc1cee9e6d641dc98, 0x74260f3fe59b4bfe, 0xeb8f4e1b6d88c341, 0x374edce527bb4a3c,
    0xd6715c8b07f43110, 0x54bf6839c38f68a8, 0x44bc69efb5aa958d, 0x1bccee36c144c619, 0x50cffc7d678846a2,
    0xdb2b632aaebaacb7, 0xc4ed968345c5ab0e, 0xd8364ebbb8c66a06, 0x07c7453eb5e842fa, 0x7be9d6ecd16ab447,
    0xcf7ea24eb0b830f3, 0xd4d374a577ea25a0, 0x3e7a7974c06f8992, 0x82523850614bac29, 0xa957a6d98912d9b7,
    0xf76a26694bd35bad,
};

// docs/research/random-starts/blend/tmpl_logic.txt (the helper's aliases) and unblend/psych_tmpl.txt (a wrapper's).
constexpr std::array<std::string_view, 3> kVisibilityProperties = {"m_aValuesconditionsvisible", "m_aValuesothercond",
                                                                   "VisibilityConditions"};

} // namespace

std::string_view BlendGradeName(BlendGrade grade) {
    switch (grade) {
        case BlendGrade::Clean: return "clean";
        case BlendGrade::TrespassOk: return "trespass-ok";
        case BlendGrade::NpcProbeOnly: return "probe only (NPC within 3 m)";
        case BlendGrade::UntestedProbeOnly: return "probe only (map not tested in game)";
    }

    return "?";
}

bool BlendGradeProbeOnly(BlendGrade grade) {
    return grade == BlendGrade::NpcProbeOnly || grade == BlendGrade::UntestedProbeOnly;
}

std::span<const BlendSpot> BlendSpots() {
    return kSpots;
}

std::string BlendSceneKey(std::string_view scenePath) {
    const std::string path = ToLower(scenePath);
    const size_t slash = path.find_last_of("/\\");
    const std::string_view file =
        slash == std::string::npos ? std::string_view(path) : std::string_view(path).substr(slash + 1);
    constexpr std::string_view kPrefix = "scene_";

    if (file.substr(0, kPrefix.size()) != kPrefix)
        return {};

    const std::string_view rest = file.substr(kPrefix.size());

    for (const std::string_view marker : {std::string_view("_mild_"), std::string_view("_hot_")}) {
        const size_t at = rest.find(marker);

        if (at != std::string_view::npos && at > 0)
            return std::string(rest.substr(0, at));
    }

    return {};
}

std::vector<size_t> BlendSpotsOfScene(std::string_view scenePath, std::span<const BlendSpot> spots) {
    const std::string key = BlendSceneKey(scenePath);
    std::vector<size_t> out;

    if (key.empty())
        return out;

    for (size_t i = 0; i < spots.size(); ++i) {
        if (spots[i].sceneKey == key)
            out.push_back(i);
    }

    return out;
}

BlendSpotPick PickBlendSpot(size_t cursor, std::span<const bool> found) {
    BlendSpotPick pick;
    pick.nextCursor = cursor;

    if (found.empty())
        return pick;

    const size_t n = found.size();
    const size_t start = cursor % n;

    for (size_t step = 0; step < n; ++step) {
        const size_t i = (start + step) % n;

        if (found[i]) {
            pick.spot = i;
            pick.nextCursor = i + 1;
            return pick;
        }

        pick.skipped.push_back(i);
    }

    // None found: the next load starts one further on anyway.
    pick.nextCursor = start + 1;
    return pick;
}

std::span<const uint64_t> KnownBlendStartSpawns() {
    return kKnownBlendStarts;
}

std::span<const std::string_view> BlendVisibilityProperties() {
    return kVisibilityProperties;
}

bool BlendConditionTakesSetTrue(std::string_view className) {
    std::string name;

    for (const char c : ToLower(className)) {
        if (c != '_')
            name += c;
    }

    return name == "zvaluebool" || name == "zvalueboolbasic" || name == "zvalueboolset";
}

std::string_view CarrierKindText(CarrierKind kind) {
    switch (kind) {
        case CarrierKind::Bare: return "no director";
        case CarrierKind::NoSequence: return "a director without a spawn sequence";
        case CarrierKind::WithSequence: return "a director with a spawn sequence (unhooked)";
    }

    return "?";
}

CarrierChoice ChooseBlendCarrier(std::span<const CarrierFacts> spawns, const std::optional<Guid>& requested,
                                 std::span<const uint64_t> knownBlendStarts) {
    CarrierChoice choice;
    size_t unread = 0;
    size_t noOrientation = 0;
    size_t knownBlend = 0;
    size_t parented = 0;
    size_t holding = 0;

    // Best so far: (kind rank, does not answer the request, index); lower is better.
    std::optional<std::array<size_t, 3>> best;

    for (size_t i = 0; i < spawns.size(); ++i) {
        const CarrierFacts& s = spawns[i];

        if (!s.entrance) {
            ++unread;
            continue;
        }

        if (std::find(knownBlendStarts.begin(), knownBlendStarts.end(), s.id) != knownBlendStarts.end()) {
            ++knownBlend;
            continue;
        }

        if (s.parentedToSetpiece) {
            ++parented;
            continue;
        }

        if (s.parentOfSetpiece) {
            ++holding;
            continue;
        }

        if (!s.orientation) {
            ++noOrientation;
            continue;
        }

        const size_t rank = s.directors == 0 ? 0 : s.directorsWithIntro == 0 ? 1 : 2;
        const size_t answers = requested && *s.entrance == *requested ? 0 : 1;
        const std::array<size_t, 3> key {rank, answers, i};

        if (!best || key < *best)
            best = key;
    }

    if (best) {
        choice.spawn = (*best)[2];
        choice.kind = (*best)[0] == 0   ? CarrierKind::Bare
                      : (*best)[0] == 1 ? CarrierKind::NoSequence
                                        : CarrierKind::WithSequence;
        return choice;
    }

    if (spawns.empty()) {
        choice.why = "no hero spawn in the scene";
        return choice;
    }

    std::string why;
    const auto add = [&why](size_t count, std::string_view text) {
        if (count == 0)
            return;

        why += why.empty() ? "" : ", ";
        why += std::to_string(count);
        why += ' ';
        why += text;
    };

    add(unread, "with an unreadable entrance");
    add(knownBlend, "vanilla blend start");
    add(parented, "hanging off a setpiece");
    add(holding, "holding the setpiece");
    add(noOrientation, "without an Orientation to move");
    choice.why = std::to_string(spawns.size()) + " hero spawns, none can carry: " + why;
    return choice;
}

std::vector<EntranceWrite> PlanCarrierSwap(std::span<const std::optional<Guid>> entrances, size_t carrier,
                                           const Guid& requested) {
    std::vector<EntranceWrite> writes;

    if (carrier >= entrances.size() || !entrances[carrier])
        return writes;

    // What the other answering spawns take: the carrier's old entrance; when the carrier answers the request already
    // (a map variant's start fix re-pointed it), the first other entrance read, else kParkedEntrance.
    Guid old = *entrances[carrier];

    if (old == requested) {
        old = kParkedEntrance;

        for (const std::optional<Guid>& entrance : entrances) {
            if (entrance && *entrance != requested) {
                old = *entrance;
                break;
            }
        }
    }
    else
        writes.push_back({carrier, requested});

    for (size_t i = 0; i < entrances.size(); ++i) {
        if (i != carrier && entrances[i] && *entrances[i] == requested)
            writes.push_back({i, old});
    }

    return writes;
}

namespace {

std::vector<std::optional<Guid>> EntrancesAfter(std::span<const std::optional<Guid>> entrances,
                                                std::span<const EntranceWrite> writes) {
    std::vector<std::optional<Guid>> after(entrances.begin(), entrances.end());

    for (const EntranceWrite& write : writes) {
        if (write.spawn < after.size())
            after[write.spawn] = write.entrance;
    }

    return after;
}

} // namespace

size_t AnsweringAfter(std::span<const std::optional<Guid>> entrances, std::span<const EntranceWrite> writes,
                      const Guid& requested) {
    const std::vector<std::optional<Guid>> after = EntrancesAfter(entrances, writes);
    return static_cast<size_t>(std::count(after.begin(), after.end(), std::optional<Guid>(requested)));
}

bool OnlyCarrierAnswersAfter(std::span<const std::optional<Guid>> entrances, std::span<const EntranceWrite> writes,
                             size_t carrier, const Guid& requested) {
    const std::vector<std::optional<Guid>> after = EntrancesAfter(entrances, writes);
    return carrier < after.size() && after[carrier] == requested &&
           std::count(after.begin(), after.end(), std::optional<Guid>(requested)) == 1;
}

BypassMatch MatchBypassSpawner(uintptr_t spawner, std::span<const SpawnLinks> spawns,
                               std::span<const uintptr_t> brickRoots) {
    BypassMatch match;

    if (spawner == 0) {
        match.why = "m_rSpawner is empty";
        return match;
    }

    for (size_t i = 0; i < spawns.size(); ++i) {
        if (spawns[i].spawn == spawner) {
            match.spawn = i;
            return match;
        }
    }

    std::optional<size_t> owner;
    size_t owners = 0;

    for (size_t i = 0; i < spawns.size(); ++i) {
        if (spawns[i].owner == spawner) {
            owner = owner ? owner : std::optional<size_t>(i);
            ++owners;
        }
    }

    if (owners == 0) {
        match.why = "m_rSpawner names no hero spawn";
        return match;
    }

    if (std::find(brickRoots.begin(), brickRoots.end(), spawner) != brickRoots.end()) {
        match.why = "m_rSpawner names a brick root";
        return match;
    }

    if (owners > 1) {
        match.why = "m_rSpawner names an entity holding " + std::to_string(owners) + " hero spawns";
        return match;
    }

    match.spawn = owner;
    match.viaTemplate = true;
    return match;
}

const char* HeroBriefcaseName(HeroBriefcase held) {
    switch (held) {
        case HeroBriefcase::No: return "no briefcase";
        case HeroBriefcase::Holding: return "HOLDS A BRIEFCASE";
        case HeroBriefcase::Unknown: return "unknown";
    }
    return "?";
}

HeroBriefcaseVerdict JudgeHeroBriefcase(const HeroBriefcaseFacts& facts) {
    HeroBriefcaseVerdict verdict;
    const auto boolText = [](const std::optional<bool>& value, const char* none) {
        return value ? std::string(*value ? "true" : "false") : std::string(none);
    };

    verdict.why = facts.conditionFound
                      ? "\"Hero Holding Suitcase\" m_bValue " + boolText(facts.conditionValue, "not read") +
                            ", its last pin " +
                            (facts.conditionPin ? std::string(*facts.conditionPin ? "OnTrue" : "OnFalse")
                                                : std::string("none this scene"))
                      : std::string("\"Hero Holding Suitcase\" not found");
    verdict.why += "; ICA Briefcases by the item events: " + std::to_string(facts.ledgerBriefcases);

    const bool held =
        facts.conditionValue.value_or(false) || facts.conditionPin.value_or(false) || facts.ledgerBriefcases > 0;

    if (held)
        verdict.held = HeroBriefcase::Holding;
    else if (facts.conditionFound || facts.conditionValue)
        verdict.held = HeroBriefcase::No;
    else
        verdict.held = HeroBriefcase::Unknown;

    return verdict;
}

const char* BlendEntryInput(BlendEntry entry) {
    switch (entry) {
        case BlendEntry::NoAnim: return "EnterSafeZoneNoAnim";
        case BlendEntry::Animated: return "DEBUG_EnterSafeZone";
    }
    return "?";
}

std::optional<BlendSpotPins> BlendSpotEntry(std::string_view spotName) {
    // The template kinds the blend spots use, found in the spot's name (lower case). Order matters: a longer kind
    // before one it contains (stand_table_drinkwine before stand_table_drink before stand_table, lie_deckchair_b before
    // lie_deckchair).
    struct Kind {
        const char* kind;
        const char* noAnim;
        const char* animated;
    };
    static constexpr const char* kNoAnim = "EnterSafeZoneNoAnim";
    static constexpr const char* kDebug = "DEBUG_EnterSafeZone";
    static constexpr Kind kKinds[] = {
        // Both (the template dump of 2026-12-02), unlike stand_table_drink, which its name contains.
        {"stand_table_drinkwine", kNoAnim, kDebug},
        // No EnterSafeZoneNoAnim on the root: the animated entry only (spot_tmpls.txt:73-74).
        {"stand_table_drink", nullptr, "EnterSafeZone_FrenchMartini"},
        // Only DEBUG_EnterSafeZone (Haven; Hokkaido's Yoga and Ambrose Island's PlayChess, the template dumps of
        // 2026-12-02).
        {"lie_deckchair_b", nullptr, kDebug},
        {"hips_yoga", nullptr, kDebug},
        {"playchess", nullptr, kDebug},
        // No animated entry on the root (spot_tmpls.txt:688, 1224; Haven's massage table).
        {"kneel_leaves", kNoAnim, nullptr},
        {"meditate_ground", kNoAnim, nullptr},
        {"lie_massage", kNoAnim, nullptr},
        // Chongqing's LIP umbrella: EnterSafeZoneNoAnim only (the template dump of 2026-12-02; vanilla's
        // 'Street Starting Location Used' sends it to Umbrella_01, and the in-game probe entered 82c8187e7ee93a70 by
        // it).
        {"rat_lip_umbrella", kNoAnim, nullptr},
        // Both.
        {"sit_read newspaper", kNoAnim, kDebug},
        {"sit_read magazine", kNoAnim, kDebug},
        {"sit_read_magazine", kNoAnim, kDebug},
        {"sit_tablet_read", kNoAnim, kDebug},
        {"sit_wait", kNoAnim, kDebug},
        {"sit_normal", kNoAnim, kDebug}, // also LIP_Roleplay_Sit_Normal
        {"sit_spachair", kNoAnim, kDebug},
        {"lie_deckchair", kNoAnim, kDebug},
        {"lie_morgue_table", kNoAnim, kDebug},
        {"stand_bodyguard", kNoAnim, kDebug},
        {"stand_table", kNoAnim, kDebug},
        {"standlaenrailing", kNoAnim, kDebug},
        {"stand_railing", kNoAnim, kDebug},
        {"lip_roleplay_lean", kNoAnim, kDebug},
        // Both, from the template dumps of 2026-12-02 (stand_fishing: spot_tmpls.txt:1339-1341).
        {"stand_pray", kNoAnim, kDebug},
        {"stand_lookatwares", kNoAnim, kDebug},
        {"stand_drinkbottletipsy", kNoAnim, kDebug},
        {"stand_holeinboard", kNoAnim, kDebug},
        {"lip_stand_fishing", kNoAnim, kDebug},
    };

    const std::string name = ToLower(spotName);

    for (const Kind& kind : kKinds) {
        if (name.find(kind.kind) != std::string::npos)
            return BlendSpotPins {kind.kind, kind.noAnim, kind.animated};
    }

    return std::nullopt;
}

const char* BlendSpotEntryPin(const BlendSpotPins& pins, BlendEntry entry) {
    const char* const own = entry == BlendEntry::NoAnim ? pins.noAnim : pins.animated;
    const char* const other = entry == BlendEntry::NoAnim ? pins.animated : pins.noAnim;
    return own ? own : other ? other : BlendEntryInput(entry);
}

const char* BriefcaseExpectedName(BriefcaseExpected expected) {
    switch (expected) {
        case BriefcaseExpected::No: return "no";
        case BriefcaseExpected::Yes: return "yes";
        case BriefcaseExpected::Unknown: return "unknown";
    }
    return "?";
}

BriefcaseExpectation JudgeBriefcaseExpected(const BriefcaseExpectFacts& facts) {
    if (!facts.packedBriefcases.empty()) {
        std::string names;
        for (const std::string& name : facts.packedBriefcases)
            names += (names.empty() ? "" : ", ") + name;
        return {BriefcaseExpected::Yes, "packed briefcase item " + names +
                                            ": the game hands it out inside an ICA Briefcase after the packed items "
                                            "(a long melee weapon may go on his back)"};
    }

    // The mod's own briefcase item never comes into his hands in the blend: the loadout's blend hold
    // (fr::JudgeBlendHold) keeps it back while the blend start's entry is under way and then while he is blended.
    const std::string modNote =
        !facts.modDelivers ? std::string()
        : facts.modBriefcase
            ? "; the mod's briefcase item " + *facts.modBriefcase +
                  " is held by the loadout's blend hold until 47 leaves the blend"
            : "; a briefcase item the mod delivers is held by the loadout's blend hold until 47 leaves the blend";

    if (facts.unread)
        return {BriefcaseExpected::Unknown, "the packed items could not be judged: " + *facts.unread + modNote};

    if (facts.packedUnjudged)
        return {BriefcaseExpected::Unknown, "no packed briefcase item among the judged ones, but " +
                                                std::to_string(facts.packedUnjudged) +
                                                " packed item(s) are not in pro.repo" + modNote};

    return {BriefcaseExpected::No, facts.modDelivers ? "no packed briefcase item" + modNote
                                                     : "no packed briefcase item, and the mod delivers none (random "
                                                       "loadout off or random_loadout_holsterable_only on)"};
}

const char* BlendStartPathName(BlendStartPath path) {
    switch (path) {
        case BlendStartPath::NoAnimNow: return "no-anim entry at once";
        case BlendStartPath::AnimatedAfterHandout: return "animated entry after the hand-out";
        case BlendStartPath::NoAnimAfterHandout: return "no-anim entry after the hand-out";
        case BlendStartPath::AnimatedNow: return "animated entry at once";
    }
    return "?";
}

BlendStartChoice ChooseBlendStart(BriefcaseExpected expected, const BlendSpotPins& pins,
                                  std::optional<double> heroPointDistance) {
    BlendStartChoice choice;

    if (expected == BriefcaseExpected::No && pins.noAnim) {
        choice.why = "no briefcase expected: 47 spawns on the setpiece and enters it without animation at once";
        return choice;
    }

    std::string lead;
    std::string tail;

    if (expected == BriefcaseExpected::No) {
        // The root has no no-anim entry (Stand_Table_Drink): its animated entry is the only one that works.
        choice.path = BlendStartPath::AnimatedNow;
        lead = std::string("no briefcase expected, but this setpiece's root has no EnterSafeZoneNoAnim (only ") +
               BlendSpotEntryPin(pins, BlendEntry::Animated) + ")";
        tail = " and enters it animated at once";
    }
    else {
        lead = expected == BriefcaseExpected::Yes ? "a briefcase expected" : "a briefcase may come (unknown)";

        if (!pins.animated) {
            choice.path = BlendStartPath::NoAnimAfterHandout;
            choice.why = lead +
                         ", but this setpiece's root does not forward DEBUG_EnterSafeZone: 47 spawns on the setpiece "
                         "and enters it without animation after the hand-out, as before";
            return choice;
        }

        choice.path = BlendStartPath::AnimatedAfterHandout;
        tail = " and enters it animated after the hand-out";
    }

    if (!heroPointDistance) {
        choice.why = lead + ": the spot has no hero point, so 47 spawns on the setpiece (FALLBACK)" + tail;
        return choice;
    }

    if (*heroPointDistance > kBlendHeroPointMaxDistance) {
        char text[160];
        std::snprintf(text, sizeof(text),
                      ": the spot's hero point is %.2f m from the setpiece root (over %.1f m: taken as wrong data), so "
                      "47 spawns on the setpiece (FALLBACK)",
                      *heroPointDistance, kBlendHeroPointMaxDistance);
        choice.why = lead + text + tail;
        return choice;
    }

    choice.heroPoint = true;
    choice.why = choice.path == BlendStartPath::AnimatedNow
                     ? lead + ": 47 spawns on the floor at the spot's hero point and enters it animated at once"
                     : lead + ": 47 spawns on the floor at the spot's hero point, waits for the hand-out, then enters "
                              "it animated";
    return choice;
}

BlendEntryChoice ChooseBlendEntry(BlendStartPath path, HeroBriefcase held) {
    const bool holding = held == HeroBriefcase::Holding;

    switch (path) {
        case BlendStartPath::NoAnimNow:
            return {BlendEntry::NoAnim, holding ? "no-anim entry: no briefcase was expected, but 47 HOLDS ONE "
                                                  "(UNEXPECTED; the entry is not changed)"
                                                : "no-anim entry: no briefcase expected"};
        case BlendStartPath::NoAnimAfterHandout:
            return {BlendEntry::NoAnim,
                    holding ? "no-anim entry: the setpiece root has no DEBUG_EnterSafeZone, although 47 holds a "
                              "briefcase"
                            : "no-anim entry: the setpiece root has no DEBUG_EnterSafeZone"};
        case BlendStartPath::AnimatedNow:
            return {BlendEntry::Animated,
                    holding ? "animated entry: the setpiece root has no EnterSafeZoneNoAnim; no briefcase was "
                              "expected, but 47 HOLDS ONE (UNEXPECTED; the entry is not changed)"
                            : "animated entry: the setpiece root has no EnterSafeZoneNoAnim"};
        case BlendStartPath::AnimatedAfterHandout: break;
    }

    if (holding)
        return {BlendEntry::Animated, "animated entry: 47 holds a briefcase"};

    return {BlendEntry::Animated, std::string("animated entry: a briefcase was expected, but 47 holds none (check: ") +
                                      HeroBriefcaseName(held) + "); he stands on the floor, so he walks in"};
}

std::string DescribeBlendHandout(const BlendHandoutFacts& facts) {
    std::string text = facts.packed ? "packed " + std::to_string(*facts.packed) : std::string("packed unknown");
    text += ", handed out " + std::to_string(facts.handedOut);

    if (facts.sinceDone) {
        char seconds[32];
        std::snprintf(seconds, sizeof(seconds), "%.1f", *facts.sinceDone);
        text += std::string(", OnDone ") + seconds + " s ago";
    }
    else
        text += ", no OnDone yet";

    if (facts.stalled)
        text += ", STALLED";

    return text;
}

EntryWait JudgeEntryWait(const BlendHandoutFacts& facts, double waited, HeroBriefcase briefcase) {
    if (facts.packed && *facts.packed == 0)
        return EntryWait::GoNothingPacked;
    if (briefcase == HeroBriefcase::Holding)
        return EntryWait::GoBriefcase;
    if (facts.sinceDone && *facts.sinceDone >= kBlendHandoutSettleSeconds)
        return EntryWait::GoSettled;
    if (waited >= kBlendHandoutWaitSeconds)
        return EntryWait::GoTimeout;
    if (facts.stalled && !facts.sinceDone)
        return EntryWait::GoStalled;
    return facts.sinceDone ? EntryWait::Settle : EntryWait::Wait;
}

bool EntryWaitGoes(EntryWait wait) {
    return wait != EntryWait::Wait && wait != EntryWait::Settle;
}

const char* EntryWaitName(EntryWait wait) {
    switch (wait) {
        case EntryWait::Wait: return "waiting for the packed items' hand-out (its OnDone)";
        case EntryWait::Settle: return "the hand-out finished: settling for the briefcase that may follow";
        case EntryWait::GoNothingPacked: return "nothing packed: no wait";
        case EntryWait::GoBriefcase: return "47 holds the briefcase that follows the hand-out";
        case EntryWait::GoSettled: return "the hand-out finished and settled";
        case EntryWait::GoStalled: return "the hand-out STALLED (no OnDone will come): signaled anyway";
        case EntryWait::GoTimeout: return "TIMEOUT: the hand-out did not finish in time: signaled anyway";
    }
    return "?";
}

BlendStartStep BlendStartClock::Advance(double dt, bool spawnEvent, bool heroReadable, bool introActive, bool entered,
                                        HeroBriefcase briefcase, const BlendHandoutFacts& handout) {
    BlendStartStep step;
    m_Played += dt;

    // A frame that began inside the window, at or past the next trace time.
    if (m_Trace && m_Played - dt < kBlendTraceSeconds && m_Played >= m_NextTrace) {
        step.trace = true;

        while (m_NextTrace <= m_Played)
            m_NextTrace += kBlendTraceEverySeconds;
    }
    m_Readable = heroReadable ? m_Readable + dt : 0.0;

    switch (m_Phase) {
        case Phase::WaitSpawn:
            m_Waited += dt;

            if (!(heroReadable && (spawnEvent || m_Readable >= kBlendSpawnSettleSeconds))) {
                if (m_Waited >= kBlendSpawnWaitSeconds) {
                    step.giveUp = "47 was not there after 30 s of play";
                    step.giveUpKind = BlendGiveUp::NeverReadable;
                    m_Phase = Phase::Done;
                }

                return step;
            }

            step.spawned = true;
            m_Phase = Phase::WaitIntro;
            m_Waited = 0.0;
            [[fallthrough]];

        case Phase::WaitIntro:
            // Readable a while (the sequence bit comes a moment after), and no sequence on him.
            // The third tier: an intro plays after all (the unhook did not take): ask once for its Stop.
            if (introActive && m_StopIntro && !m_StopSent) {
                step.stopIntro = true;
                m_StopSent = true;
            }

            if (m_Readable >= kBlendSignalSettleSeconds && !introActive) {
                step.conditions = true;
                m_Phase = Phase::Conditions;
                m_Since = 0.0;
                return step;
            }

            if (!step.spawned)
                m_Waited += dt;

            if (m_Waited >= kBlendSpawnWaitSeconds) {
                step.giveUp = introActive ? "a sequence still played on 47 after 30 s"
                                          : "47 was not readable for a second in a row within 30 s";
                step.giveUpKind = introActive ? BlendGiveUp::SequenceStayed : BlendGiveUp::NeverReadable;
                m_Phase = Phase::Done;
            }

            return step;

        case Phase::Conditions:
            m_Since += dt;

            if (!entered) {
                if (m_Since < kBlendConditionsSettleSeconds)
                    return step;

                // No briefcase expected: the signal goes now, no hand-out wait.
                if (m_Path == BlendStartPath::NoAnimNow || m_Path == BlendStartPath::AnimatedNow) {
                    step.signal = true;
                    step.entry = ChooseBlendEntry(m_Path, briefcase);
                    m_Signaled = true;
                    m_Entry = step.entry.entry;
                    m_Phase = Phase::Watch;
                    m_Since = 0.0;
                    return step;
                }

                // The signal would go now: it waits for the packed items' hand-out first.
                step.handoutWait = true;
                m_Phase = Phase::Handout;
                m_HandoutWaited = 0.0;
            }
            [[fallthrough]];

        case Phase::Handout:
            if (entered) {
                step.enteredByConditions = true;
                m_ByConditions = true;
            }
            else {
                if (!step.handoutWait)
                    m_HandoutWaited += dt;

                step.wait = JudgeEntryWait(handout, m_HandoutWaited, briefcase);

                if (!EntryWaitGoes(*step.wait))
                    return step;

                // The one signal: its entry by the path (the briefcase verdict of this frame for the log).
                step.signal = true;
                step.entry = ChooseBlendEntry(m_Path, briefcase);
                m_Signaled = true;
                m_Entry = step.entry.entry;
            }

            m_Phase = Phase::Watch;
            m_Since = 0.0;
            return step;

        case Phase::Watch: {
            m_Since += dt;
            constexpr size_t kReports = std::size(kBlendReportSeconds);

            if (m_Reports < kReports && m_Since >= kBlendReportSeconds[m_Reports]) {
                step.report = kBlendReportSeconds[m_Reports];
                ++m_Reports;

                // The last report, or not entered by kBlendEnterWaitSeconds after EnterSafeZoneNoAnim: done (no
                // second signal). The animated entry plays an animation first: it gets every report.
                const bool gaveUpWaiting = !entered && *step.report >= kBlendEnterWaitSeconds &&
                                           !(m_Signaled && m_Entry == BlendEntry::Animated);

                if (m_Reports == kReports || gaveUpWaiting) {
                    step.last = true;
                    m_Phase = Phase::Done;
                }
            }

            return step;
        }

        case Phase::Done: return step;
    }

    return step;
}

} // namespace fr
