#include "HeroStart.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <vector>

namespace fr {

double StartDistance(StartPoint a, StartPoint b) {
    const double dx = static_cast<double>(a.x) - b.x;
    const double dy = static_cast<double>(a.y) - b.y;
    const double dz = static_cast<double>(a.z) - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

std::span<const DeletedSpawn> KnownDeletedSpawns() {
    // snow_festival: scenario_mamushi deletes agencymarkup_snowcrane's
    // HeroSpawn_Restaurant (5901C4EB74132892) and puts HeroSpawn_Mamushi
    // (5E3D3970F93510C4, entrance aca2b971-..., default) on its spot.
    static const std::array<DeletedSpawn, 1> s_Spawns {{
        {"be6045fd-26ab-4a3b-a6ce-b1ccdf405d09", "HeroSpawn_Restaurant", {-117.0f, 34.79f, -0.47f}},
    }};
    return s_Spawns;
}

std::span<const SealedSpawn> KnownSealedSpawns() {
    // Navmesh evidence (tools/variants/variant_audit.py): floor
    // under Freelancer's navmesh at the spawn, none within 3 m under the
    // variant's. Watched starts (variant_audit.py's "zone" and "npc" findings):
    // the spawn stands inside a trespassing or hostile area the
    // variant adds AND one of the variant's NPCs or acts is within 3 m, so
    // 47 (never disguised in Freelancer) is seen at once. An off-limits start
    // with no one beside it is fine. A Bitter Pill's was seen in play (47
    // started behind Galen Vholes); the other options' are from the game files
    // only.
    // Patient Zero's are from a walk of all its starts in play (2026-12-10),
    // for wider reasons: 47 is soon seen in an area that is off limits on the
    // normal map too (the cliff top, and the kitchen and sleeping quarters,
    // which are disguise starts); the variant deletes the start's intro (the
    // morgue) or its parent entity (the operating theater); or it is a disguise
    // start that makes no sense in the suit, though not dangerous (the garden).
    static const std::array<SealedSpawn, 14> s_Spawns {{
        {"garden_show", 0x44bc69efb5aa958dull, "Start Evergreen_AlexaBalcony",
         "the Garden Show closes the mansion (override_bridge)"},
        {"illusions_of_grandeur", 0x86566aaa4894f5bbull, "HeroSpawn_Barge",
         "Illusions of Grandeur closes the barge (scenario_mongoose)"},
        {"illusions_of_grandeur", 0xc5724fc0bd71ca79ull, "HeroSpawn_Bollywood_Dancer",
         "Illusions of Grandeur closes the Bollywood set (scenario_mongoose)"},
        {"a_bitter_pill", 0x8c10e5329a36e3f9ull, "Evergreen_Spawn_House",
         "A Bitter Pill makes the for-sale house's first floor a hostile area, with Galen Vholes and his guards by the "
         "spawn (scenario_gartersnake)"},
        {"the_undying", 0x778eadc343bab4d9ull, "Start_Kronstad_Engineer",
         "The Undying makes the Kronstad engineers' room a trespassing area, with a guard 0.7 m from the spawn "
         "(mission_sambuca)"},
        {"the_undying_returns", 0x778eadc343bab4d9ull, "Start_Kronstad_Engineer",
         "The Undying Returns makes the Kronstad engineers' room a trespassing area, with a guard 0.7 m from the spawn "
         "(scenario_sambuca2)"},
        {"embrace_of_the_serpent", 0xee87db326b6dce06ull, "HeroSpawn_Jungle",
         "Embrace of the Serpent makes the jungle a trespassing area, with its guards 1-3 m from the spawn "
         "(scenario_anaconda)"},
        {"illusions_of_grandeur", 0x033d8b8196931cdfull, "HeroSpawn_Kashmirian",
         "Illusions of Grandeur makes the chawl a trespassing area, with Kunal 0.5 m from the spawn "
         "(scenario_kingcobra)"},
        // A full variant arms the start fix with "<FullVariant::key> (full version)" (mod/Variants.cpp), not with its
        // option's name ("patient_zero").
        {"patientzero (full version)", 0x4cdba5a4bcb9ffc1ull, "HeroSpawn_Ninja",
         "Patient Zero has two guards (Yasuaki Inagaki, Oliver Drablos) and a handyman stop about 1 m from the spawn, "
         "on a cliff top in a trespassing area (Zone_Outside_Cliffs)"},
        {"patientzero (full version)", 0x07c7453eb5e842faull, "HeroSpawn_Morgue",
         "Patient Zero deletes the start intro that lays 47 on the morgue table (SnowCrane_StartingPoints), so he "
         "stands inside the table and can't move"},
        {"patientzero (full version)", 0x6b2cbf6c68a5bb35ull, "HeroSpawn_Kitchen",
         "a chef-disguise start: in his suit 47 trespasses among the chefs and is seen at once"},
        {"patientzero (full version)", 0x7b38d3ef77d58fbeull, "HeroSpawn_Sleeping_Quarters",
         "a staff-disguise start in a trespassing area: two NPCs walk up and spot 47 in his suit within 10 s"},
        {"patientzero (full version)", 0xb96ba9047d384e00ull, "HeroSpawn_Garden",
         "a handyman-disguise start (raking) that makes no sense in 47's suit"},
        {"patientzero (full version)", 0xe44851f374b30e01ull, "HeroSpawn_OperatingTheater",
         "Patient Zero deletes the surgery setpiece the spawn hangs off (Setpiece_Hips_Stand_LookAtObjects_160cm "
         "83c7ee519200d2f9), so 47 starts at the map's origin, off the playable map"},
    }};
    return s_Spawns;
}

const SealedSpawn* FindSealedSpawn(std::string_view option, uint64_t id, std::span<const SealedSpawn> known) {
    if (id == 0 || option.empty())
        return nullptr;

    for (const SealedSpawn& sealed : known) {
        if (sealed.id == id && sealed.option == option)
            return &sealed;
    }

    return nullptr;
}

bool IsSpawnPointRead(StartPoint point) {
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
        return false;

    return point.x != 0.0f || point.y != 0.0f || point.z != 0.0f;
}

std::span<const OffMapSpawn> KnownOffMapSpawns() {
    // dartmoor showdown, sloth: the variant's default HeroSpawn, a staging spot
    // 500 m above the map.
    static const std::array<OffMapSpawn, 1> s_Spawns {{
        {0x22f118f0776459a5ull, "dartmoor sloth's staging spawn", {-509.04f, -0.10f, 499.99f}},
    }};
    return s_Spawns;
}

namespace {

bool IsKnownOffMap(const HeroSpawnFacts& spawn, std::span<const OffMapSpawn> offMap) {
    if (spawn.id == 0)
        return false;

    for (const OffMapSpawn& known : offMap) {
        if (known.id == spawn.id)
            return true;
    }

    return false;
}

// Read, and within the absolute bounds.
bool IsWithinBounds(const HeroSpawnFacts& spawn) {
    if (!spawn.where || !IsSpawnPointRead(*spawn.where))
        return false;

    return std::fabs(spawn.where->z) <= kOffMapHeightMeters && std::fabs(spawn.where->x) <= kOffMapReachMeters &&
           std::fabs(spawn.where->y) <= kOffMapReachMeters;
}

} // namespace

SpawnPlace SpawnPlaceOf(std::span<const HeroSpawnFacts> spawns, size_t index, std::span<const OffMapSpawn> offMap) {
    if (index >= spawns.size())
        return SpawnPlace::Unknown;

    const HeroSpawnFacts& spawn = spawns[index];

    if (IsKnownOffMap(spawn, offMap))
        return SpawnPlace::OffMap;

    if (!spawn.where || !IsSpawnPointRead(*spawn.where))
        return SpawnPlace::Unknown;

    if (!IsWithinBounds(spawn))
        return SpawnPlace::OffMap;

    // Far up or down from the other spawns on the map.
    std::vector<double> heights;

    for (size_t i = 0; i < spawns.size(); ++i) {
        if (i != index && IsWithinBounds(spawns[i]) && !IsKnownOffMap(spawns[i], offMap))
            heights.push_back(spawns[i].where->z);
    }

    if (heights.size() >= kOffMapPeers) {
        std::sort(heights.begin(), heights.end());
        const size_t half = heights.size() / 2;
        const double median = heights.size() % 2 ? heights[half] : (heights[half - 1] + heights[half]) / 2.0;

        if (std::fabs(spawn.where->z - median) > kOffMapPeerHeightMeters)
            return SpawnPlace::OffMap;
    }

    return SpawnPlace::OnMap;
}

std::string_view SpawnPlaceText(SpawnPlace place) {
    switch (place) {
        case SpawnPlace::Unknown: return "position unknown";
        case SpawnPlace::OnMap: return "on the map";
        case SpawnPlace::OffMap: return "off the map";
    }
    return "unknown";
}

StartDecision DecideHeroStart(std::span<const HeroSpawnFacts> spawns, const std::optional<Guid>& requested,
                              std::span<const DeletedSpawn> deleted, std::span<const OffMapSpawn> offMap) {
    StartDecision out;

    if (!requested || requested->IsEmpty())
        return out;

    for (size_t i = 0; i < spawns.size(); ++i) {
        if (!spawns[i].entrance || *spawns[i].entrance != *requested)
            continue;

        if (spawns[i].sealed) {
            if (!out.sealedRequest) {
                out.sealedRequest = true;
                out.sealedSpawn = i;
            }
        }
        else if (out.matches++ == 0)
            out.spawn = i;
    }

    if (out.matches > 0) {
        out.action = StartAction::Matched;
        return out;
    }

    // Spawns that can be re-pointed: entrance read, not off the map.
    std::vector<bool> usable(spawns.size(), false);

    for (size_t i = 0; i < spawns.size(); ++i) {
        if (!spawns[i].entrance || spawns[i].sealed)
            continue;

        if (SpawnPlaceOf(spawns, i, offMap) == SpawnPlace::OffMap)
            ++out.offMap;
        else
            usable[i] = true;
    }

    const auto pick = [&](size_t i, RepointWhy why) {
        out.action = StartAction::Repoint;
        out.spawn = i;
        out.why = why;
        return out;
    };

    // The spawn on the deleted one's spot (the nearest within kSameSpotMeters).
    for (const DeletedSpawn& gone : deleted) {
        const auto id = ParseGuid(gone.entrance);

        if (!id || *id != *requested)
            continue;

        std::optional<size_t> best;
        double bestDistance = kSameSpotMeters;

        for (size_t i = 0; i < spawns.size(); ++i) {
            if (!usable[i] || !spawns[i].where)
                continue;

            const double distance = StartDistance(*spawns[i].where, gone.where);

            if (distance <= bestDistance) {
                best = i;
                bestDistance = distance;
            }
        }

        if (best)
            return pick(*best, RepointWhy::SameSpot);
    }

    // A default spawn: the variant's own first, then any other brick's.
    for (const bool variant : {true, false}) {
        for (size_t i = 0; i < spawns.size(); ++i) {
            if (usable[i] && spawns[i].isDefault && spawns[i].inVariantBrick == variant)
                return pick(i, variant ? RepointWhy::VariantDefault : RepointWhy::SceneDefault);
        }
    }

    // No default on the map: any readable spawn on it beats a start in the sky.
    for (const bool variant : {true, false}) {
        for (size_t i = 0; i < spawns.size(); ++i) {
            if (usable[i] && spawns[i].inVariantBrick == variant)
                return pick(i, RepointWhy::AnySpawn);
        }
    }

    out.action = out.sealedRequest ? StartAction::SealedOnly
                 : out.offMap > 0  ? StartAction::OffMapOnly
                                   : StartAction::NoSpawn;
    return out;
}

SpawnTurn NextSpawnInTurn(std::span<const HeroSpawnFacts> spawns, size_t cursor, std::span<const OffMapSpawn> offMap) {
    SpawnTurn out;
    out.nextCursor = cursor;

    for (size_t i = 0; i < spawns.size(); ++i) {
        if (spawns[i].entrance && SpawnPlaceOf(spawns, i, offMap) != SpawnPlace::OffMap)
            out.order.push_back(i);
    }

    if (out.order.empty())
        return out;

    std::stable_sort(out.order.begin(), out.order.end(), [&](size_t a, size_t b) {
        return spawns[a].id != spawns[b].id ? spawns[a].id < spawns[b].id : *spawns[a].entrance < *spawns[b].entrance;
    });

    const size_t at = cursor % out.order.size();
    out.spawn = out.order[at];
    out.ordinal = at + 1;
    out.nextCursor = (at + 1) % out.order.size();
    return out;
}

std::string_view RepointWhyText(RepointWhy why) {
    switch (why) {
        case RepointWhy::None: return "none";
        case RepointWhy::SameSpot: return "it stands where the deleted spawn stood";
        case RepointWhy::VariantDefault: return "the map variant's default spawn";
        case RepointWhy::SceneDefault: return "the scene's default spawn";
        case RepointWhy::AnySpawn: return "no default spawn; the first one found";
    }
    return "unknown";
}

SpawnPoint PickSpawnPoint(const std::optional<StartPoint>& own, std::span<const std::optional<StartPoint>> mates) {
    if (own)
        return {own, SpawnPointSource::Own, 0};

    for (size_t i = 0; i < mates.size(); ++i) {
        if (mates[i])
            return {mates[i], SpawnPointSource::TemplateMate, i};
    }

    return {};
}

std::optional<NearestStart> NearestSpawn(std::span<const std::optional<StartPoint>> points, StartPoint hero) {
    std::optional<NearestStart> out;

    for (size_t i = 0; i < points.size(); ++i) {
        if (!points[i])
            continue;

        const double distance = StartDistance(*points[i], hero);

        if (!out || distance < out->distance)
            out = NearestStart {i, distance};
    }

    return out;
}

StartCheck JudgeStart(const StartCheckInput& input) {
    StartCheck out;
    std::vector<std::optional<StartPoint>> points;

    for (const HeroSpawnFacts& spawn : input.spawns)
        points.push_back(spawn.where && IsSpawnPointRead(*spawn.where) ? spawn.where : std::nullopt);

    const std::optional<NearestStart> nearest = NearestSpawn(points, input.hero);

    if (!nearest)
        return out;

    out.spawn = nearest->index;
    out.distance = nearest->distance;
    out.nearest = nearest->distance;

    // Near a spawn on the map (47 stuck at an off-map staging spawn is no start).
    if (nearest->distance <= kHeroFarMeters &&
        SpawnPlaceOf(input.spawns, nearest->index, input.offMap) != SpawnPlace::OffMap) {
        out.verdict = StartVerdict::AtSpawn;
        return out;
    }

    // In the sky: off the map outright, or well above every spawn on it (all
    // read spawns when none is known to be on it).
    const StartPoint hero = input.hero;
    out.offMapHero = std::fabs(hero.z) > kOffMapHeightMeters || std::fabs(hero.x) > kOffMapReachMeters ||
                     std::fabs(hero.y) > kOffMapReachMeters;
    std::optional<double> top;
    std::optional<double> topAny;

    for (size_t i = 0; i < input.spawns.size(); ++i) {
        if (!points[i])
            continue;

        const double z = points[i]->z;
        topAny = topAny ? std::max(*topAny, z) : z;

        if (SpawnPlaceOf(input.spawns, i, input.offMap) == SpawnPlace::OnMap)
            top = top ? std::max(*top, z) : z;
    }

    out.aboveTop = hero.z - (top ? *top : *topAny);

    if (out.offMapHero || out.aboveTop > kHeroAboveSpawnsMeters) {
        out.verdict = StartVerdict::Placeholder;
        return out;
    }

    // First seen at a spawn: he started there.
    if (input.firstSeen) {
        if (const std::optional<NearestStart> first = NearestSpawn(points, *input.firstSeen);
            first && first->distance <= kHeroFarMeters &&
            SpawnPlaceOf(input.spawns, first->index, input.offMap) != SpawnPlace::OffMap) {
            out.verdict = StartVerdict::LeftSpawn;
            out.evidence = StartEvidence::FirstSeen;
            out.spawn = first->index;
            out.distance = StartDistance(*points[first->index], hero);
            return out;
        }
    }

    // The game reported the requested start, and he is on its spawn's level, within an intro's reach of it.
    if (input.locationReported && input.answering && *input.answering < points.size() && points[*input.answering] &&
        std::fabs(static_cast<double>(hero.z) - points[*input.answering]->z) <= kHeroSpawnLevelMeters &&
        std::hypot(static_cast<double>(hero.x) - points[*input.answering]->x,
                   static_cast<double>(hero.y) - points[*input.answering]->y) <= kHeroIntroReachMeters) {
        out.verdict = StartVerdict::LeftSpawn;
        out.evidence = StartEvidence::LocationReported;
        out.spawn = *input.answering;
        out.distance = StartDistance(*points[*input.answering], hero);
        return out;
    }

    out.verdict = StartVerdict::Away;
    return out;
}

bool LocationNamesStart(const std::optional<Guid>& reported, std::span<const std::optional<Guid>> authored,
                        std::optional<size_t> answering) {
    if (!reported || !answering || *answering >= authored.size() || !authored[*answering])
        return false;

    return *authored[*answering] == *reported;
}

} // namespace fr
