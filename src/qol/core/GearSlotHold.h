#pragma once

// Gear slots: the pure part of holding the number for one safehouse visit (qol/mod/GearSlotTotal.h does the engine's
// part). The game writes its own number while the scene loads, and may again when a capacity upgrade is earned, so the
// total is read every frame and written whenever it isn't the wanted number.

#include <cstdint>
#include <optional>

namespace fr {

// Writes in one visit before giving up on a total the game keeps overwriting.
inline constexpr int kGearSlotMaxWrites = 100;

enum class GearSlotStep {
    None,
    Write,  // write the wanted number, then tell OnWritten
    GiveUp, // the game overwrote every write allowed; returned once
};

class GearSlotHold {
public:
    // The total as read this frame, and the number it should be.
    GearSlotStep OnRead(int32_t total, int32_t wanted);

    // The write OnRead asked for. took: it didn't fault and reads back. A write that didn't take is the visit's last.
    void OnWritten(int32_t wanted, bool took);

    // No more writes this visit.
    void Stop() { m_Stopped = true; }

    bool Stopped() const { return m_Stopped; }
    int Writes() const { return m_Writes; }
    // The game's own number: the last total read that the mod didn't write.
    std::optional<int32_t> GameNumber() const { return m_Game; }

private:
    std::optional<int32_t> m_Written; // the last write that took
    std::optional<int32_t> m_Game;
    int m_Writes = 0;
    bool m_Stopped = false;
};

} // namespace fr
