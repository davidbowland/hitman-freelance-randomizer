// Walking through NPCs (see NpcPassGate.h). Engine reads and writes go through SafeKnockedOut below and the guarded
// helpers of ActorReads.h, EntityReads.h, EntityWalk.h, ExeScan.h, Guard.h and HeroInventory.h; no engine function is
// called at an address found here.

#include "NpcPassGate.h"

#include "ActorReads.h"
#include "EntityReads.h"
#include "EntityWalk.h" // ReadEngineBytes
#include "ExeScan.h"
#include "Guard.h"
#include "HeroInventory.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "Scene.h"
#include "SceneOf.h"
#include "SpotPoint.h"

#include <Globals.h>

#include <Glacier/ZActor.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace {

constexpr std::string_view kTag = "walk past npcs";

// ZHitman5: his movement object (a ZHM5BaseMovement), and whether he collides with NPCs.
constexpr uintptr_t kMovementOffset = 0xAA0;
constexpr uintptr_t kGateOffset = 0xC39;
constexpr std::string_view kWalkingRtti = ".?AVZHM5MovementLocomotion@@";

// The code that uses the gate, with its offset in it: cmp [rsi+0xC39], r12b in 47's collision with NPCs, and
// mov [rcx+0xC39], al where his movement object changes.
constexpr std::string_view kGateReadCode("\x44\x38\xA6\x39\x0C\x00\x00", 7);
constexpr std::string_view kGateSetCode("\x88\x81\x39\x0C\x00\x00", 6);

// Game seconds between looks at every actor for NPCs newly near 47.
constexpr double kScanEvery = 0.25;
// Meters: the NPCs read every frame. Wide enough that none can reach 47 unseen between two looks: from here to contact
// (0.75 m) in 0.25 s takes 17 m/s, far more than 47 and an NPC running at each other.
constexpr double kNearby = 5.0;
constexpr size_t kMaxGateLines = 200; // a mission

template <class T>
std::optional<T> ReadAt(uintptr_t p_Address) noexcept {
    T s_Value {};
    return ReadEngineBytes(p_Address, &s_Value, sizeof(s_Value)) ? std::nullopt : std::optional<T>(s_Value);
}

// An entity's position, a stale one refreshed first (game thread); empty when it can't be read.
std::optional<fr::SpotPoint> PointOf(ZEntityType** p_Entity) {
    const std::optional<WorldPosition> s_At = ReadPosition(p_Entity, true).at;

    if (!s_At)
        return std::nullopt;

    const fr::SpotPoint s_Point {s_At->x, s_At->y, s_At->z};
    return fr::IsReadPoint(s_Point) ? std::optional(s_Point) : std::nullopt;
}

// Worker and guard (Guard.h). One knocked out is still alive to the game.
__declspec(noinline) void KnockedOutOf(const ZActor* p_Actor, bool* p_Out) {
    // A plain read of his state; the SDK just doesn't declare it const.
    *p_Out = const_cast<ZActor*>(p_Actor)->IsPacified();
}

__declspec(noinline) DWORD SafeKnockedOut(const ZActor* p_Actor, bool* p_Out) {
    DWORD s_Code = 0;

    __try {
        KnockedOutOf(p_Actor, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

} // namespace

// Finds the code that reads the gate and the code that sets it. Without exactly one of each the gate isn't known to be
// where this feature writes.
void NpcPassGate::CheckCode() {
    if (m_CodeChecked)
        return;

    m_CodeChecked = true;
    const std::optional<fr::ImageInfo> s_Image =
        fr::ParseImage(GameMemory(), reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr)));

    if (!s_Image) {
        LogTo(fr::topics::AiDifficulty,
              "walk past npcs: off this session: the headers of the game's exe could not be read");
        return;
    }

    m_Image = *s_Image;
    const auto s_Find = [&](std::string_view p_Code) {
        return FindInCode(m_Image, p_Code, std::string(p_Code.size(), 'x'), 4);
    };
    const auto s_Text = [&](const std::vector<uint64_t>& p_Found) {
        std::string s_Out;

        for (const uint64_t s_At : p_Found)
            s_Out += fmt::format("{}{}", s_Out.empty() ? "" : ", ", fr::DescribeAddress(m_Image, s_At));

        return s_Out.empty() ? std::string("nowhere") : s_Out;
    };
    const std::vector<uint64_t> s_Reads = s_Find(kGateReadCode);
    const std::vector<uint64_t> s_Sets = s_Find(kGateSetCode);
    m_CodeOk = s_Reads.size() == 1 && s_Sets.size() == 1;

    LogTo(fr::topics::AiDifficulty,
          "walk past npcs: the game's code that reads 47's collision with NPCs is at {}, the code that sets it at {}: "
          "{}",
          s_Text(s_Reads), s_Text(s_Sets),
          m_CodeOk ? "usable" : "not found once each, so this feature is off this session");
}

void NpcPassGate::OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    if (!p_Context || p_Stage != ESceneLoadingStage::eLoading_ScenePlaying)
        return;

    Stop("scene playing again");
    // A gate that still couldn't be put back was the last scene's 47's: he is gone.
    m_Held.reset();

    if (!m_On)
        return;

    Contained(kTag, "scene playing", [&] {
        if (!fr::IsFreelancerMission(p_Context->m_SceneInitParameters.m_Type.ToStringView(), SceneOf(p_Context)))
            return;

        CheckCode();

        if (!m_CodeOk)
            return;

        m_Opened = 0;
        m_OpenSeconds = 0.0;
        m_GateLines = 0;
        m_ScanIn = 0.0;
        m_UnreadFrames = 0;
        m_Frames = 0;
        m_TotalMs = 0.0;
        m_SlowestMs = 0.0;
        m_Running = true;
    });
}

// Puts the gate back and forgets the mission.
void NpcPassGate::Stop(std::string_view p_Why) noexcept {
    if (!m_Running) {
        PutGateBack();
        return;
    }

    m_Running = false;
    // First: nothing that fails below can leave the gate open.
    const bool s_Held = m_Held.has_value();
    const PutBack s_Back = PutGateBack();
    m_Pass.Reset();
    m_Near.clear();

    Contained(kTag, "stop", [&] {
        LogTo(fr::topics::AiDifficulty,
              "walk past npcs: {}: 47 could walk through NPCs {} times, for {:.1f} s in all; {} frames, {} where 47 "
              "or the NPCs could not be read; average frame {:.3f} ms, slowest {:.2f} ms{}",
              p_Why, m_Opened, m_OpenSeconds, m_Frames, m_UnreadFrames,
              m_Frames ? m_TotalMs / static_cast<double>(m_Frames) : 0.0, m_SlowestMs,
              !s_Held                       ? ""
              : s_Back == PutBack::Done     ? "; the collision was off and is back on"
              : s_Back == PutBack::TheGames ? "; the collision was off and the game has set its own value since"
                                            : "; the collision is off and could not be put back yet");
    });
}

void NpcPassGate::OnFrame(double p_GameSeconds) noexcept {
    if (!m_Running) {
        PutGateBack(); // one that couldn't be put back when the feature stopped
        return;
    }

    if (!m_On) {
        Stop("turned off");
        return;
    }

    const bool s_Ok = Contained(kTag, "frame", [&] {
        const auto s_Start = std::chrono::steady_clock::now();
        Tick(std::max(0.0, p_GameSeconds));
        const double s_Ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count();
        ++m_Frames;
        m_TotalMs += s_Ms;
        m_SlowestMs = std::max(m_SlowestMs, s_Ms);
    });

    if (!s_Ok)
        Stop("a failure");
}

void NpcPassGate::Tick(double p_Seconds) {
    if (m_Held)
        m_OpenSeconds += p_Seconds;

    m_ScanIn -= p_Seconds;
    HeroOut s_Hero {};
    const bool s_HeroRead = !SafeHero(&s_Hero) && s_Hero.entity && s_Hero.hitman;
    const auto s_HeroAt = reinterpret_cast<uintptr_t>(s_Hero.hitman);
    const std::optional<fr::SpotPoint> s_At = s_HeroRead ? PointOf(s_Hero.entity) : std::nullopt;

    if (!s_At || !UpdateNear(*s_At)) {
        ++m_UnreadFrames;
        const bool s_MayStay = m_Pass.Wait(p_Seconds);

        if (!m_Held)
            return;

        if (s_HeroRead && !WalkingObject(s_HeroAt))
            Close("47 is not just walking");
        else if (!s_MayStay)
            Close(s_At ? "the NPCs could not be read" : "47 could not be read");

        return;
    }

    std::vector<fr::PassNpc> s_Npcs;
    s_Npcs.reserve(m_Near.size());

    for (const Near& s_Near : m_Near)
        s_Npcs.push_back({reinterpret_cast<uint64_t>(s_Near.entity), s_Near.at});

    const fr::PassAnswer s_Answer = m_Pass.Tick(p_Seconds, m_Held.has_value(), *s_At, s_Npcs);

    if (!s_Answer.open && !m_Held)
        return;

    const std::optional<uintptr_t> s_Walking = WalkingObject(s_HeroAt);

    if (!s_Walking)
        Close("47 is not just walking");
    else if (s_Answer.open)
        Open(s_HeroAt, *s_Walking, s_Answer);
    else
        Close(AnswerText(s_Answer));
}

// The NPCs up and about within kNearby of 47 into m_Near: every kScanEvery seconds from all the actors, on the other
// frames from those already in it. Only actors the engine lists this frame are used. False when the list couldn't be
// read (m_Near stays).
bool NpcPassGate::UpdateNear(const fr::SpotPoint& p_Hero) {
    std::vector<ActorRef> s_Actors;
    size_t s_Total = 0;

    if (!Globals::ActorManager || ReadActivatedActors(Globals::ActorManager, s_Actors, &s_Total))
        return false;

    const bool s_Scan = m_ScanIn <= 0.0;
    std::vector<Near> s_Now;

    for (const auto& [s_Entity, s_Actor] : s_Actors) {
        if (!s_Entity || !s_Actor)
            continue;

        const auto s_Before =
            std::find_if(m_Near.begin(), m_Near.end(), [&](const Near& p_Near) { return p_Near.entity == s_Entity; });
        const bool s_Known = s_Before != m_Near.end();

        if (!s_Known && !s_Scan)
            continue;

        ActorCore s_Core {};
        bool s_KnockedOut = false;
        const bool s_CoreRead = !SafeActorCore(s_Actor, &s_Core) && !SafeKnockedOut(s_Actor, &s_KnockedOut);

        // Crowd characters are left out: whether the gate governs 47's collision with them isn't known.
        if (s_CoreRead && (!s_Core.alive || !s_Core.enabled || s_Core.crowd || s_KnockedOut))
            continue;

        // Refreshing a stale position is a write, safe as the engine lists the actor this frame.
        std::optional<fr::SpotPoint> s_At = s_CoreRead ? PointOf(s_Entity) : std::nullopt;

        // One that can't be read stays where it last was.
        if (!s_At) {
            if (!s_Known)
                continue;

            s_At = s_Before->at;
        }

        if (fr::SpotDistance(*s_At, p_Hero) <= kNearby)
            s_Now.push_back({s_Entity, s_Actor, *s_At});
    }

    m_Near = std::move(s_Now);

    if (s_Scan)
        m_ScanIn = kScanEvery;

    return true;
}

// 47's movement object while it is the ordinary walking one; empty in any other movement or when it can't be read.
std::optional<uintptr_t> NpcPassGate::WalkingObject(uintptr_t p_Hero) const {
    const std::optional<uintptr_t> s_Movement = ReadAt<uintptr_t>(p_Hero + kMovementOffset);

    if (!s_Movement || fr::RttiTypeName(GameMemory(), m_Image, *s_Movement) != kWalkingRtti)
        return std::nullopt;

    return s_Movement;
}

// Sets the gate to 0, or back to 0 when the game has set it to 1 since.
void NpcPassGate::Open(uintptr_t p_Hero, uintptr_t p_Movement, const fr::PassAnswer& p_Answer) {
    // With another 47 or movement object the gate is the game's own again.
    if (m_Held && (m_Held->hero != p_Hero || m_Held->movement != p_Movement))
        m_Held.reset();

    // Anything but 1: unread, not the gate, or 0 already (held here, or the game's own value, which is left alone).
    if (ReadAt<uint8_t>(p_Hero + kGateOffset) != uint8_t {1})
        return;

    const bool s_First = !m_Held;
    const uint8_t s_Zero = 0;

    if (WriteEngineBytes(p_Hero + kGateOffset, &s_Zero, sizeof(s_Zero)))
        return;

    m_Held = Held {p_Hero, p_Movement};

    if (!s_First)
        return;

    ++m_Opened;
    LogGate("47 can walk through NPCs", AnswerText(p_Answer));
}

void NpcPassGate::Close(std::string_view p_Why) {
    if (!m_Held)
        return;

    switch (PutGateBack()) {
        case PutBack::Done: LogGate("NPCs block 47 again", p_Why); break;
        case PutBack::TheGames: LogGate("the game has set 47's collision with NPCs itself", p_Why); break;
        case PutBack::Later: break; // tried again next frame
    }
}

// Gives the gate its 1 back, if it is still the one set to 0 here. 47 is looked up again, never reached through the
// pointer kept.
NpcPassGate::PutBack NpcPassGate::PutGateBack() noexcept {
    if (!m_Held)
        return PutBack::Done;

    HeroOut s_Hero {};

    if (SafeHero(&s_Hero) || !s_Hero.hitman)
        return PutBack::Later;

    const auto s_HeroAt = reinterpret_cast<uintptr_t>(s_Hero.hitman);

    if (s_HeroAt == m_Held->hero) {
        const std::optional<uintptr_t> s_Movement = ReadAt<uintptr_t>(s_HeroAt + kMovementOffset);
        const std::optional<uint8_t> s_Gate = ReadAt<uint8_t>(s_HeroAt + kGateOffset);

        if (!s_Movement || !s_Gate)
            return PutBack::Later;

        if (*s_Movement == m_Held->movement && *s_Gate == 0) {
            const uint8_t s_One = 1;

            if (WriteEngineBytes(s_HeroAt + kGateOffset, &s_One, sizeof(s_One)))
                return PutBack::Later;

            m_Held.reset();
            return PutBack::Done;
        }
    }

    m_Held.reset();
    return PutBack::TheGames;
}

// The NPC that decided it, how far away, and why.
std::string NpcPassGate::AnswerText(const fr::PassAnswer& p_Answer) const {
    const char* const s_Why = fr::PassReasonText(p_Answer.reason);

    if (!std::isfinite(p_Answer.distance))
        return s_Why;

    const auto s_Near = std::find_if(m_Near.begin(), m_Near.end(), [&](const Near& p_Near) {
        return reinterpret_cast<uint64_t>(p_Near.entity) == p_Answer.npc;
    });

    return fmt::format("{} {:.2f} m away: {}", s_Near == m_Near.end() ? "an NPC" : ReadActor(s_Near->actor).name,
                       p_Answer.distance, s_Why);
}

void NpcPassGate::LogGate(std::string_view p_What, std::string_view p_Why) {
    if (m_GateLines >= kMaxGateLines)
        return;

    ++m_GateLines;
    LogTo(fr::topics::AiDifficulty, "walk past npcs: {} ({}){}", p_What, p_Why,
          m_GateLines == kMaxGateLines ? "; no more of these lines this mission" : "");
}
