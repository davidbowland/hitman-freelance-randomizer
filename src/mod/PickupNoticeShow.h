#pragma once

// The pickup notice's display (pickup_notice; the judge is fr::PickupNoticeJudge, run by ItemOwnership on the event
// thread, which posts each qualifying pickup here).
//
// The game thread's OnFrame offers each posted pickup to fr::PickupNoticeGate (each item's first pickup in a mission,
// and the same item again only once five minutes of play, timed by OnFrame's game seconds, have passed since its own
// last notice; other items are not held back). A pickup it lets through replaces any notice on screen (no queue) and
// is drawn for fr::kPickupNoticeSeconds, fading in and out, above the game's outline of the held item (bottom right;
// fr::PickupNoticeBox): the heading ("UNOWNED WEAPON" or "UNOWNED TOOL") in near-black on a white tag, and below it the
// item's name in larger white text on a dark panel, on two lines at most, both right-aligned. It goes straight onto the
// background, as the NPC labels do: under the mod's window, with nothing to click.
// Each decision is logged ("pickup notice:", log_loadout).

#include "Feature.h"
#include "Guid.h"
#include "PickupNotice.h"
#include "ScreenNotice.h"

#include <atomic>
#include <deque>
#include <mutex>
#include <string>

class PickupNoticeShow final : public Feature {
public:
    // At config load.
    void Configure(bool p_On) { m_On.store(p_On, std::memory_order_relaxed); }
    bool On() const { return m_On.load(std::memory_order_relaxed); }

    // Any thread: a qualifying pickup of p_Id (p_Lines: fr::PickupJudgment::notice); p_What names it for the log.
    void Post(const fr::Guid& p_Id, fr::PickupNoticeLines p_Lines, std::string p_What);

    // Game thread: a scene clear starts a new mission (every item's cooldown is forgotten) and hides the notice.
    void OnSceneClear(const SceneClear&) noexcept override;

    // Game thread, every frame: runs the play clock and decides the posted pickups.
    void OnFrame(double p_Seconds) noexcept override;

    // Render thread: the notice.
    void Draw() override;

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

    // The lines to show (empty: none) and their time on screen. m_BannerMutex keeps the two together: the lines Draw
    // reads are those of the post it times.
    std::mutex m_BannerMutex;
    fr::PickupNoticeLines m_BannerLines;
    fr::ScreenNotice m_Banner {fr::kPickupNoticeSeconds};
};
