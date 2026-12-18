#pragma once

// Suspect look marks (setting suspect_look_marks; src/mod/SuspectLooks.h): the pure part. In a showdown, while 47 looks
// through the camera, the game lists the leader's looks as clue rows; this puts a check or an X at the end of each row
// for the suspect in the camera's reticle. Here: which looks a suspect has (their EVERGREEN_SUSPECT_IDENTITY_*
// keywords), who the leader is, the clue list, the marks, where the marks go on screen, the projection the game thread
// uses (ImGui's WorldToScreen is render-thread only), and the line-of-sight debounce.
//
// Everything sits in fr::looks, not fr: the showdown probe (src/core/SuspectProbe.h) still defines IsSuspectOutfit,
// StillListed, NearestToCenter and PollTimer in fr until it is removed, and both are linked into one binary.

#include "Guid.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace fr::looks {

// The game's 12 looks (ZEvergreenIntelWallDataProvider_ELook), in its order. Hair colors and bald come last.
enum class Look : uint8_t {
    Glasses,
    Earrings,
    Necklace,
    Watch,
    Hat,
    Tattoo,
    BlackHair,
    BrownHair,
    BlondeHair,
    GrayHair,
    RedHair,
    Bald,
};

inline constexpr size_t kLookCount = 12;

// The look a keyword names: EVERGREEN_SUSPECT_IDENTITY_<X> with X one of GLASSES, EARRINGS, NECKLACE, WATCH, HAT,
// TATTOO, HAIR_BLACK, HAIR_BROWN, HAIR_BLONDE, HAIR_GREY (the game's spelling; HAIR_GRAY too), HAIR_RED or HAIR_BALD,
// in any case. Any other keyword names none.
std::optional<Look> ParseLook(std::string_view p_Keyword);

// The keyword the game gives the showdown's leader (any case).
bool IsTargetKeyword(std::string_view p_Keyword);

// A set of looks; each look at most once, listed in the game's order.
class LookSet {
public:
    void Add(Look p_Look) { m_Bits = static_cast<uint16_t>(m_Bits | Bit(p_Look)); }
    bool Has(Look p_Look) const { return (m_Bits & Bit(p_Look)) != 0; }
    bool Empty() const { return m_Bits == 0; }
    size_t Count() const;
    std::vector<Look> List() const;

    bool operator==(const LookSet&) const = default;

private:
    static constexpr uint16_t Bit(Look p_Look) { return static_cast<uint16_t>(1u << static_cast<unsigned>(p_Look)); }

    uint16_t m_Bits = 0;
};

// The looks among an actor's keyword names; the others are skipped.
LookSet LooksFromKeywords(std::span<const std::string_view> p_Keywords);

// For the fallback list and the log: GLASSES, EARRINGS, NECKLACE, WATCH (logged only, never a clue), HAT, TATTOO,
// BLACK HAIR, BROWN HAIR, BLONDE HAIR, GRAY HAIR (the game shows GREY), RED HAIR, BALD.
std::string_view LookName(Look p_Look);

// An actor dressed in one of the two showdown suspect outfits (female, male): its m_OutfitRepositoryID.
bool IsSuspectOutfit(const Guid& p_Outfit);

// What the leader rule needs to know of one suspect.
struct SuspectFlags {
    bool holdsTarget;    // holds EVERGREEN_SUSPECT_TARGET
    bool contractTarget; // m_bContractTarget
};

// The leader, or none and why (a sentence for the log).
struct LeaderPick {
    std::optional<size_t> index; // into the caller's list
    std::string_view why;
};

// The one suspect that both holds the target keyword and is a contract target. Either alone was seen in the probe
// runs, but only both together held for exactly one suspect every time; none or several gives no leader, so no marks.
LeaderPick LeaderOf(std::span<const SuspectFlags> p_Suspects);

// The clue list, or none (empty) and why.
struct CluePick {
    std::vector<Look> clues;
    std::string_view why;
};

inline constexpr size_t kClueRows = 4;

// The camera's clue rows: the leader's looks without the watch (the camera never lists it), in the game's order, so
// hair color (bald included) comes last. Exactly kClueRows of them, else none: with more, which ones the game picked
// is unknown; fewer never happened (the camera always showed four rows).
CluePick ClueList(const LookSet& p_Leader);

// One clue row's mark: whether the suspect has the look.
struct Mark {
    Look clue;
    bool has;
};

// A mark per clue, in the clues' order. None (empty) when the clues are empty or the suspect's looks are unknown or
// empty: every suspect has a hair look, so an empty set is a failed read, not a bald answer.
std::vector<Mark> Marks(std::span<const Look> p_Clues, const std::optional<LookSet>& p_Suspect);

struct ScreenPoint {
    float x;
    float y;
};

// Whether a viewport can be drawn on: width and height finite and above zero. MarkLayout and FallbackLayout give
// nothing to draw for any other.
bool UsableViewport(float p_Width, float p_Height);

// What MarkLayout found.
enum class MarkPlace : uint8_t {
    Rows,     // marks beside the game's rows, at MarkRows::centers
    Fallback, // a screen shape the rows were not measured on: draw FallbackLayout's row instead
    Nothing,  // nothing to draw: an unusable viewport, or no rows
};

// Where the marks go beside the game's clue rows, in pixels.
struct MarkRows {
    MarkPlace place = MarkPlace::Nothing;
    std::vector<ScreenPoint> centers; // top row first; only with MarkPlace::Rows
    float diameter = 0.0f;
};

// The game's rows, measured on three screenshots (1920 x 1080, 1280 x 800, 1264 x 774): row i of n centered at
// y = 0.496 h + (i - (n - 1) / 2) x 0.0515 w; the bars end at 0.841 w, so marks sit at 0.856 w, 0.021 w across.
// Fallback outside aspect (w / h) 1.60 to 1.78, where the model is unmeasured; Nothing for an unusable viewport
// (UsableViewport) or no rows.
MarkRows MarkLayout(float p_Width, float p_Height, size_t p_Rows);

// The fallback copy of the clue list: one row of n equal slots centered under the game's STATUS line. Each slot holds
// a mark and the clue's name, drawn by the caller from the slot's left edge.
struct FallbackRow {
    std::vector<float> slotCenters; // x, left to right
    float slotWidth;
    float top;    // y
    float bottom; // y: the row stays above this, clear of subtitles
    float markDiameter;
};

// None: nothing to draw (an unusable viewport, UsableViewport).
std::optional<FallbackRow> FallbackLayout(float p_Width, float p_Height, size_t p_Items);

// How one mark is drawn: a filled circle with an outline, and white strokes on it (a check: one polyline of three
// points, two strokes; an X: two lines of two points). Sizes in pixels; they scale with the screen.
struct MarkShape {
    ScreenPoint center;
    float radius;
    float outline;                                 // the dark outline's width: 1.5 px at 1080 lines
    float stroke;                                  // the white strokes' width
    std::vector<std::vector<ScreenPoint>> strokes; // each an open polyline
};

MarkShape ShapeOfMark(bool p_Has, const ScreenPoint& p_Center, float p_Diameter, float p_ViewHeight);

// The first in-game check of Project against the SDK's WorldToScreen: a difference above this many pixels is logged
// as a warning (the camera's forward axis or field of view is read wrong).
inline constexpr float kAxisCheckWarnPixels = 20.0f;

// The distance between two screen points, and whether it is over kAxisCheckWarnPixels.
struct AxisCheck {
    float pixels;
    bool warn;
};

AxisCheck CompareProjections(const ScreenPoint& p_Ours, const ScreenPoint& p_Sdk);

struct Vec3 {
    float x;
    float y;
    float z;
};

// A camera's object-to-world matrix as ZHMModSDK's SMatrix holds it (Glacier/ZMath.h): four rows, the camera's local
// X, Y and Z axes and its position, in world space. A local point (x, y, z) is at x X + y Y + z Z + T in the world
// (SMatrix::WVectorTransform; DirectXMath row vectors).
struct CameraMatrix {
    Vec3 xAxis;
    Vec3 yAxis;
    Vec3 zAxis;
    Vec3 trans;
};

// Where a world point shows on screen, or none when it is behind the camera (or the inputs are degenerate). The point
// may be off screen. p_FovYDeg: the full vertical field of view (ZCameraEntity::GetFovYDeg).
std::optional<ScreenPoint> Project(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width, float p_Height,
                                   const Vec3& p_World);

// Inside the game's camera reticle: within 0.073 w of the screen center (measured on the 1080p and Deck screenshots).
bool InReticle(const ScreenPoint& p_Point, float p_Width, float p_Height);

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

// A suspect on screen while 47 looks through the camera: where its head is, and whether it counts as seen.
struct ScreenSuspect {
    size_t index; // the caller's
    float x;
    float y;
    bool visible;
};

// The visible suspect nearest to (p_CenterX, p_CenterY), the first one on a tie; none when none is visible.
std::optional<size_t> NearestToCenter(std::span<const ScreenSuspect> p_Suspects, float p_CenterX, float p_CenterY);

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

// Farther than this a suspect gets no marks, whatever the ray says: the blue icon has no readable range, and the
// camera's zoom makes heads past it too small to tell looks apart anyway.
inline constexpr float kSightRangeMeters = 80.0f;

// One suspect's line of sight, debounced so a ray that flickers past a railing or a passer-by does not flash the
// marks: shown once the sight has been clear for kSettleSeconds in a row, hidden once it has been blocked that
// long. Times are real seconds, not game time: photo mode pauses the game while 47 looks through the camera.
class SightGate {
public:
    static constexpr double kSettleSeconds = 0.5;
    // Updates further apart than this (the camera lowered, the suspect off screen and skipped) start over hidden:
    // an old clear run says nothing about now.
    static constexpr double kStaleSeconds = 1.0;

    // One reading: p_RayClear when the ray reached the head, p_Meters the camera's distance to it. Returns Shown().
    bool Update(double p_Now, bool p_RayClear, float p_Meters);

    bool Shown() const { return m_Shown; }
    void Reset() { *this = {}; }

private:
    bool m_Shown = false;
    bool m_Started = false;
    double m_Last = 0.0;
    // Since when the readings have disagreed with m_Shown; none while they agree.
    std::optional<double> m_FlipSince;
};

} // namespace fr::looks
