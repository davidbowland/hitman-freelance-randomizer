#include "BlendStartPlan.h"

#include "HeroStart.h"
#include "Rng.h"
#include "SceneKinds.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <utility>

namespace fr {

namespace {

constexpr VanillaStart kVanillaStarts[] = {
#include "BlendStartPools.inc"
};

// The full Patient Zero (VariantOptionName's name for it).
constexpr std::string_view kPatientZeroOption = "patientzero (full version)";

// The start tables of the full variants that have one. Patient Zero: the starts found good in a walk of all ten in play
// (2026-12-10); its other ones are in KnownSealedSpawns. mission_flu's own default start is HeroSpawn_Flu, by the
// helipad. HeroSpawn_Morgue is in the table but sealed (HeroStart.cpp says why).
struct VariantOwnStart {
    std::string_view option;
    VanillaStart start;
};

constexpr VariantOwnStart kVariantOwnStarts[] = {
    {kPatientZeroOption,
     {"snowcrane", "Hokkaido", "85ef518f-0e94-4e5e-9fd2-66fb84d2d0bb", 0x11c4c56c3a255baf, "HeroSpawn_Spa",
      "walked 2026-12-10"}},
    {kPatientZeroOption,
     {"snowcrane", "Hokkaido", "a786fc74-b379-41f4-a4ac-ce970ee88b2c", 0x31385350009ab916, "HeroSpawn_PatientRoom",
      "walked 2026-12-10 (the bed's setpiece is deleted: no blend)"}},
    {kPatientZeroOption,
     {"snowcrane", "Hokkaido", "be6045fd-26ab-4a3b-a6ce-b1ccdf405d09", 0x5901c4eb74132892, "HeroSpawn_Restaurant",
      "walked 2026-12-10"}},
    {kPatientZeroOption,
     {"snowcrane", "Hokkaido", "faf13436-43ec-4d49-9d6f-decf29011642", 0x896c372a50983183, "HeroSpawn_Flu",
      "walked 2026-12-10 (the variant's default)"}},
    {kPatientZeroOption,
     {"snowcrane", "Hokkaido", "bdc80464-31dd-440d-ad79-2767b923a0a4", 0x07c7453eb5e842fa, "HeroSpawn_Morgue",
      "walked 2026-12-10: sealed"}},
};

// Patient Zero's mission_flu deletes agencymarkup_snowcrane's SnowCrane_StartingPoints: each start's director and the
// bool it set (HMStartsAsPatient, ...), which set a bool in location.brick whose OnTrue signals the setpiece's
// EnterSafeZoneNoAnim (VBB_HMStartedAsPatient 7b44256e19cf0d07, VBB_StartedAsSuit_Morgue 10b1b1df068c3bef). The
// setpieces are in location.brick, untouched. The patient room's bed (7128489be44daa9c) is in the deleted group.
// Both restored blends work in game (2026-12-10); the morgue's is only for the spawn probe, its start being sealed.
constexpr VariantStartBlend kVariantStartBlends[] = {
    {kPatientZeroOption, 0x11c4c56c3a255baf, "HeroSpawn_Spa", 0xc6509a41998be697,
     "Setpiece_Hokkaido_Hips_Sit_SpaChair"},
    {kPatientZeroOption, 0x07c7453eb5e842fa, "HeroSpawn_Morgue", 0xf4c2949693da0b9d,
     "Setpiece_Hips_Lie_Morgue_Table_A_00"},
};

bool HasOwnStarts(std::string_view option) {
    return std::any_of(std::begin(kVariantOwnStarts), std::end(kVariantOwnStarts),
                       [&](const VariantOwnStart& own) { return own.option == option; });
}

// A spot found bad in game: one line each, {scene key, setpiece id, why (date, what was seen)}. Adding an
// entry means bumping N, the array's size (a std::array, so the list can be empty).
constexpr std::array<BlendSpotSkip, 26> kBlendSpotSkips {{
    // {"mongoose", 0x0123456789abcdef, "2026-12-xx: 47 clips through the bench"},
    {"golden", 0x333ef7b58bd92737, "trespassing area for the suit: guards see 47 (in game 2026-12-02)"},
    {"opulent", 0x9f2bd2d70c2557d2,
     "no blend-in point in the setpiece: 47 stands on the chair and can't enter or leave (in game 2026-12-02)"},
    {"ancestral", 0x18db2c984e7b2562,
     "inside the Premises trespassing area for the suit: guards find 47 within ~15 s (in game 2026-12-02)"},
    {"opulent", 0x2048664394d51a6f, "47 sits but can't leave the spot or move (in game 2026-12-02)"},
    {"opulent", 0x1eed0a0fe1f5c684, "spa trespassing area: guards spot 47 at once (in game 2026-12-02)"},
    {"opulent", 0xddd2c463276a8616, "47 lies across the table, and the masseuse walks in on him (in game 2026-12-02)"},
    // Bangkok Setpiece_LIP_Roleplay_Lean_01, the restaurant lounge corner.
    {"tiger", 0x5f0b35515945d735, "trespassing area: an NPC spots 47 after about 40 s (in game 2026-12-02)"},
    // Mumbai Setpiece_LIP_Roleplay_Lean_02, the first floor.
    {"mongoose", 0x843fdbc3403d8d22, "trespassing area: 47 is spotted almost at once (in game 2026-12-02)"},
    // Dartmoor Setpiece_HIPS_Kneel_Leaves_05 and Setpiece_LIP_Roleplay_Lean_100CM_01.
    {"ancestral", 0xfd37d38b8e28234a, "right in front of an NPC: 47 is spotted (in game 2026-12-02)"},
    {"ancestral", 0x21509437ce903968, "next to a guard: 47 is spotted (in game 2026-12-02)"},
    // Miami's two Setpiece_Hips_Sit_Normal(_01): a condition false in the suit on the root's m_aValuesothercond
    // keeps 47 in the blend (BlendSpots.inc).
    {"flamingo", 0xc23bc462631ec027, "47 is spotted, and can't leave the blend (in game 2026-12-02)"},
    {"flamingo", 0xfebc51102fd78de8, "47 blends but can't leave the blend (in game 2026-12-02)"},
    // Miami Setpiece_LIP_Roleplay_Lean at -128,-60.
    {"flamingo", 0x66fae94edbf77938, "a guard spots 47 at once (in game 2026-12-23)"},
    // Dubai Setpiece_LIP_Roleplay_Lean and Setpiece_LIP_Roleplay_Sit_Normal_47Ass Sit 2.
    {"golden", 0xa1a02c571217802b, "in a trespassing area with no way out unspotted (in game 2026-12-02)"},
    {"golden", 0x41fe459ef46ea959, "47 is spotted at once (in game 2026-12-02)"},
    // Mendoza Setpiece_Hips_Sit_Wait and Setpiece_Hips_Stand_Table_DrinkWine_100cm_01 at 3,-30.
    {"elegant", 0x18d8f1d09b0f236a, "a guard arrives and spots 47 in about 35 s (in game 2026-12-02)"},
    {"elegant", 0x76b82e8d7d9538dc, "47 is spotted soon (in game 2026-12-02)"},
    // Isle of Sgail Setpiece_LIP_Roleplay_Lean.
    {"magpie", 0x3ef75fa640b7f442, "47 is spotted (in game 2026-12-02)"},
    // Whittleton Creek Setpiece_HIPS_Kneel_Leaves_03, _02, _01, _04 and _05.
    {"skunk", 0x233b5f0947373f0c, "47 is spotted (in game 2026-12-02)"},
    {"skunk", 0x2a3452b24bb35045, "47 is spotted at once (in game 2026-12-02)"},
    {"skunk", 0x4ec010fd5fc8af80, "47 is spotted (in game 2026-12-02)"},
    {"skunk", 0x7446c37d83290a8e, "47 is spotted (in game 2026-12-02)"},
    {"skunk", 0xe92c4a47dc2bc8c5, "47 is spotted (in game 2026-12-02)"},
    // Bangkok Setpiece_LIP_Roleplay_Lean in the restaurant lounge and Setpiece_LIP_Roleplay_Lean_01 in room 205.
    {"tiger", 0x156f3f326b3296f6, "47 is spotted (in game 2026-12-02)"},
    {"tiger", 0xf79123b493252371, "47 is spotted at once (in game 2026-12-02)"},
    // Bangkok Setpiece_LIP_Roleplay_Lean in the VIP suite.
    {"tiger", 0x3910d43eeff4929f, "a bad place to start: taken out by hand (in game 2026-12-28)"},
}};

// The entrances whose vanilla Freelancer start is an override NoAnim blend start (docs/research/random-starts/
// blend-spots.md; entrances from existing-starts.md, observed-entrances.txt and spawns.json):
// - Bangkok override_sicbo Sequence_Evergreen_AtriumBar (HeroSpawn_AtriumBar);
// - Berlin override_meyer Evergreen_StartInBar (Start_Evergreen_Bar) and Sequence_Start_Rooftop
//   (Start_Evergreen_Biker_Rooftop);
// - Dartmoor override_bridge EventReceiver_void_ (Start Evergreen_AlexaBalcony);
// - Mendoza override_sapo "Parking Lot start camera cut" (Start Evergreen_FermentationOverlook, spawn
//   1bccee36c144c619: its setpiece 761dd6e9e9e9c70d stands 0.1 m from that spawn; Parking Lot is a suit start);
// - New York override_blackjack Sequence_Start_WaitingHall (Start_WaitingHall, spawn f76a26694bd35bad: the newspaper
//   sofa 81e6714c2c47ac8f; random-starts/new-york/spawns.json, blend/out/nopins_mild.txt).
constexpr FreelancerBlendEntrance kOwnBlendEntrances[] = {
    {"tiger", {0x719e22d9, 0x4de1, 0x4ab9, {0xbe, 0x77, 0xfe, 0x45, 0xc9, 0x75, 0x0f, 0xc1}}},
    {"edgy", {0x16e5ab63, 0x330f, 0x48e5, {0x8d, 0x7a, 0xf3, 0xff, 0x20, 0x2f, 0x52, 0x1b}}},
    {"edgy", {0x22e52ffa, 0x3c35, 0x4cb4, {0x94, 0xa7, 0x2d, 0x49, 0x3e, 0x14, 0xbe, 0xb2}}},
    {"ancestral", {0x7e17b82c, 0x56a6, 0x4c6c, {0x96, 0x66, 0xb4, 0xae, 0x2a, 0x8c, 0x0a, 0xc3}}},
    {"elegant", {0x3d4de881, 0x48fb, 0x4bb8, {0x81, 0x21, 0xe4, 0xfb, 0x2d, 0xcd, 0x18, 0x2d}}},
    {"raccoon", {0xe0d0e391, 0xa816, 0x48c0, {0xad, 0x62, 0x1f, 0xb9, 0x44, 0xe1, 0x08, 0xf4}}},
};

// The vanilla starts' spawns the appended map variants delete, from tools/variants/variant_audit.py's "Starts of
// Freelancer's scene the option deletes" lines: build-variants/audit/{dartmoor,hokkaido,chongqing}.2026-11-27.txt,
// and for Bangkok, Berlin and Mendoza build-variants/stale-extract-2026-11-26/audit/{bangkok,berlin,mendoza}.txt.
// Only the rows of BlendStartPools.inc; the other deleted spawns are not Freelancer's pool. The Reflection deletes
// agencymarkup_snowcrane's whole HeroSpawns_Snowcrane group and keeps its own HeroSpawn_Bellini (HeroStart.h).
constexpr VariantDeletedStart kVariantDeletedStarts[] = {
    {"envy", "elegant", 0x4746a463e14b9825, "Parking Lot"},
    {"envy", "elegant", 0xcceefaf36ec98504, "Shrine"},
    {"garden_show", "ancestral", 0xaaae70db265926d9, "Default start"},
    {"garden_show", "ancestral", 0xee7e0f5e81eb0d64, "Default start with secondary loops"},
    {"garden_show", "ancestral", 0x06fcd3b4dfce0b60, "Start behind mansion wearing suit"},
    {"garden_show", "ancestral", 0x3cf80f0ed2fcc81c, "Start behind mansion wearing suit with secondary loops"},
    {"gluttony", "wet", 0xd82ece8104b77433, "Rat_Entrance_Default"},
    {"harbinger", "ancestral", 0xee7e0f5e81eb0d64, "Default start with secondary loops"},
    {"harbinger", "ancestral", 0x3cf80f0ed2fcc81c, "Start behind mansion wearing suit with secondary loops"},
    {"liability", "edgy", 0x3015305b46054a66, "Start_ForestTower"},
    {"lust", "edgy", 0x5f75bd2c2bf91e7f, "Start_Club_Entrance"},
    {"lust", "edgy", 0x3015305b46054a66, "Start_ForestTower"},
    {"reflection", "snowcrane", 0x5901c4eb74132892, "HeroSpawn_Restaurant"},
    {"reflection", "snowcrane", 0x11c4c56c3a255baf, "HeroSpawn_Spa"},
    {"reflection", "snowcrane", 0x07c7453eb5e842fa, "HeroSpawn_Morgue"},
    {"sloth", "ancestral", 0xaaae70db265926d9, "Default start"},
    {"sloth", "ancestral", 0xee7e0f5e81eb0d64, "Default start with secondary loops"},
    {"sloth", "ancestral", 0x06fcd3b4dfce0b60, "Start behind mansion wearing suit"},
    {"sloth", "ancestral", 0x3cf80f0ed2fcc81c, "Start behind mansion wearing suit with secondary loops"},
    {"snow_festival", "snowcrane", 0x5901c4eb74132892, "HeroSpawn_Restaurant"},
    {"the_drop", "edgy", 0x3015305b46054a66, "Start_ForestTower"},
    {"the_source", "tiger", 0x0ff88552d827e805, "HeroSpawn"},
};

constexpr BlendVariantSpot kBlendVariantSpots[] = {
#include "BlendVariantSpots.inc"
};

// "43%": a share 0..1 as a whole percent.
std::string Percent(double share) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.0f%%", share * 100.0);
    return text;
}

bool SeedKnown(const std::optional<SeedResolution>& seed) {
    return seed && seed->source != SeedSource::Fallback && seed->seed != 0;
}

} // namespace

const char* BlendStartModeName(BlendStartMode mode) {
    switch (mode) {
        case BlendStartMode::Off: return "off";
        case BlendStartMode::Chance: return "chance";
        case BlendStartMode::Even: return "even";
        case BlendStartMode::EvenNoBlend: return "even over Freelancer's starts";
    }

    return "?";
}

BlendStartSettings BlendStartSettingsOf(const RandomizerConfig& config) {
    BlendStartSettings settings;
    settings.even = config.evenStartingLocations;
    settings.on = config.blendStarts;
    settings.chance = config.blendStartChance;
    return settings;
}

BlendStartMode BlendStartModeOf(const BlendStartSettings& s) {
    if (!s.on)
        return s.even ? BlendStartMode::EvenNoBlend : BlendStartMode::Off;

    return s.even ? BlendStartMode::Even : BlendStartMode::Chance;
}

std::string VariantOptionName(std::string_view option, bool full) {
    return std::string(option) + (full ? " (full version)" : "");
}

std::vector<VanillaStart> VanillaStartsOf(std::string_view sceneKey, std::string_view option) {
    std::vector<VanillaStart> out;

    if (HasOwnStarts(option)) {
        for (const VariantOwnStart& own : kVariantOwnStarts) {
            if (own.option == option && own.start.sceneKey == sceneKey)
                out.push_back(own.start);
        }

        return out;
    }

    for (const VanillaStart& start : kVanillaStarts) {
        if (start.sceneKey == sceneKey)
            out.push_back(start);
    }

    return out;
}

std::optional<uint32_t> BlendStartPoolSize(std::string_view sceneKey) {
    const auto n = std::count_if(std::begin(kVanillaStarts), std::end(kVanillaStarts),
                                 [&](const VanillaStart& start) { return start.sceneKey == sceneKey; });

    if (n == 0)
        return std::nullopt;

    return static_cast<uint32_t>(n);
}

std::span<const VariantDeletedStart> VariantDeletedStarts() {
    return kVariantDeletedStarts;
}

const char* VanillaDropWhyText(VanillaDropWhy why) {
    switch (why) {
        case VanillaDropWhy::Sealed: return "sealed";
        case VanillaDropWhy::Deleted: return "deleted by the variant";
        case VanillaDropWhy::NotFound: return "not in the loaded bricks";
    }

    return "?";
}

VariantVanillaPool VariantVanillaStarts(std::string_view sceneKey, std::string_view option, std::span<const bool> found,
                                        std::span<const VariantDeletedStart> deleted) {
    VariantVanillaPool pool;
    pool.option = std::string(option);
    const std::vector<VanillaStart> starts = VanillaStartsOf(sceneKey, option);

    for (size_t i = 0; i < starts.size(); ++i) {
        const VanillaStart& start = starts[i];
        const bool isDeleted = std::any_of(deleted.begin(), deleted.end(), [&](const VariantDeletedStart& gone) {
            return gone.option == option && gone.sceneKey == sceneKey && gone.spawn == start.spawn;
        });

        if (FindSealedSpawn(option, start.spawn))
            pool.dropped.push_back({i, VanillaDropWhy::Sealed});
        else if (isDeleted)
            pool.dropped.push_back({i, VanillaDropWhy::Deleted});
        else if (i < found.size() && !found[i])
            pool.dropped.push_back({i, VanillaDropWhy::NotFound});
        else
            pool.open.push_back(i);
    }

    return pool;
}

std::string VanillaDropsText(std::string_view sceneKey, std::span<const VanillaDrop> dropped, std::string_view option) {
    const std::vector<VanillaStart> starts = VanillaStartsOf(sceneKey, option);
    std::string text;

    for (const VanillaDrop& drop : dropped) {
        if (!text.empty())
            text += ", ";

        text += drop.start < starts.size() ? std::string(starts[drop.start].name) : std::string("?");
        text += " (";
        text += VanillaDropWhyText(drop.why);
        text += ")";
    }

    return text;
}

std::optional<std::string> BlendStartVariantSkip(std::string_view option, bool full) {
    if (option.empty() || !full || HasOwnStarts(VariantOptionName(option, full)))
        return std::nullopt;

    return "map variant " + std::string(option) + " (replaces the map)";
}

std::vector<VariantStartBlend> VariantStartBlendsOf(std::string_view option) {
    std::vector<VariantStartBlend> out;
    std::copy_if(std::begin(kVariantStartBlends), std::end(kVariantStartBlends), std::back_inserter(out),
                 [&](const VariantStartBlend& row) { return row.option == option; });
    return out;
}

std::span<const BlendVariantSpot> BlendVariantSpots() {
    return kBlendVariantSpots;
}

const BlendVariantSpot* FindBlendVariantSpot(std::string_view option, uint64_t setpiece,
                                             std::span<const BlendVariantSpot> rows) {
    const auto at = std::find_if(rows.begin(), rows.end(), [&](const BlendVariantSpot& row) {
        return row.option == option && row.setpiece == setpiece;
    });
    return at == rows.end() ? nullptr : &*at;
}

std::string BlendVariantDropsText(std::string_view sceneKey, std::string_view option,
                                  std::span<const BlendVariantSpot> rows) {
    std::string text;

    if (option.empty())
        return text;

    for (const BlendSpot& spot : BlendSpots()) {
        if (spot.sceneKey != sceneKey || BlendGradeProbeOnly(spot.grade))
            continue;

        const BlendVariantSpot* row = FindBlendVariantSpot(option, spot.id, rows);

        if (row && row->allowed)
            continue;

        char id[24];
        std::snprintf(id, sizeof(id), "%016llx", static_cast<unsigned long long>(spot.id));
        text += text.empty() ? "" : ", ";
        text += std::string(spot.name) + " " + id + " (";
        text += row ? std::string(row->why) : "no row under " + std::string(option) + " (excluded or not audited)";
        text += ")";
    }

    return text;
}

VanillaCarrier ChooseVanillaCarrier(std::span<const VanillaSpawnFacts> spawns, uint64_t tableSpawn, const Guid& picked,
                                    const Guid& requested) {
    VanillaCarrier out;
    const auto answers = [&](size_t i, const Guid& id) { return spawns[i].entrance && *spawns[i].entrance == id; };

    // The table's spawn by its id, only when it answers the picked or the requested entrance: ids are shared across
    // scenario bricks (d82ece8104b77433), so one answering neither may be another brick's unvetted spawn. One
    // answering the picked entrance wins over one answering the requested entrance, so the pick is never lost to a
    // "nothing to write" on another brick's spawn.
    if (tableSpawn != 0) {
        std::optional<size_t> best;
        bool sealed = false;

        for (const Guid* want : {&picked, &requested}) {
            for (size_t i = 0; i < spawns.size() && !best; ++i) {
                if (spawns[i].id != tableSpawn)
                    continue;

                if (spawns[i].sealed)
                    sealed = true;
                else if (answers(i, *want))
                    best = i;
            }
        }

        if (best) {
            out.spawn = best;
            out.how = VanillaCarrierHow::ById;
            out.answersRequested = answers(*best, requested);
            return out;
        }

        if (sealed) {
            out.sealedById = true;
            return out;
        }
    }

    // No unsealed table spawn answers either entrance: the first unsealed spawn answering the picked entrance.
    for (size_t i = 0; i < spawns.size(); ++i) {
        if (spawns[i].sealed || !answers(i, picked))
            continue;

        out.spawn = i;
        out.how = VanillaCarrierHow::ByEntrance;
        out.answersRequested = answers(i, requested);
        return out;
    }

    return out;
}

std::span<const BlendSpotSkip> BlendSpotSkips() {
    return kBlendSpotSkips;
}

bool BlendSpotSkipped(std::string_view sceneKey, uint64_t id) {
    const std::span<const BlendSpotSkip> skips = BlendSpotSkips();
    return std::any_of(skips.begin(), skips.end(),
                       [&](const BlendSpotSkip& skip) { return skip.sceneKey == sceneKey && skip.id == id; });
}

bool IsFreelancerOwnBlendEntrance(std::string_view sceneKey, const Guid& entrance) {
    return std::any_of(
        std::begin(kOwnBlendEntrances), std::end(kOwnBlendEntrances),
        [&](const FreelancerBlendEntrance& own) { return own.sceneKey == sceneKey && own.entrance == entrance; });
}

bool BlendSpotsBarred(std::string_view scene) {
    return IsShowdownScene(scene);
}

std::vector<size_t> EligibleBlendSpots(std::string_view sceneKey, std::span<const bool> found,
                                       std::span<const BlendSpotSkip> skips, std::string_view option,
                                       std::span<const BlendVariantSpot> variantSpots) {
    const std::span<const BlendSpot> spots = BlendSpots();
    std::vector<size_t> out;
    size_t candidate = 0;

    for (size_t i = 0; i < spots.size(); ++i) {
        if (spots[i].sceneKey != sceneKey)
            continue;

        const bool isFound = candidate < found.size() && found[candidate];
        ++candidate;

        // A probe-only spot (an NPC within 3 m, or not yet swept in game) is never the feature's.
        if (!isFound || BlendGradeProbeOnly(spots[i].grade))
            continue;

        const bool skipped = std::any_of(skips.begin(), skips.end(), [&](const BlendSpotSkip& skip) {
            return skip.sceneKey == sceneKey && skip.id == spots[i].id;
        });

        if (skipped)
            continue;

        // On a map variant, only a spot its row allows.
        if (!option.empty()) {
            const BlendVariantSpot* row = FindBlendVariantSpot(option, spots[i].id, variantSpots);

            if (!row || !row->allowed)
                continue;
        }

        out.push_back(i);
    }

    return out;
}

BlendOdds BlendStartOdds(BlendStartMode mode, std::optional<uint32_t> n, size_t m, double chance) {
    if (mode == BlendStartMode::Off)
        return {0.0, "off"};

    if (!n)
        return {0.0, "no start table row (map not surveyed)"};

    char text[160];

    if (mode == BlendStartMode::EvenNoBlend) {
        std::snprintf(text, sizeof(text), "even over Freelancer's %u starts, 1/%u each (Even starting locations)",
                      static_cast<unsigned>(*n), static_cast<unsigned>(*n));
        return {0.0, text};
    }

    if (mode == BlendStartMode::Even && m == 0) {
        std::snprintf(text, sizeof(text),
                      "no spots found (M 0): even over Freelancer's %u starts, 1/%u each (Even starting locations)",
                      static_cast<unsigned>(*n), static_cast<unsigned>(*n));
        return {0.0, text};
    }

    if (m == 0)
        return {0.0, "no spots found (M 0)"};

    if (mode == BlendStartMode::Even) {
        const double share = static_cast<double>(m) / static_cast<double>(*n + m);
        std::snprintf(text, sizeof(text), "%zu/(%u+%zu) = %s (Even starting locations, N %u from the start table)", m,
                      static_cast<unsigned>(*n), m, Percent(share).c_str(), static_cast<unsigned>(*n));
        return {share, text};
    }

    const double share = std::isfinite(chance) ? std::clamp(chance, 0.0, 1.0) : 0.0;
    std::snprintf(text, sizeof(text), "chance %s (Start blended in, M %zu)", Percent(share).c_str(), m);
    return {share, text};
}

namespace {

// The Chance pick after the roll u (decision.roll), with or without a variant: no share, no blend; u < share blends
// at spot floor(u2 * M) (a second hash).
void PickByChance(BlendStartDecision& decision, const SeedResolution& seed, std::string_view scene, uint64_t key,
                  size_t eligible) {
    const double roll = *decision.roll;

    if (decision.odds.share <= 0.0) {
        decision.why = decision.odds.why;
        return;
    }

    if (roll >= decision.odds.share) {
        char text[64];
        std::snprintf(text, sizeof(text), "roll %.2f >= %s", roll, Percent(decision.odds.share).c_str());
        decision.why = text;
        return;
    }

    const double pick = UniformFromHash(DialHash(seed.seed, scene, "blend_start_spot", key));
    const size_t k = static_cast<size_t>(std::floor(pick * static_cast<double>(eligible)));
    decision.blend = true;
    decision.spot = std::min(k, eligible - 1);
}

// DecideBlendStart on a map variant's load, with the usual rolls: Even picks uniformly over the m allowed
// spots then the open vanilla starts, EvenNoBlend over the open starts, Chance blends at one of the allowed spots.
BlendStartDecision DecideOnVariant(const std::optional<SeedResolution>& seed, std::string_view scene,
                                   const Guid& entrance, size_t m, const BlendStartSettings& settings,
                                   const VariantVanillaPool& variant) {
    BlendStartDecision decision;
    const BlendStartMode mode = BlendStartModeOf(settings);
    const char* option = variant.option.c_str();

    if (mode == BlendStartMode::Off) {
        decision.odds = BlendStartOdds(mode, BlendStartPoolSize(BlendSceneKey(scene)), 0, settings.chance);
        decision.why = decision.odds.why;
        return decision;
    }

    if (!BlendStartPoolSize(BlendSceneKey(scene))) {
        decision.odds = {0.0, "no start table row (map not surveyed)"};
        decision.why = decision.odds.why;
        return decision;
    }

    char text[256];

    if (mode == BlendStartMode::Chance) {
        if (m == 0) {
            std::snprintf(text, sizeof(text), "map variant %s: no blend spot allowed under it (M 0)", option);
            decision.odds = {0.0, text};
            decision.why = decision.odds.why;
            return decision;
        }

        const double share = std::isfinite(settings.chance) ? std::clamp(settings.chance, 0.0, 1.0) : 0.0;
        std::snprintf(text, sizeof(text), "chance %s (Start blended in, M %zu allowed under %s)",
                      Percent(share).c_str(), m, option);
        decision.odds = {share, text};

        if (!SeedKnown(seed)) {
            decision.why = "seed unknown";
            return decision;
        }

        // The same rolls as without a variant, over the allowed spots.
        const uint64_t key = GuidKey(entrance);
        decision.roll = UniformFromHash(DialHash(seed->seed, scene, "blend_start", key));
        PickByChance(decision, *seed, scene, key, m);
        return decision;
    }

    const size_t n = variant.open.size();
    const size_t spots = mode == BlendStartMode::Even ? m : 0;
    const size_t total = n + spots;

    if (total == 0) {
        std::snprintf(text, sizeof(text),
                      "none of Freelancer's starts is open under %s%s (47 starts where the map variant's start fix "
                      "puts him)",
                      option, mode == BlendStartMode::Even ? " and no blend spot is allowed under it" : "");
        decision.odds = {0.0, text};
        decision.why = decision.odds.why;
        return decision;
    }

    if (mode == BlendStartMode::EvenNoBlend)
        std::snprintf(text, sizeof(text),
                      "even over Freelancer's %zu start%s open under %s, 1/%zu each (Even starting locations)", n,
                      n == 1 ? "" : "s", option, n);
    else if (spots == 0)
        std::snprintf(text, sizeof(text),
                      "no blend spot allowed under %s (M 0): even over Freelancer's %zu start%s open under it, 1/%zu "
                      "each (Even starting locations)",
                      option, n, n == 1 ? "" : "s", n);
    else
        std::snprintf(text, sizeof(text),
                      "%zu/(%zu+%zu) = %s (Even starting locations under %s: N %zu open of the start table's %u, M "
                      "%zu allowed)",
                      spots, n, spots, Percent(static_cast<double>(spots) / static_cast<double>(total)).c_str(), option,
                      n, static_cast<unsigned>(VanillaStartsOf(BlendSceneKey(scene), variant.option).size()), spots);

    decision.odds = {static_cast<double>(spots) / static_cast<double>(total), text};

    if (!SeedKnown(seed)) {
        decision.why = "seed unknown";
        return decision;
    }

    // The same roll as without a variant: the allowed spots first, then the open starts.
    const double roll = UniformFromHash(DialHash(seed->seed, scene, "blend_start", GuidKey(entrance)));
    decision.roll = roll;
    const size_t k = std::min(static_cast<size_t>(std::floor(roll * static_cast<double>(total))), total - 1);

    if (k < spots) {
        decision.blend = true;
        decision.spot = k;
        return decision;
    }

    decision.vanilla = variant.open[k - spots];
    std::snprintf(text, sizeof(text), "vanilla start %zu of %zu open", k - spots + 1, n);
    decision.why = text;
    return decision;
}

} // namespace

BlendStartDecision DecideBlendStart(const std::optional<SeedResolution>& seed, std::string_view scene,
                                    const Guid& entrance, size_t eligible, const BlendStartSettings& settings,
                                    const VariantVanillaPool* variant) {
    const BlendStartMode mode = BlendStartModeOf(settings);
    const bool showdown = BlendSpotsBarred(scene);

    // A showdown: M 0. Chance gives no blend start; Even picks among Freelancer's starts alone.
    if (showdown) {
        eligible = 0;

        if (mode == BlendStartMode::Chance) {
            BlendStartDecision decision;
            decision.odds = {0.0, "showdown: no blend spots"};
            decision.why = "showdown";
            return decision;
        }
    }

    if (variant) {
        BlendStartDecision decision = DecideOnVariant(seed, scene, entrance, eligible, settings, *variant);

        if (showdown && mode == BlendStartMode::Even)
            decision.odds.why = "showdown, no blend spots: " + decision.odds.why;

        return decision;
    }

    BlendStartDecision decision;
    const std::optional<uint32_t> n = BlendStartPoolSize(BlendSceneKey(scene));
    decision.odds = BlendStartOdds(mode, n, eligible, settings.chance);

    if (showdown && mode == BlendStartMode::Even && n) {
        char text[160];
        std::snprintf(text, sizeof(text),
                      "showdown, no blend spots (M 0): even over Freelancer's %u starts, 1/%u each (Even starting "
                      "locations)",
                      static_cast<unsigned>(*n), static_cast<unsigned>(*n));
        decision.odds.why = text;
    }

    if (mode == BlendStartMode::Off) {
        decision.why = decision.odds.why;
        return decision;
    }

    if (!SeedKnown(seed)) {
        decision.why = "seed unknown";
        return decision;
    }

    const uint64_t key = GuidKey(entrance);
    const double roll = UniformFromHash(DialHash(seed->seed, scene, "blend_start", key));
    decision.roll = roll;

    if (mode == BlendStartMode::Even || mode == BlendStartMode::EvenNoBlend) {
        if (!n) {
            decision.why = decision.odds.why;
            return decision;
        }

        // One roll over the N + M starts: the spots first (so u < M/(N+M) blends), then the vanilla starts.
        const size_t spots = mode == BlendStartMode::Even ? eligible : 0;
        const size_t total = spots + *n;
        const size_t k = std::min(static_cast<size_t>(std::floor(roll * static_cast<double>(total))), total - 1);

        if (k < spots) {
            decision.blend = true;
            decision.spot = k;
            return decision;
        }

        decision.vanilla = k - spots;
        char text[96];
        std::snprintf(text, sizeof(text), "vanilla start %zu of %u", k - spots + 1, static_cast<unsigned>(*n));
        decision.why = text;
        return decision;
    }

    PickByChance(decision, *seed, scene, key, eligible);
    return decision;
}

BlendStartDecision DecideClosedStart(const std::optional<SeedResolution>& seed, std::string_view scene,
                                     const Guid& entrance, const VariantVanillaPool& variant) {
    const std::vector<VanillaStart> starts = VanillaStartsOf(BlendSceneKey(scene), variant.option);

    for (const size_t i : variant.open) {
        if (ParseGuid(starts[i].entrance) != entrance)
            continue;

        BlendStartDecision kept;
        kept.odds.why = "Even starting locations off: an open requested start is kept";
        kept.why = "the requested start " + std::string(starts[i].name) + " is open under " + variant.option;
        return kept;
    }

    // The same roll and pick as Even starting locations alone.
    BlendStartDecision decision = DecideOnVariant(seed, scene, entrance, 0, {true, false, 0.0}, variant);

    if (!variant.open.empty()) {
        const std::string n = std::to_string(variant.open.size());
        decision.odds.why = "Even starting locations off, but the requested start is closed under " + variant.option +
                            ": even over its " + n + " open starts, 1/" + n + " each";
    }

    return decision;
}

std::optional<std::string> BlendBriefcaseVeto(BriefcaseExpected expected, bool animatedForwarded) {
    if (expected == BriefcaseExpected::No || animatedForwarded)
        return std::nullopt;

    return std::string("the spot can't take a briefcase");
}

void BlendUndoPlan::Push(BlendUndoStep step) {
    m_Steps.push_back(std::move(step));
}

std::vector<BlendUndoStep> BlendUndoPlan::RestoreOrder() const {
    return {m_Steps.rbegin(), m_Steps.rend()};
}

bool BlendUndoPlan::Empty() const {
    return m_Steps.empty();
}

} // namespace fr
