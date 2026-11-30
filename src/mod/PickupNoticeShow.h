#pragma once

// The pickup notice's display (pickup_notice; the judge is fr::PickupNoticeJudge, run by RandomLoadout on the event
// thread, which posts each qualifying pickup here).
//
// The game thread's Tick offers each posted pickup to fr::PickupNoticeGate (each item's first pickup in a mission,
// and the same item again only once five minutes of play, timed by Tick's game seconds, have passed since its own
// last notice; other items are not held back). A pickup it lets through replaces any notice on screen (no queue) and
// is drawn as an ImGui overlay for fr::kPickupNoticeSeconds: a snug black box at the screen's left edge, vertically
// centered, with a white bar down its left side, a small letter-spaced heading ("UNOWNED WEAPON" or "UNOWNED TOOL")
// and the item's name in larger text below (the layout constants are in PickupNotice.h).
// Each decision is logged ("pickup notice:", log_loadout).

#include "Guid.h"
#include "PickupNotice.h"

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

class PickupNoticeShow {
public:
    // At config load.
    void Configure(bool p_On) { m_On.store(p_On, std::memory_order_relaxed); }
    bool On() const { return m_On.load(std::memory_order_relaxed); }

    // Any thread: a qualifying pickup of p_Id (p_Lines: fr::PickupJudgment::notice); p_What names it for the log.
    void Post(const fr::Guid& p_Id, fr::PickupNoticeLines p_Lines, std::string p_What);

    // Game thread: a scene clear starts a new mission (every item's cooldown is forgotten) and hides the notice.
    void OnSceneClear() noexcept;

    // Game thread, every frame: runs the play clock and decides the posted pickups.
    void Tick(double p_Seconds) noexcept;

    // Render thread: the notice.
    void Draw();

private:
    struct Pending {
        fr::Guid id;
        fr::PickupNoticeLines lines;
        std::string what;
    };

    void SetBanner(fr::PickupNoticeLines p_Lines);

    std::atomic<bool> m_On {false};

    // Posted pickups (m_QueueMutex).
    std::mutex m_QueueMutex;
    std::deque<Pending> m_Queue;

    // Game thread.
    fr::PickupNoticeGate m_Gate;

    // The lines to show (m_BannerMutex; empty: none), and the render thread's copy.
    std::mutex m_BannerMutex;
    fr::PickupNoticeLines m_BannerLines;
    uint32_t m_BannerSerial = 0;
    uint32_t m_BannerSeen = 0;           // render thread
    fr::PickupNoticeLines m_BannerShown; // render thread
    double m_BannerUntil = 0.0;          // render thread: ImGui time
};
