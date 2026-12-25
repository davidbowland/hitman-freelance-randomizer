#pragma once

// The rises of 47's merces in a mission, from a read each frame (randomizer/mod/CashGainLog.h does the engine's part).

#include <cstdint>
#include <optional>

namespace fr {

struct CashGain {
    int32_t before;
    int32_t after;
    bool last; // the last one reported: later rises give nothing
};

class CashGainTracker {
public:
    // Reports at most maxGains rises.
    explicit CashGainTracker(int maxGains) : m_Left(maxGains) {}

    // Takes the merces as read now, and gives the gain when they rose since the last read. The first read is the
    // baseline; a drop is not reported, and later rises count from it.
    std::optional<CashGain> Update(int32_t cash) {
        const std::optional<int32_t> s_Before = m_Cash;
        m_Cash = cash;

        if (!s_Before || cash <= *s_Before || m_Left <= 0)
            return std::nullopt;

        --m_Left;
        return CashGain {*s_Before, cash, m_Left == 0};
    }

private:
    std::optional<int32_t> m_Cash; // the last read
    int m_Left;
};

} // namespace fr
