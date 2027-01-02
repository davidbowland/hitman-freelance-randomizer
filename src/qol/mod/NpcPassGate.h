#pragma once

// Walking through NPCs (walk_past_npcs, on by default; the pure part is qol/core/NpcPass.h): once 47 has bumped into an
// NPC, he can walk through them for about 2 seconds instead of being stuck behind them.
//
// "The gate" is the byte at ZHitman5+0xC39: 1 while 47's movement collides with NPCs. At 0 he passes through all of
// them, and the game raises no bump. The game sets it only when 47's movement object changes, so a 0 written here
// stays until it is put back or that object changes. The byte before it is his collision with the world: never read or
// written.
//
// What keeps the writes safe:
// - Once a session, before the first one, the game's code that reads the gate and the code that sets it must be found
//   by their bytes, once each. Otherwise this feature does nothing and says so in the log.
// - The gate is held only while 47's movement object is the ordinary walking one, by its class name. In every other
//   movement (close combat, a frisk, dragging a body) the game's own value stands. Contact in one of those still counts
//   as a bump, so 47 can walk through that NPC right after it.
// - The gate is put back only on the same 47 with the same movement object. With another one the game has set its own
//   value since.
//
// Logged under log_ai_difficulty as "walk past npcs:" lines. Game thread, but Restore at the mod's unload.

#include "Feature.h"
#include "NpcPass.h"
#include "PeImage.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class ZActor;

class NpcPassGate final : public Feature {
public:
    // At config load. Off takes effect at the next frame, on at the next mission start.
    void Configure(bool p_On) { m_On = p_On; }

    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;
    void OnSceneClear(const SceneClear&) noexcept override { Stop("scene clear"); }
    void OnFrame(double p_GameSeconds) noexcept override;
    // At unload, and when Essentials pauses.
    void Restore(const char* p_When) noexcept override { Stop(p_When); }

private:
    // An NPC up and about near 47, where they were last read.
    struct Near {
        ZEntityType** entity = nullptr;
        const ZActor* actor = nullptr;
        fr::SpotPoint at;
    };

    // The gate this feature set to 0: whose it is, and his movement object then.
    struct Held {
        uintptr_t hero = 0;
        uintptr_t movement = 0;
    };

    enum class PutBack : uint8_t {
        Done,     // the gate is 1 again, or was never held
        TheGames, // the game has set its own value since: nothing written
        Later,    // 47 or the gate couldn't be read or written: still held
    };

    void CheckCode();
    void Stop(std::string_view p_Why) noexcept;
    void Tick(double p_Seconds);
    bool UpdateNear(const fr::SpotPoint& p_Hero);
    std::optional<uintptr_t> WalkingObject(uintptr_t p_Hero) const;
    void Open(uintptr_t p_Hero, uintptr_t p_Movement, const fr::PassAnswer& p_Answer);
    void Close(std::string_view p_Why);
    PutBack PutGateBack() noexcept;
    std::string AnswerText(const fr::PassAnswer& p_Answer) const;
    void LogGate(std::string_view p_What, std::string_view p_Why);

    bool m_On = true;

    // The game's code, looked for once a session.
    bool m_CodeChecked = false;
    bool m_CodeOk = false;
    fr::ImageInfo m_Image;

    // This mission.
    bool m_Running = false;
    fr::NpcPass m_Pass;
    std::vector<Near> m_Near;
    std::optional<Held> m_Held; // outlives the mission while the gate can't be put back yet
    size_t m_Opened = 0;
    double m_OpenSeconds = 0.0;
    size_t m_GateLines = 0;
    double m_ScanIn = 0.0;     // game seconds until the next look at every actor
    size_t m_UnreadFrames = 0; // 47 or the NPCs couldn't be read
    size_t m_Frames = 0;
    double m_TotalMs = 0.0;
    double m_SlowestMs = 0.0;
};
