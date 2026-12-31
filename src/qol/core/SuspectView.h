#pragma once

// The camera's own view of the suspects (setting suspect_look_marks; src/qol/mod/SuspectView.h): the pure part. The
// game has a tagging helper per suspect, which says whether the camera has that suspect in view, and a STATUS box about
// one of them. Here: who is in view, and so earns tell checks; which suspect the box is about, whose marks are drawn; and
// that suspect held steady over time.

#include <cstddef>
#include <optional>
#include <span>

namespace fr::view {

// An actor's entity: compared only, never read through. Null: nobody, or unknown.
using Actor = const void*;

// One tagging helper at one reading.
struct Helper {
    Actor actor = nullptr;
    bool looking = false; // the camera has its actor in view
};

// Whether the camera has the suspect in view, so it earns what it is doing now. No helpers: nobody is.
bool InView(Actor p_Suspect, std::span<const Helper> p_Helpers);

// The suspect the STATUS box is about: the one looked at; with several, the one the camera was last handed (p_Camera),
// if it is among them. Null: nobody is looked at, or which one is unknown.
Actor BoxSuspect(std::span<const Helper> p_Helpers, Actor p_Camera);

// Whose marks the box asks for, held steady: the readings flicker for 0.1 to 0.2 s. Read about 10 times a second; times
// are real seconds.
class SteadyBox {
public:
    // A new reading shows once it has been the same for this long (the third one in a row).
    static constexpr double kSettleSeconds = 0.2;
    // The suspect shown is dropped once it has not been read for this long, though nothing else has settled. Longer
    // than the settling, so with a one-reading gap on the way to another suspect, the old one stays shown until the new
    // one settles.
    static constexpr double kDropSeconds = 0.3;

    // One reading (BoxSuspect). Returns Shown().
    Actor Update(double p_Now, Actor p_Read);

    // Null: nobody.
    Actor Shown() const { return m_Shown; }

private:
    Actor m_Shown = nullptr;
    Actor m_Next = nullptr;            // the last reading, while it differs from m_Shown
    double m_NextSince = 0.0;          // since when the readings have been m_Next
    std::optional<double> m_AwaySince; // since when they have not been m_Shown; none while they are
};

// An actor's place in the suspect list; none when it is not listed, or null.
std::optional<size_t> IndexOf(std::span<const Actor> p_Suspects, Actor p_Actor);

} // namespace fr::view
