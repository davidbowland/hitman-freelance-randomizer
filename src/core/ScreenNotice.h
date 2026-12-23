#pragma once

// A timed on-screen notice's clock: the updater's card, the migration card, the backup notice and the pickup notice
// (header-only).

#include <atomic>
#include <cstdint>

namespace fr {

// A notice drawn for a while after each Post. Post from any thread; Visible from the render thread only.
class ScreenNotice {
public:
    explicit ScreenNotice(double p_Seconds) : m_Seconds(p_Seconds) {}

    // Any thread: show it (again) from the next Visible.
    void Post() { m_Serial.fetch_add(1, std::memory_order_release); }

    // Render thread: a new Post starts the clock at p_NowSeconds (ImGui::GetTime()). A clock that went back (a new
    // ImGui context) ends the notice.
    bool Visible(double p_NowSeconds) {
        const uint32_t s_Serial = m_Serial.load(std::memory_order_acquire);

        if (s_Serial != m_Seen) {
            m_Seen = s_Serial;
            m_Replaced = p_NowSeconds >= m_From && p_NowSeconds < m_Until;
            m_From = p_NowSeconds;
            m_Until = p_NowSeconds + m_Seconds;
        }

        if (p_NowSeconds < m_From)
            m_Until = 0.0;

        return p_NowSeconds < m_Until;
    }

    // Render thread, after Visible: seconds since the shown post was first seen.
    double Elapsed(double p_NowSeconds) const { return p_NowSeconds - m_From; }

    // Render thread, after Visible: the shown post came while the one before it was still showing.
    bool Replaced() const { return m_Replaced; }

    // Render thread: end the one showing now, and drop a post not yet seen.
    void Hide() {
        m_Seen = m_Serial.load(std::memory_order_acquire);
        m_Until = 0.0;
    }

private:
    double m_Seconds;
    std::atomic<uint32_t> m_Serial = 0;
    uint32_t m_Seen = 0;     // render thread
    double m_From = 0.0;     // render thread: when the last Post was seen
    double m_Until = 0.0;    // render thread
    bool m_Replaced = false; // render thread
};

} // namespace fr
