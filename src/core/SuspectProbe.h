#pragma once

// Pure parts of the showdown suspect probe (probe_suspect_looks, "Record showdown suspects' looks";
// src/mod/SuspectProbe.h): who counts as a suspect, how often the probe polls and repeats a line, what counts as
// looking through a zoomed camera, which events get their payload logged, how a suspect's keywords changed, which
// cached suspects are still listed, which suspect is in view, and the timing summaries.

#include "Guid.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr {

// An actor dressed in one of the two showdown suspect outfits (female, male): its m_OutfitRepositoryID.
bool IsSuspectOutfit(const Guid& p_Outfit);

// The events the probe writes down: the looks the game sends, and a suspect's glow set or removed.
bool IsSuspectProbeEvent(std::string_view p_Name);

// An event whose payload the probe writes out (every other one by name only): one with Evergreen, Tell, Trait,
// Agenda, Intel, Suspect, Meeting or Clue in its name, in any case.
bool IsTellProbeEvent(std::string_view p_Name);

// The keywords an entity gained and lost between two readings, each sorted, none repeated.
struct KeywordChange {
    std::vector<int32_t> added;
    std::vector<int32_t> removed;

    bool Empty() const { return added.empty() && removed.empty(); }
};

// Either reading may be in any order and hold repeats.
KeywordChange DiffKeywords(std::span<const int32_t> p_Before, std::span<const int32_t> p_After);

// Which cached entries are still in the live list: true at i when p_Cached[i] is in p_Live.
template <class T>
std::vector<bool> StillListed(std::span<const T> p_Cached, std::span<const T> p_Live) {
    std::vector<bool> s_Out(p_Cached.size(), false);

    for (size_t i = 0; i < p_Cached.size(); ++i) {
        for (const T& s_Live : p_Live) {
            if (s_Live == p_Cached[i]) {
                s_Out[i] = true;
                break;
            }
        }
    }

    return s_Out;
}

// A suspect on screen while 47 looks through the camera: where its head is, and whether a ray reached it.
struct ScreenSuspect {
    size_t index; // the caller's
    float x;
    float y;
    bool visible;
};

// The visible suspect nearest to (p_CenterX, p_CenterY), the first one on a tie; none when none is visible.
std::optional<size_t> NearestToCenter(std::span<const ScreenSuspect> p_Suspects, float p_CenterX, float p_CenterY);

// At most p_Max lines of one kind; the rest are counted.
class LineCap {
public:
    explicit constexpr LineCap(size_t p_Max) : m_Max(p_Max) {}

    bool Take() {
        if (m_Taken < m_Max) {
            ++m_Taken;
            return true;
        }

        ++m_Suppressed;
        return false;
    }

    size_t Suppressed() const { return m_Suppressed; }
    void Reset() { m_Taken = m_Suppressed = 0; }

private:
    size_t m_Max;
    size_t m_Taken = 0;
    size_t m_Suppressed = 0;
};

// Due once per period. After a long frame it is due once, not once per period missed.
class PollTimer {
public:
    explicit constexpr PollTimer(double p_Period) : m_Period(p_Period) {}

    bool Due(double p_Now) {
        if (p_Now < m_Next)
            return false;

        m_Next = p_Now + m_Period;
        return true;
    }

    // Next due one period after p_Now.
    void Restart(double p_Now) { m_Next = p_Now + m_Period; }

private:
    double m_Period;
    double m_Next = 0.0;
};

// Whether a value is worth a line: the first one, one that differs from the last one seen, or the same one again
// once p_Repeat seconds have passed since the last line (no p_Repeat: never again).
template <class T>
class ChangeGate {
public:
    explicit ChangeGate(std::optional<double> p_Repeat = std::nullopt) : m_Repeat(p_Repeat) {}

    bool Accept(double p_Now, const T& p_Value) {
        if (m_Last && *m_Last == p_Value && !(m_Repeat && p_Now - m_LoggedAt >= *m_Repeat))
            return false;

        m_Last = p_Value;
        m_LoggedAt = p_Now;
        return true;
    }

private:
    std::optional<double> m_Repeat;
    std::optional<T> m_Last;
    double m_LoggedAt = 0.0;
};

// A true/false signal that counts as on only once it has been seen off: a property that is always true (m_bEnabled,
// say) tells nothing.
class SignalWatch {
public:
    bool On(bool p_Value) {
        m_SeenOff = m_SeenOff || !p_Value;
        return p_Value && m_SeenOff;
    }

private:
    bool m_SeenOff = false;
};

// The value seen most often (the first to get there on a tie): the usual camera, the usual field of view.
template <class T>
class UsualValue {
public:
    void Add(const T& p_Value) {
        if (const size_t s_Count = ++m_Counts[p_Value]; s_Count > m_Most) {
            m_Most = s_Count;
            m_Usual = p_Value;
        }
    }

    const std::optional<T>& Usual() const { return m_Usual; }

private:
    std::map<T, size_t> m_Counts;
    size_t m_Most = 0;
    std::optional<T> m_Usual;
};

// The camera's vertical field of view, polled.
class FovWatch {
public:
    // A reading, in degrees: true when it is the first or more than 1 degree from the last one reported.
    bool Add(float p_Degrees);

    // The last reading is notably narrower than the usual one (whole degrees, most often seen).
    bool Zoomed() const;

    std::optional<int> Usual() const { return m_Usual.Usual(); }

private:
    std::optional<float> m_Reported;
    float m_Last = 0.0f;
    UsualValue<int> m_Usual;
};

// Durations in microseconds.
class TimeStats {
public:
    void Add(double p_Us);
    size_t Count() const { return m_Count; }
    // "min 1.2, avg 3.4, max 9.0 us over 12", or "none".
    std::string Text() const;
    void Reset() { *this = {}; }

private:
    size_t m_Count = 0;
    double m_Total = 0.0;
    double m_Min = 0.0;
    double m_Max = 0.0;
};

// A property's storage as text, by its engine type name: bool, int32, uint32, float32 and repository ids by value,
// anything else as its bytes in hex (4-byte ones, enums mostly, as an int32 too).
std::string RawValueText(std::string_view p_Type, std::span<const uint8_t> p_Bytes);

} // namespace fr
