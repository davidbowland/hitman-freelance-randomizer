// The supplier zone (see SupplierZone.h). Every engine read and write goes
// through the guarded helpers.

#include "SupplierZone.h"

#include "../core/GameIds.h" // fr::kSupplierPackageTblu
#include "ActorReads.h"
#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h" // ReadEntityClassName
#include "LogTopics.h"
#include "ModLog.h"
#include "SpatialProps.h"

#include <Globals.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr std::string_view kTag = "supplier zone";
constexpr std::string_view kBoxClass = "ZBoxVolumeEntity";
constexpr size_t kMaxPrivateVolumes = 16;
constexpr size_t kMaxExcluded = 64;
constexpr double kNearMeters = 12.0;  // proximity diagnostics within this distance of a helper
constexpr double kCheckSeconds = 2.0; // ... at most this often per helper
constexpr size_t kMaxNames = 3;       // NPCs named per count
constexpr size_t kMaxCheckLines = 60; // diagnostics lines per scene

struct Identity {
    uint64_t id = 0;
    std::string cls;
};

Identity IdentityOf(ZEntityType** p_Entity) {
    Identity s_Out;

    if (p_Entity && ReadEntityClassName(p_Entity, s_Out.cls, &s_Out.id))
        s_Out.cls.clear();

    return s_Out;
}

std::string AtText(const std::optional<fr::SpatialTransform>& p_At) {
    if (!p_At)
        return "at (unread)";

    return fmt::format("at ({:.2f}, {:.2f}, {:.2f})", p_At->at[0], p_At->at[1], p_At->at[2]);
}

std::optional<fr::WorldPoint> PointOf(ZEntityType** p_Entity) {
    const std::optional<WorldPosition> s_At = ReadWorldPosition(p_Entity);

    if (!s_At)
        return std::nullopt;

    return fr::WorldPoint {s_At->x, s_At->y, s_At->z};
}

double DistanceOf(const fr::WorldPoint& a, const fr::WorldPoint& b) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

// The box as it reads now, or empty.
std::optional<fr::CrateBox> ReadBox(ZEntityType** p_Box) {
    const std::optional<fr::SpatialTransform> s_World = ReadSpatial(p_Box);
    const std::optional<std::array<double, 3>> s_Size = ReadVector3Property(p_Box, kBoxSizeProperty);

    if (!s_World || !s_Size)
        return std::nullopt;

    return fr::CrateBox {*s_World, *s_Size};
}

// The box from its cached world transform, never refreshed through the engine (RestoreAll's check, which can run
// off the game thread); empty when unread or stale.
std::optional<fr::CrateBox> ReadCachedBox(ZEntityType** p_Box) {
    const PositionRead s_Read = ReadPosition(p_Box, false);

    if (s_Read.faultCode || !s_Read.at || !s_Read.axes)
        return std::nullopt;

    const std::optional<std::array<double, 3>> s_Size = ReadVector3Property(p_Box, kBoxSizeProperty);

    if (!s_Size)
        return std::nullopt;

    return fr::CrateBox {fr::SpatialTransform {*s_Read.axes, {s_Read.at->x, s_Read.at->y, s_Read.at->z}}, *s_Size};
}

// Writes the size, then the transform; true when the box then reads back as p_Want. *p_Why says why not.
// p_GameThread false (RestoreAll at the mod's unload, which can run off the game thread): nothing is refreshed
// through the engine, so the box isn't read back; true when both writes report success.
bool WriteBox(ZEntityType** p_Box, const fr::CrateBox& p_Want, std::string* p_Why, bool p_GameThread = true) {
    std::string s_How;

    if (!WriteVector3Property(p_Box, kBoxSizeProperty, p_Want.size, &s_How)) {
        *p_Why = s_How;
        return false;
    }

    if (!WriteSpatialTransform(p_Box, p_Want.world, &s_How, p_GameThread)) {
        *p_Why = s_How;
        return false;
    }

    if (!p_GameThread)
        return true;

    // Both read back as one box (the same rule as the session memory's).
    const std::optional<fr::CrateBox> s_Back = ReadBox(p_Box);

    if (!s_Back || fr::NextSupplierZoneStep(true, *s_Back, fr::SupplierZoneMemory {p_Want, p_Want}) !=
                       fr::SupplierZoneStep::AlreadyResized) {
        *p_Why = s_Back ? "the box did not read back as written" : "the box is unreadable after the write";
        return false;
    }

    return true;
}

} // namespace

// --- Apply ---

void SupplierZone::Apply(std::string_view p_Scene, const std::vector<ZEntityType**>& p_Helpers,
                         const std::vector<ZEntityType**>& p_Boxes, size_t p_Bricks) noexcept {
    Contained(kTag, "apply", [&] { ApplyBody(p_Scene, p_Helpers, p_Boxes, p_Bricks); });
}

void SupplierZone::ApplyBody(std::string_view p_Scene, const std::vector<ZEntityType**>& p_Helpers,
                             const std::vector<ZEntityType**>& p_Boxes, size_t p_Bricks) {
    OnSceneClear();
    m_Scene = ShortSceneName(p_Scene);
    const bool s_On = On();

    if (p_Helpers.empty()) {
        if (s_On)
            LogTo(fr::LogTopic::SupplierCrates,
                  "supplier zone: {}: no supplier package helper (TBLU {:016X}) in {} bricks", m_Scene,
                  fr::kSupplierPackageTblu, p_Bricks);

        return;
    }

    Tally s_Tally;
    size_t s_BoxCount = 0;

    for (ZEntityType** s_Helper : p_Helpers) {
        Watched s_Watched;
        s_Watched.helper = s_Helper;
        s_Watched.id = IdentityOf(s_Helper).id;
        const std::optional<fr::SpatialTransform> s_At = ReadSpatial(s_Helper);

        if (s_At)
            s_Watched.at = {s_At->at[0], s_At->at[1], s_At->at[2]};

        const RefRead s_Actor = ReadEntityRefProperty(s_Helper, "m_rActorProvider");
        const RefArrayRead s_Exclusion = ReadEntityRefArray(s_Helper, "exclusionList", kMaxExcluded);

        if (s_Actor.why.empty() && s_Actor.entity)
            s_Watched.excluded.push_back(s_Actor.entity);

        for (ZEntityType** s_Entity : s_Exclusion.entities) {
            if (s_Entity)
                s_Watched.excluded.push_back(s_Entity);
        }

        s_Watched.excludedFrom = fmt::format(
            "m_rActorProvider {}, exclusionList {}",
            s_Actor.why.empty() ? (s_Actor.entity ? "read" : "empty") : s_Actor.why,
            s_Exclusion.why.empty() ? fmt::format("{} entries", s_Exclusion.entities.size()) : s_Exclusion.why);
        const std::string s_Prefix =
            fmt::format("supplier zone: {}: supplier {} {}", m_Scene, IdText(s_Watched.id), AtText(s_At));
        std::string s_Via;
        const std::vector<ZEntityType**> s_Boxes = BoxesOf(s_Helper, p_Boxes, &s_Via);

        if (s_Boxes.empty()) {
            if (s_On)
                LogTo(fr::LogTopic::SupplierCrates, "{}: no private volume found ({})", s_Prefix, s_Via);

            continue;
        }

        for (ZEntityType** s_Box : s_Boxes) {
            ++s_BoxCount;
            ApplyBox(s_On, fmt::format("{}: box {} (via {})", s_Prefix, IdText(IdentityOf(s_Box).id), s_Via), s_Box,
                     s_Watched, s_Tally);
        }

        if (s_On && s_At)
            m_Watched.push_back(std::move(s_Watched));
    }

    // Off: a summary only after a box line (a restore, a failed one, or a foreign size).
    if (!s_On && s_Tally.restored + s_Tally.notWritten + s_Tally.foreign == 0)
        return;

    const auto s_SmallestText = [](const std::optional<Smallest>& p_Smallest) {
        return p_Smallest ? fmt::format("{} ({})", fr::DescribeSupplierBox(p_Smallest->size), p_Smallest->label)
                          : std::string("none read");
    };
    // Off, no original is read (a restore writes the remembered one back): the smallest parts are left out.
    const std::string s_Smallest = s_On ? fmt::format("; smallest original here {}, smallest this session {}",
                                                      s_SmallestText(m_SmallestHere), s_SmallestText(m_SmallestSession))
                                        : std::string();
    const fr::SupplierZoneTarget& t = fr::kSupplierZoneTarget;
    LogTo(fr::LogTopic::SupplierCrates,
          "supplier zone: {}: {} supplier helpers, {} boxes ({} resized, {} already resized, {} within target, {} "
          "restored, {} foreign, {} not written, {} left as written){}; target {}",
          m_Scene, p_Helpers.size(), s_BoxCount, s_Tally.resized, s_Tally.already, s_Tally.within, s_Tally.restored,
          s_Tally.foreign, s_Tally.notWritten, s_Tally.leftWritten, s_Smallest,
          fr::DescribeSupplierBox({t.longSide, t.shortSide, t.height}));
}

// The helper's boxes: its privateVolume's, else the collected boxes parented to it. *p_Via says which, or why none.
std::vector<ZEntityType**> SupplierZone::BoxesOf(ZEntityType** p_Helper, const std::vector<ZEntityType**>& p_Boxes,
                                                 std::string* p_Via) {
    std::vector<ZEntityType**> s_Out;
    const RefArrayRead s_Volume = ReadEntityRefArray(p_Helper, "privateVolume", kMaxPrivateVolumes);

    for (ZEntityType** s_Entity : s_Volume.entities) {
        if (s_Entity && IdentityOf(s_Entity).cls == kBoxClass)
            s_Out.push_back(s_Entity);
    }

    if (!s_Out.empty()) {
        *p_Via = "privateVolume";
        return s_Out;
    }

    for (ZEntityType** s_Box : p_Boxes) {
        const RefRead s_Parent = ReadEntityRefProperty(s_Box, "m_eidParent");

        if (s_Parent.why.empty() && s_Parent.entity == p_Helper)
            s_Out.push_back(s_Box);
    }

    *p_Via = !s_Out.empty()         ? std::string("parent")
             : s_Volume.why.empty() ? fmt::format("privateVolume holds no box of {} entities, no box parented to it",
                                                  s_Volume.entities.size())
                                    : fmt::format("privateVolume {}, no box parented to it", s_Volume.why);
    return s_Out;
}

void SupplierZone::ApplyBox(bool p_On, const std::string& p_Prefix, ZEntityType** p_Box, Watched& p_Watched,
                            Tally& p_Tally) {
    const std::optional<fr::CrateBox> s_Now = ReadBox(p_Box);

    if (!s_Now) {
        if (p_On) {
            ++p_Tally.notWritten;
            LogTo(fr::LogTopic::SupplierCrates, "{}: NOT WRITTEN: its transform or {} is unreadable", p_Prefix,
                  kBoxSizeProperty);
        }

        return;
    }

    // Read in this scene: RestoreAll may read it until the next scene clear.
    m_Loaded.insert(p_Box);
    const auto s_Found = m_Memory.find(p_Box);
    const std::optional<fr::SupplierZoneMemory> s_Memory =
        s_Found == m_Memory.end() ? std::nullopt : std::optional(s_Found->second);
    const std::string s_NowText = fr::DescribeSupplierBox(s_Now->size);

    switch (fr::NextSupplierZoneStep(p_On, *s_Now, s_Memory)) {
        case fr::SupplierZoneStep::Skip: return;

        case fr::SupplierZoneStep::Forget: Remember(p_Box, std::nullopt); return;

        case fr::SupplierZoneStep::Foreign:
            Remember(p_Box, std::nullopt);
            ++p_Tally.foreign;
            LogTo(fr::LogTopic::SupplierCrates, "{}: foreign size {}: left alone", p_Prefix, s_NowText);
            p_Watched.boxes.push_back({*s_Now, *s_Now});
            return;

        case fr::SupplierZoneStep::AlreadyResized:
            ++p_Tally.already;
            NoteOriginal(s_Memory->original.size, IdText(IdentityOf(p_Box).id));
            LogTo(fr::LogTopic::SupplierCrates, "{}: {}: already resized (original from memory: {})", p_Prefix,
                  s_NowText, fr::DescribeSupplierBox(s_Memory->original.size));
            p_Watched.boxes.push_back({s_Memory->original, *s_Now});
            return;

        case fr::SupplierZoneStep::Restore: {
            std::string s_Why;

            if (WriteBox(p_Box, s_Memory->original, &s_Why)) {
                Remember(p_Box, std::nullopt);
                ++p_Tally.restored;
                LogTo(fr::LogTopic::SupplierCrates, "{}: {} -> {}: restored (supplier_small_zone off)", p_Prefix,
                      s_NowText, fr::DescribeSupplierBox(s_Memory->original.size));
            }
            else {
                // The size may be written and the transform not: the mod's box back, so the next load still
                // knows it (a half-written box reads as foreign there, and the original is lost).
                const std::string s_Restore =
                    fmt::format("{} -> {}", s_NowText, fr::DescribeSupplierBox(s_Memory->original.size));
                std::string s_BackWhy;

                if (WriteBox(p_Box, s_Memory->written, &s_BackWhy)) {
                    ++p_Tally.notWritten;
                    LogTo(fr::LogTopic::SupplierCrates, "{}: {}: NOT WRITTEN: restore: {}", p_Prefix, s_Restore, s_Why);
                }
                else {
                    ++p_Tally.leftWritten;
                    LogTo(fr::LogTopic::SupplierCrates, "{}: {}: LEFT AS WRITTEN: restore: {}; rollback: {}", p_Prefix,
                          s_Restore, s_Why, s_BackWhy);
                }
            }

            return;
        }

        case fr::SupplierZoneStep::Fit: break;
    }

    const fr::CrateBox& s_Original = *s_Now;
    const std::string s_Id = IdText(IdentityOf(p_Box).id);
    NoteOriginal(s_Original.size, s_Id);

    if (fr::SmallerThanSupplierZoneTarget(s_Original.size))
        LogTo(fr::LogTopic::SupplierCrates,
              "supplier zone: box {} ({}) is SMALLER than the target: update fr::kSupplierZoneTarget", s_Id, s_NowText);

    const std::optional<fr::SupplierZoneFit> s_Fit = fr::FitSupplierZone(s_Original);

    if (!s_Fit) {
        Remember(p_Box, std::nullopt);
        ++p_Tally.notWritten;
        LogTo(fr::LogTopic::SupplierCrates, "{}: {}: NOT WRITTEN: can't be fitted (a size or the rotation is unusable)",
              p_Prefix, s_NowText);
        p_Watched.boxes.push_back({s_Original, s_Original});
        return;
    }

    if (!s_Fit->changed) {
        Remember(p_Box, std::nullopt);
        ++p_Tally.within;
        LogTo(fr::LogTopic::SupplierCrates, "{}: {}: within target", p_Prefix, s_NowText);
        p_Watched.boxes.push_back({s_Original, s_Original});
        return;
    }

    const std::string s_Change = fmt::format(
        "{} -> {}, bottom kept (center down {:.2f} m){}", s_NowText, fr::DescribeSupplierBox(s_Fit->box.size),
        std::fabs(s_Original.world.at[2] - s_Fit->box.world.at[2]), s_Fit->tilted ? ", tilted" : "");
    std::string s_Why;

    if (WriteBox(p_Box, s_Fit->box, &s_Why)) {
        Remember(p_Box, fr::SupplierZoneMemory {s_Original, s_Fit->box});
        ++p_Tally.resized;
        LogTo(fr::LogTopic::SupplierCrates, "{}: {}; read back ok", p_Prefix, s_Change);
        p_Watched.boxes.push_back({s_Original, s_Fit->box});
        return;
    }

    // Both back to the original.
    std::string s_BackWhy;

    if (WriteBox(p_Box, s_Original, &s_BackWhy)) {
        Remember(p_Box, std::nullopt);
        ++p_Tally.notWritten;
        LogTo(fr::LogTopic::SupplierCrates, "{}: {}: NOT WRITTEN: {}", p_Prefix, s_Change, s_Why);
        p_Watched.boxes.push_back({s_Original, s_Original});
        return;
    }

    Remember(p_Box, fr::SupplierZoneMemory {s_Original, s_Fit->box});
    ++p_Tally.leftWritten;
    LogTo(fr::LogTopic::SupplierCrates, "{}: {}: LEFT AS WRITTEN: {}; rollback: {}", p_Prefix, s_Change, s_Why,
          s_BackWhy);
    p_Watched.boxes.push_back({s_Original, ReadBox(p_Box).value_or(s_Fit->box)});
}

void SupplierZone::Remember(ZEntityType** p_Box, std::optional<fr::SupplierZoneMemory> p_Memory) {
    if (p_Memory)
        m_Memory.insert_or_assign(p_Box, *p_Memory);
    else
        m_Memory.erase(p_Box);

    m_Remembered.store(m_Memory.size(), std::memory_order_relaxed);
}

void SupplierZone::NoteOriginal(const std::array<double, 3>& p_Size, const std::string& p_Label) {
    if (!m_SmallestHere || fr::SmallerSupplierBox(p_Size, m_SmallestHere->size))
        m_SmallestHere = Smallest {p_Size, p_Label};

    if (!m_SmallestSession || fr::SmallerSupplierBox(p_Size, m_SmallestSession->size))
        m_SmallestSession = Smallest {p_Size, fmt::format("{}, {}", p_Label, m_Scene)};
}

// --- Diagnostics ---

void SupplierZone::Tick(double p_Play) noexcept {
    if (m_Watched.empty() || m_Lines >= kMaxCheckLines)
        return;

    Contained(kTag, "frame update", [&] {
        const std::optional<fr::WorldPoint> s_Hero = PointOf(ReadHeroEntity());

        if (!s_Hero)
            return;

        for (Watched& s_Watched : m_Watched) {
            const double s_Distance = DistanceOf(*s_Hero, s_Watched.at);

            if (s_Distance > kNearMeters || (s_Watched.lastCheck && p_Play - *s_Watched.lastCheck < kCheckSeconds))
                continue;

            s_Watched.lastCheck = p_Play;
            Check(s_Watched, fmt::format("near: 47 at {:.1f} m", s_Distance), true);
        }
    });
}

void SupplierZone::OnSupplierVisited() noexcept {
    if (m_Watched.empty() || m_Lines >= kMaxCheckLines)
        return;

    Contained(kTag, "supplier visited", [&] {
        const std::optional<fr::WorldPoint> s_Hero = PointOf(ReadHeroEntity());

        if (!s_Hero)
            return;

        Watched* s_Nearest = nullptr;
        double s_Best = std::numeric_limits<double>::infinity();

        for (Watched& s_Watched : m_Watched) {
            const double s_Distance = DistanceOf(*s_Hero, s_Watched.at);

            if (s_Distance < s_Best) {
                s_Best = s_Distance;
                s_Nearest = &s_Watched;
            }
        }

        if (s_Nearest)
            Check(*s_Nearest, fmt::format("visited: 47 at {:.1f} m", s_Best), false);
    });
}

// Counts the activated NPCs inside the vanilla boxes and inside the mod's; one line (with p_OnlyChanged, only when
// the counts differ from the last line's).
void SupplierZone::Check(Watched& p_Watched, const std::string& p_Why, bool p_OnlyChanged) {
    std::vector<ActorRef> s_Actors;
    size_t s_Total = 0;

    if (!Globals::ActorManager || ReadActivatedActors(Globals::ActorManager, s_Actors, &s_Total))
        return;

    struct Count {
        size_t n = 0;
        std::vector<std::string> names;
    };

    Count s_Vanilla;
    Count s_Mod;
    size_t s_Matched = 0;

    for (const auto& [s_Entity, s_Actor] : s_Actors) {
        if (!s_Entity || !s_Actor)
            continue;

        if (std::find(p_Watched.excluded.begin(), p_Watched.excluded.end(), s_Entity) != p_Watched.excluded.end()) {
            ++s_Matched;
            continue;
        }

        const std::optional<fr::WorldPoint> s_At = PointOf(s_Entity);

        if (!s_At)
            continue;

        const bool s_InVanilla = std::any_of(p_Watched.boxes.begin(), p_Watched.boxes.end(),
                                             [&](const WatchedBox& b) { return fr::InSupplierBox(*s_At, b.vanilla); });
        const bool s_InMod = std::any_of(p_Watched.boxes.begin(), p_Watched.boxes.end(),
                                         [&](const WatchedBox& b) { return fr::InSupplierBox(*s_At, b.now); });

        if (!s_InVanilla && !s_InMod)
            continue;

        NameOut s_Name {};
        const std::string s_Text = SafeActorName(s_Actor, &s_Name) ? std::string("?") : std::string(s_Name.text);
        const auto s_Add = [&](Count& c) {
            if (c.names.size() < kMaxNames)
                c.names.push_back(s_Text);

            ++c.n;
        };

        if (s_InVanilla)
            s_Add(s_Vanilla);

        if (s_InMod)
            s_Add(s_Mod);
    }

    // Once per helper: whether his own NPCs are among the activated actors at all (else the exclusion does nothing).
    if (!p_Watched.excludedLogged) {
        p_Watched.excludedLogged = true;
        LogTo(fr::LogTopic::SupplierCrates,
              "supplier zone check: {}: supplier {}: {} of {} excluded entities ({}) matched among {} activated actors",
              m_Scene, IdText(p_Watched.id), s_Matched, p_Watched.excluded.size(), p_Watched.excludedFrom,
              s_Actors.size());
    }

    const auto s_CountText = [](const Count& c) {
        if (!c.n)
            return std::string("0");

        std::string s_Names;

        for (const std::string& s_Name : c.names)
            s_Names += (s_Names.empty() ? "" : ", ") + s_Name;

        return fmt::format("{} ({}{})", c.n, s_Names, c.n > c.names.size() ? ", ..." : "");
    };
    std::string s_Counts =
        fmt::format("inside the vanilla box {}, inside the mod's box {}", s_CountText(s_Vanilla), s_CountText(s_Mod));

    if (p_OnlyChanged && s_Counts == p_Watched.lastCounts)
        return;

    Line(fmt::format("supplier zone check: {}: supplier {} ({}): {}", m_Scene, IdText(p_Watched.id), p_Why, s_Counts));
    p_Watched.lastCounts = std::move(s_Counts);
}

void SupplierZone::Line(const std::string& p_Text) {
    if (m_Lines >= kMaxCheckLines)
        return;

    ++m_Lines;
    LogTo(fr::LogTopic::SupplierCrates, "{}{}", p_Text,
          m_Lines == kMaxCheckLines ? " (no more check lines this scene)" : "");
}

// --- Clear ---

void SupplierZone::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        m_Scene.clear();
        m_Loaded.clear();
        m_SmallestHere.reset();
        m_Watched.clear();
        m_Lines = 0;
    });
}

void SupplierZone::ForgetSession() noexcept {
    Contained(kTag, "main menu", [&] {
        if (!m_Memory.empty())
            LogTo(fr::LogTopic::SupplierCrates, "supplier zone: main menu: {} remembered boxes forgotten",
                  m_Memory.size());

        m_Memory.clear();
        m_Loaded.clear();
        m_Remembered.store(0, std::memory_order_relaxed);
    });
}

void SupplierZone::RestoreAll(const char* p_Why, bool p_GameThread) noexcept {
    Contained(kTag, "restore all", [&] {
        if (m_Memory.empty()) {
            m_Loaded.clear();
            return;
        }

        size_t s_Restored = 0;
        size_t s_Skipped = 0;
        size_t s_Failed = 0;
        size_t s_Unloaded = 0;

        for (const auto& [s_Box, s_Memory] : m_Memory) {
            // Not found by the last Apply: its brick may be unloaded, so the pointer is never read.
            if (!m_Loaded.contains(s_Box)) {
                ++s_Unloaded;
                continue;
            }

            // Read first, without a refresh: a box written by something else (or with a stale cache) is left alone.
            const std::optional<fr::CrateBox> s_Now = ReadCachedBox(s_Box);

            if (!s_Now || fr::NextSupplierZoneStep(false, *s_Now, s_Memory) != fr::SupplierZoneStep::Restore) {
                ++s_Skipped;
                continue;
            }

            std::string s_Why;

            if (WriteBox(s_Box, s_Memory.original, &s_Why, p_GameThread)) {
                ++s_Restored;
            }
            else {
                ++s_Failed;
                LogTo(fr::LogTopic::SupplierCrates, "supplier zone: {}: box {}: NOT WRITTEN: restore: {}", p_Why,
                      IdText(IdentityOf(s_Box).id), s_Why);
            }
        }

        LogTo(fr::LogTopic::SupplierCrates,
              "supplier zone: {}: {} remembered boxes: {} restored, {} not as the mod wrote them (left alone), {} not "
              "written, {} not in the loaded scene (not read); memory forgotten",
              p_Why, m_Memory.size(), s_Restored, s_Skipped, s_Failed, s_Unloaded);
        m_Memory.clear();
        m_Loaded.clear();
        m_Remembered.store(0, std::memory_order_relaxed);
    });
}
