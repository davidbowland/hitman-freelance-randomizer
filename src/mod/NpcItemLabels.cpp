// The NPC item labels (see NpcItemLabels.h). Engine reads go through the guarded reads of ActorReads.h and
// EntityReads.h. The one write: ReadPosition(..., true) for 47 and the labeled actors, which has the engine refresh a
// stale world-transform cache (ZSpatialEntity_UpdateCachedWorldMat); the walk's other reads are raw.

#include "NpcItemLabels.h"

#include "ActorReads.h"
#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h" // ReadEntityClassName
#include "LogTopics.h"
#include "ModLog.h"

#include "../core/PickupNotice.h" // fr::PickupNoticeFontScale

#include <Globals.h>
#include <IModSDK.h>

#include <Glacier/ZMath.h>

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <set>

namespace {

constexpr std::string_view kTag = "npc labels";
constexpr uint32_t kMaxActorLines = 60;         // per mission, actors that are not NpcLabelNotable
constexpr uint32_t kMaxNotableActorLines = 300; // per mission, actors with a not-yet-owned item or a key
constexpr uint32_t kMaxChangeLines = 100;       // per mission

int64_t SteadyNow() {
    return std::chrono::steady_clock::now().time_since_epoch().count();
}

double MsSince(std::chrono::steady_clock::time_point p_Start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - p_Start).count();
}

float Distance(const WorldPosition& p_A, const WorldPosition& p_B) {
    return std::hypot(p_A.x - p_B.x, p_A.y - p_B.y, p_A.z - p_B.z);
}

std::string IdsText(const std::vector<fr::Guid>& p_Ids) {
    std::string s_Out;

    for (const fr::Guid& s_Id : p_Ids)
        s_Out += (s_Out.empty() ? "" : ", ") + fr::FormatGuid(s_Id);

    return s_Out;
}

std::string OptionalIdText(const std::optional<fr::Guid>& p_Id) {
    return p_Id ? fr::FormatGuid(*p_Id) : std::string("none");
}

// For the log: the label's lines on one line.
std::string OneLine(std::string p_Text) {
    std::replace(p_Text.begin(), p_Text.end(), '\n', '|');
    return p_Text;
}

} // namespace

void NpcItemLabels::Configure(bool p_On, bool p_Keys, double p_Range, bool p_All) {
    m_On.store(p_On, std::memory_order_relaxed);
    m_Keys.store(p_Keys, std::memory_order_relaxed);
    m_All.store(p_All, std::memory_order_relaxed);
    m_Range.store(fr::ClampNpcLabelRange(p_Range), std::memory_order_relaxed);
}

std::string NpcItemLabels::KeySeenBy(const fr::Guid& p_Id) const {
    std::lock_guard s_Lock(m_KeyMutex);
    const auto s_It = m_KeySeen.find(p_Id);
    std::string s_Out;

    if (s_It == m_KeySeen.end())
        return s_Out;

    for (const std::string& s_Name : s_It->second)
        s_Out += fmt::format("{}\"{}\"", s_Out.empty() ? "" : ", ", s_Name);

    return s_Out;
}

std::string NpcItemLabels::ItemText(const fr::Guid& p_Id) const {
    const std::string s_Name = m_Name ? m_Name(p_Id) : std::string();
    return fmt::format("{} \"{}\"", fr::FormatGuid(p_Id), s_Name);
}

void NpcItemLabels::Fault(const char* p_Step, uint32_t p_Code) {
    ++m_Faults;

    if (m_FaultSteps.insert(p_Step).second)
        LogTo(fr::LogTopic::Loadout, "npc labels: {} faulted 0x{:08X}", p_Step, p_Code);
}

void NpcItemLabels::OnSceneClear() noexcept {
    Contained(kTag, "scene clear", [&] {
        if (m_Refreshes > 0) {
            const size_t s_Labeled = static_cast<size_t>(
                std::count_if(m_Seen.begin(), m_Seen.end(), [](const auto& p_Seen) { return p_Seen.second.labeled; }));
            LogTo(fr::LogTopic::Loadout,
                  "npc labels: scene clear: {} actors seen within range, {} labeled, {} refreshes, slowest refresh "
                  "{:.2f} ms, faults {}, stale positions skipped {}; suppressed {} actor lines (caps {}, {} for "
                  "actors with a not-yet-owned item or a key) and {} change lines (cap {})",
                  m_Seen.size(), s_Labeled, m_Refreshes, m_SlowestMs, m_Faults, m_StaleSkips, m_ActorLinesSuppressed,
                  kMaxActorLines, kMaxNotableActorLines, m_ChangeLinesSuppressed, kMaxChangeLines);
        }

        m_Since = 0.0;
        m_Seen.clear();
        m_FaultSteps.clear();
        m_LoadLogged = false;
        m_ActorLines = 0;
        m_NotableActorLines = 0;
        m_ChangeLines = 0;
        m_ActorLinesSuppressed = 0;
        m_ChangeLinesSuppressed = 0;
        m_StaleSkips = 0;
        m_Refreshes = 0;
        m_Faults = 0;
        m_SlowestMs = 0.0;
        ClearLabels();
        {
            std::lock_guard s_Lock(m_KeyMutex);
            m_KeySeen.clear();
        }
    });
}

void NpcItemLabels::Tick(double p_GameSeconds) noexcept {
    m_LastTick.store(SteadyNow(), std::memory_order_relaxed);

    if (!m_On.load(std::memory_order_relaxed)) {
        if (!m_Labeled.empty())
            Contained(kTag, "off", [&] { ClearLabels(); });
        return;
    }

    const bool s_Ok = Contained(kTag, "tick", [&] {
        m_Since += std::max(0.0, p_GameSeconds);

        if (m_Since >= fr::kNpcLabelRefreshSeconds) {
            m_Since = 0.0;
            Refresh();
        }
        else {
            MoveLabels();
        }
    });

    if (!s_Ok)
        Contained(kTag, "clear", [&] { ClearLabels(); });
}

void NpcItemLabels::ClearLabels() {
    m_Labeled.clear();
    std::lock_guard s_Lock(m_CacheMutex);
    m_Cache.clear();
}

void NpcItemLabels::Publish() {
    std::vector<Label> s_Labels;
    s_Labels.reserve(m_Labeled.size());

    for (const Labeled& s_One : m_Labeled)
        s_Labels.push_back({s_One.text, s_One.x, s_One.y, s_One.z + fr::kNpcLabelHeadHeight, s_One.distance});

    // Far to near: the nearest is drawn last, on top.
    std::sort(s_Labels.begin(), s_Labels.end(),
              [](const Label& p_A, const Label& p_B) { return p_A.distance > p_B.distance; });

    std::lock_guard s_Lock(m_CacheMutex);
    m_Cache.swap(s_Labels);
}

void NpcItemLabels::MoveLabels() {
    if (m_Labeled.empty())
        return;

    const std::optional<WorldPosition> s_Hero = ReadPosition(ReadHeroEntity(), true).at;

    if (!s_Hero) {
        ClearLabels();
        return;
    }

    // The labeled actors were alive at the latest walk: a stale cache of theirs is refreshed (the one write).
    //
    // Why the write is safe: p_One.entity is from the latest walk (up to kNpcLabelRefreshSeconds of game time ago),
    // so the actor could have left the engine's list since. The SEH guard of ReadPosition (common/Guard.h) catches
    // only a fault: an unmapped page, not a freed block the engine has reused for another object, which a write
    // through it would corrupt. So each frame the entity must still be in ZActorManager::m_activatedActors (the list
    // the walk read, read again now) before it is read with the refresh: the write goes only through a pointer the
    // engine lists this frame, as the walk's own refreshes do. One that is not listed loses its label until the next
    // walk. OnSceneClear and the switch's off path clear m_Labeled, so no entity outlives its scene here.
    std::vector<ActorRef> s_Actors;
    size_t s_Total = 0;

    if (!Globals::ActorManager) {
        ClearLabels();
        return;
    }

    if (const uint32_t s_Code = ReadActivatedActors(Globals::ActorManager, s_Actors, &s_Total)) {
        Fault("actor list (move)", s_Code);
        ClearLabels();
        return;
    }

    std::set<ZEntityType**> s_Live;

    for (const auto& [s_Entity, s_Actor] : s_Actors) {
        if (s_Entity && s_Actor)
            s_Live.insert(s_Entity);
    }

    std::erase_if(m_Labeled, [&](Labeled& p_One) {
        if (!s_Live.contains(p_One.entity))
            return true; // no longer an activated actor: not read (until the next walk)

        const std::optional<WorldPosition> s_At = ReadPosition(p_One.entity, true).at;

        if (!s_At)
            return true; // until the next walk

        p_One.x = s_At->x;
        p_One.y = s_At->y;
        p_One.z = s_At->z;
        p_One.distance = Distance(*s_At, *s_Hero);
        return false;
    });

    Publish();
}

void NpcItemLabels::Refresh() {
    const auto s_Start = std::chrono::steady_clock::now();
    const bool s_Keys = m_Keys.load(std::memory_order_relaxed);
    const bool s_All = m_All.load(std::memory_order_relaxed);
    const double s_Range = m_Range.load(std::memory_order_relaxed);

    // Whether the mission's judge is ready (also: a Freelancer mission).
    const std::optional<fr::NpcLabelReply> s_Ready = m_Lines ? m_Lines({}, s_Keys, s_All, true) : std::nullopt;

    if (!s_Ready) {
        ClearLabels();
        return;
    }

    ++m_Refreshes;

    if (!m_LoadLogged) {
        m_LoadLogged = true;
        LogTo(
            fr::LogTopic::Loadout,
            "npc labels: on, range {:.0f} m, keys {}, every item {}; judge ready ({} pro.repo items, {} owned ids, {} "
            "carried by 47)",
            s_Range, s_Keys ? "on" : "off", s_All ? "on" : "off", s_Ready->repoItems, s_Ready->ownedIds,
            s_Ready->carried);
    }

    const std::optional<WorldPosition> s_Hero = ReadPosition(ReadHeroEntity(), true).at;

    if (!s_Hero || !Globals::ActorManager) {
        ClearLabels();
        return;
    }

    std::vector<ActorRef> s_Actors;
    size_t s_Total = 0;

    if (const uint32_t s_Code = ReadActivatedActors(Globals::ActorManager, s_Actors, &s_Total)) {
        Fault("actor list", s_Code);
        ClearLabels();
        return;
    }

    // The actors labeled at the latest walk (alive then): only their positions are read with a refresh.
    std::set<ZEntityType**> s_WereLabeled;

    for (const Labeled& s_One : m_Labeled)
        s_WereLabeled.insert(s_One.entity);

    std::vector<Labeled> s_Next;

    for (const auto& [s_Entity, s_Actor] : s_Actors) {
        if (!s_Entity || !s_Actor)
            continue;

        ActorCore s_Core {};

        if (const DWORD s_Code = SafeActorCore(s_Actor, &s_Core)) {
            Fault("actor core", s_Code);
            continue;
        }

        if (s_Core.crowd)
            continue;

        const PositionRead s_Position = ReadPosition(s_Entity, s_WereLabeled.contains(s_Entity));

        if (s_Position.faultCode)
            Fault("actor position", s_Position.faultCode);

        if (!s_Position.at) {
            if (s_Position.stale)
                ++m_StaleSkips;
            continue;
        }

        const float s_Distance = Distance(*s_Position.at, *s_Hero);

        if (s_Distance > s_Range)
            continue;

        // Within range: its live items, judged (dead actors too, for the log; they get no label).
        const ActorItems s_Items = ReadActorItems(s_Actor);

        if (s_Items.fault)
            Fault(s_Items.faultStep ? s_Items.faultStep : "actor items", s_Items.fault);

        const std::optional<fr::NpcLabelReply> s_Reply = m_Lines(s_Items.ids, s_Keys, s_All, false);

        if (!s_Reply) {
            ClearLabels();
            return;
        }

        const std::string s_Text = s_Core.alive ? fr::NpcLabelText(s_Reply->label.lines) : std::string();
        std::vector<fr::Guid> s_Ids = s_Items.ids;
        std::sort(s_Ids.begin(), s_Ids.end());
        s_Ids.erase(std::unique(s_Ids.begin(), s_Ids.end()), s_Ids.end());

        const auto [s_It, s_New] = m_Seen.try_emplace(s_Entity);
        Seen& s_Seen = s_It->second;

        if (s_New) {
            NameOut s_Name {};
            s_Seen.name = SafeActorName(s_Actor, &s_Name) ? std::string("?") : std::string(s_Name.text);
            std::string s_Class;
            uint64_t s_Id = 0;
            s_Seen.entityId = ReadEntityClassName(s_Entity, s_Class, &s_Id) ? std::string("<unknown>") : IdText(s_Id);

            const bool s_Notable = fr::NpcLabelNotable(s_Reply->label);
            uint32_t& s_Lines = s_Notable ? m_NotableActorLines : m_ActorLines;

            if (++s_Lines > (s_Notable ? kMaxNotableActorLines : kMaxActorLines)) {
                ++m_ActorLinesSuppressed;
            }
            else {
                std::string s_Live;

                for (const auto& [s_ItemId, s_Judged] : s_Reply->label.items)
                    s_Live += fmt::format("{}{} \"{}\" {}", s_Live.empty() ? "" : ", ", fr::FormatGuid(s_ItemId),
                                          s_Judged.name, fr::NpcItemVerdictName(s_Judged));

                std::string s_NotGiven;

                for (const fr::Guid& s_NotGivenId : s_Items.notGiven)
                    s_NotGiven += (s_NotGiven.empty() ? "" : ", ") + ItemText(s_NotGivenId);

                LogTo(
                    fr::LogTopic::Loadout,
                    "npc labels: actor \"{}\" {} at {:.1f} m, alive {}: design weapon {}; live [{}] (main "
                    "weapon {}, carried {}, inventory {}, attached {}, not given {} [{}]; handler {}; read {}); label "
                    "\"{}\"",
                    s_Seen.name, s_Seen.entityId, s_Distance, s_Core.alive ? 1 : 0,
                    s_Items.designWeapon ? ItemText(*s_Items.designWeapon) : std::string("none"), s_Live,
                    OptionalIdText(s_Items.mainWeapon), OptionalIdText(s_Items.carried), s_Items.inventoryCount,
                    s_Items.attachedCount, s_Items.notGivenCount, s_NotGiven, s_Items.hasHandler ? "yes" : "none",
                    s_Items.fault
                        ? fmt::format("fault 0x{:08X} ({})", s_Items.fault, s_Items.faultStep ? s_Items.faultStep : "?")
                        : std::string("ok"),
                    OneLine(s_Text));
            }
        }
        else if (s_Ids != s_Seen.ids || s_Text != s_Seen.text || s_Core.alive != s_Seen.alive) {
            if (++m_ChangeLines > kMaxChangeLines) {
                ++m_ChangeLinesSuppressed;
            }
            else {
                std::string s_Line = fmt::format("npc labels: \"{}\" {}: live items [{}] -> [{}] (alive {} -> {})",
                                                 s_Seen.name, s_Seen.entityId, IdsText(s_Seen.ids), IdsText(s_Ids),
                                                 s_Seen.alive ? 1 : 0, s_Core.alive ? 1 : 0);

                if (s_Text != s_Seen.text)
                    s_Line += fmt::format(", label \"{}\" -> \"{}\"", OneLine(s_Seen.text), OneLine(s_Text));

                LogTo(fr::LogTopic::Loadout, "{}", s_Line);
            }
        }

        s_Seen.ids = std::move(s_Ids);
        s_Seen.text = s_Text;
        s_Seen.alive = s_Core.alive;

        // The keys seen on NPCs (whatever the keys switch says): for "47 picked up key" lines.
        for (const auto& [s_ItemId, s_Judged] : s_Reply->label.items) {
            if (s_Judged.key) {
                std::lock_guard s_Lock(m_KeyMutex);
                m_KeySeen[s_ItemId].insert(s_Seen.name);
            }
        }

        if (s_Text.empty())
            continue;

        s_Seen.labeled = true;
        s_Next.push_back({s_Entity, s_Text, s_Position.at->x, s_Position.at->y, s_Position.at->z, s_Distance});
    }

    m_Labeled = std::move(s_Next);
    Publish();
    m_SlowestMs = std::max(m_SlowestMs, MsSince(s_Start));
}

void NpcItemLabels::Draw() {
    if (!m_On.load(std::memory_order_relaxed))
        return;

    const double s_SinceTick =
        std::chrono::duration<double>(
            std::chrono::steady_clock::duration(SteadyNow() - m_LastTick.load(std::memory_order_relaxed)))
            .count();

    if (s_SinceTick > fr::kNpcLabelStaleSeconds)
        return;

    std::vector<Label> s_Labels;
    {
        std::lock_guard s_Lock(m_CacheMutex);
        s_Labels = m_Cache;
    }

    if (s_Labels.empty())
        return;

    const ImGuiViewport* s_Viewport = ImGui::GetMainViewport();
    ImFont* s_Font = ImGui::GetFont();
    const float s_Size = ImGui::GetFontSize() * fr::PickupNoticeFontScale(s_Viewport->Size.x, s_Viewport->Size.y) *
                         fr::kNpcLabelTextScale;
    const float s_Pad = s_Size * 0.3f;
    const ImU32 s_Back = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, fr::kNpcLabelBgAlpha));
    ImDrawList* s_Draw = ImGui::GetBackgroundDrawList();

    for (const Label& s_Label : s_Labels) {
        SVector2 s_Screen;

        if (!SDK()->WorldToScreen(SVector3(s_Label.x, s_Label.y, s_Label.z), s_Screen))
            continue;

        if (s_Screen.x < s_Viewport->Pos.x || s_Screen.y < s_Viewport->Pos.y ||
            s_Screen.x > s_Viewport->Pos.x + s_Viewport->Size.x || s_Screen.y > s_Viewport->Pos.y + s_Viewport->Size.y)
            continue;

        const char* const s_Begin = s_Label.text.c_str();
        const char* const s_End = s_Begin + s_Label.text.size();
        const ImVec2 s_Text = s_Font->CalcTextSizeA(s_Size, FLT_MAX, 0.0f, s_Begin, s_End);
        const ImVec2 s_Min(s_Screen.x - s_Text.x * 0.5f - s_Pad, s_Screen.y - s_Text.y - 2.0f * s_Pad);
        const ImVec2 s_Max(s_Screen.x + s_Text.x * 0.5f + s_Pad, s_Screen.y);
        s_Draw->AddRectFilled(s_Min, s_Max, s_Back);

        // Each line centered in the box.
        float s_Y = s_Min.y + s_Pad;

        for (const char* s_Line = s_Begin;;) {
            const char* const s_LineEnd = std::find(s_Line, s_End, '\n');
            const float s_Width = s_Font->CalcTextSizeA(s_Size, FLT_MAX, 0.0f, s_Line, s_LineEnd).x;
            s_Draw->AddText(s_Font, s_Size, ImVec2(s_Screen.x - s_Width * 0.5f, s_Y), IM_COL32_WHITE, s_Line,
                            s_LineEnd);

            if (s_LineEnd == s_End)
                break;

            s_Y += s_Size;
            s_Line = s_LineEnd + 1;
        }
    }
}
