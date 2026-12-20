#pragma once

// Suspect look marks (setting suspect_look_marks; src/mod/SuspectLooks.h): the pure part. In a showdown, while 47 looks
// through the camera, the game lists the leader's looks as clue rows; this puts a check or an X at the end of each row
// for the suspect in the camera's reticle. Here: which looks a suspect has (their EVERGREEN_SUSPECT_IDENTITY_*
// keywords), who the leader is, the clue list, the marks, where the marks go on screen, the projection the game thread
// uses (ImGui's WorldToScreen is render-thread only), and the line-of-sight debounce.

#include "Guid.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fr::looks {

// Up to N items kept in place, with no heap allocation, so the render thread can copy and lay out marks every frame.
// push_back past N drops the item and returns false.
template <class T, size_t N>
class FixedList {
public:
    bool push_back(const T& p_Item) {
        if (m_Count >= N)
            return false;

        m_Items[m_Count++] = p_Item;
        return true;
    }

    size_t size() const { return m_Count; }
    bool empty() const { return m_Count == 0; }
    const T& operator[](size_t p_Index) const { return m_Items[p_Index]; }
    const T* begin() const { return m_Items.data(); }
    const T* end() const { return m_Items.data() + m_Count; }

private:
    std::array<T, N> m_Items {};
    size_t m_Count = 0;
};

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
    std::vector<Look> List() const;

private:
    static constexpr uint16_t Bit(Look p_Look) { return static_cast<uint16_t>(1u << static_cast<unsigned>(p_Look)); }

    uint16_t m_Bits = 0;
};

// Whether a looks read counts: it holds exactly one hair look (a hair color or bald). Every suspect has one, so a
// read with none or several is partial or wrong, and is treated as unread.
bool CountsAsRead(const LookSet& p_Looks);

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

// The most marks shown: one per clue row.
inline constexpr size_t kMaxMarks = kClueRows;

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
// do not count as read (CountsAsRead).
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
    FixedList<ScreenPoint, kMaxMarks> centers; // top row first; only with MarkPlace::Rows
    float diameter = 0.0f;
};

// The game's rows, measured on three screenshots (1920 x 1080, 1280 x 800, 1264 x 774): row i of n centered at
// y = 0.496 h + (i - (n - 1) / 2) x 0.0515 w; the bars end at 0.841 w, so marks sit at 0.856 w, 0.021 w across.
// Fallback outside aspect (w / h) 1.60 to 1.78, where the model is unmeasured; Nothing for an unusable viewport
// (UsableViewport) or no rows. p_Rows: at most kMaxMarks.
MarkRows MarkLayout(float p_Width, float p_Height, size_t p_Rows);

// The fallback copy of the clue list: one row of n equal slots centered under the game's STATUS line. Each slot holds
// a mark and the clue's name, drawn by the caller from the slot's left edge.
struct FallbackRow {
    FixedList<float, kMaxMarks> slotCenters; // x, left to right
    float slotWidth;
    float top;    // y
    float bottom; // y: the row stays above this, clear of subtitles
    float markDiameter;
};

// None: nothing to draw (an unusable viewport, UsableViewport). p_Items: at most kMaxMarks.
std::optional<FallbackRow> FallbackLayout(float p_Width, float p_Height, size_t p_Items);

// How one mark is drawn: a filled circle with an outline, and white strokes on it (a check: one polyline of three
// points, two strokes; an X: two lines of two points). Sizes in pixels; they scale with the screen.
struct MarkShape {
    using Stroke = FixedList<ScreenPoint, 3>; // an open polyline

    ScreenPoint center;
    float radius;
    float outline; // the dark outline's width: 1.5 px at 1080 lines and below, more on taller screens
    float stroke;  // the white strokes' width
    FixedList<Stroke, 2> strokes;
};

MarkShape ShapeOfMark(bool p_Has, const ScreenPoint& p_Center, float p_Diameter, float p_ViewHeight);

// The check of Project against the SDK's WorldToScreen (ProjectionCheck): a sample more than this many pixels off
// disagrees.
inline constexpr float kAxisCheckWarnPixels = 20.0f;

// The distance between two screen points, and whether it is over kAxisCheckWarnPixels.
struct AxisCheck {
    float pixels;
    bool warn;
};

AxisCheck CompareProjections(const ScreenPoint& p_Ours, const ScreenPoint& p_Sdk);

// Of h: an agreeing sample nearer the screen center than this proves nothing, as a point near the center projects
// about right with any field of view.
inline constexpr float kAxisSampleOffCenter = 0.15f;

// Whether a point is on a p_Width x p_Height screen, edges included.
bool OnScreen(const ScreenPoint& p_Point, float p_Width, float p_Height);

// One sample of the projection check: Project's point for a head (p_Ours, on a p_Width x p_Height screen) against
// WorldToScreen's for the same point in the same frame (none: WorldToScreen said no, as for a point behind the
// camera).
enum class AxisSample : uint8_t {
    Agree,        // within kAxisCheckWarnPixels, p_Ours on screen and at least kAxisSampleOffCenter h from the center
    Disagree,     // over kAxisCheckWarnPixels apart, or WorldToScreen said no to a point Project put well on screen
    Inconclusive, // within kAxisCheckWarnPixels but off screen or nearer the center, or WorldToScreen said no to a
                  // point within kAxisCheckWarnPixels of the screen's edge
};

AxisSample JudgeProjection(const ScreenPoint& p_Ours, const std::optional<ScreenPoint>& p_Sdk, float p_Width,
                           float p_Height);

// The head to sample for the projection check, of Project's points for the heads (p_Heads, on a p_Width x p_Height
// screen): of those on screen, the nearest to the center at least kAxisSampleOffCenter h from it (likeliest to stay on
// screen until the render thread checks it), else the farthest from the center (its agreement proves nothing, but a
// disagreement still counts). None when none is on screen.
std::optional<size_t> PickAxisSample(std::span<const ScreenPoint> p_Heads, float p_Width, float p_Height);

struct Vec3 {
    float x;
    float y;
    float z;
};

// The most suspects tracked at once.
inline constexpr size_t kMaxSuspects = 12;

// A suspect's shape, from its origin O (the actor's feet; world, z up), for the reticle test:
// - the upright line, from kFeetMeters to kHeadMeters above O: a standing, seated or crouched head and body;
// - the floor star, kStarArms segments from the line's foot, each kStarMeters out horizontally at equal angles, so a
//   body lying on the floor in any direction is crossed. Two suspects standing within about 1 m of each other then
//   block each other more often: no marks, never wrong marks.
inline constexpr float kFeetMeters = 0.1f;
inline constexpr float kHeadMeters = 1.8f;
inline constexpr float kStarMeters = 1.0f;
inline constexpr size_t kStarArms = 8;
inline constexpr size_t kShapePointCount = 2 + kStarArms;

// The shape's world points: [0] the line's foot (the star's center), [1] its head end, [2 + k] the star's arm k tip,
// at k x 360 / kStarArms degrees from world +X.
std::array<Vec3, kShapePointCount> ShapePoints(const Vec3& p_Origin);

// Two of ShapePoints' indices: one straight segment of the shape.
struct ShapeSegment {
    uint8_t from;
    uint8_t to;
};

// The shape's segments: the upright line, then the star's arms. A world segment maps to a straight screen segment, so
// each is tested with its two projected ends.
inline constexpr std::array<ShapeSegment, 1 + kStarArms> ShapeSegments {{
    {0, 1}, {0, 2}, {0, 3}, {0, 4}, {0, 5}, {0, 6}, {0, 7}, {0, 8}, {0, 9},
}};

// Where the plain-view rays go, meters above O, in order: the first clear one counts. A body on the floor is seen when
// a ray reaches the air above it.
inline constexpr std::array<float, 3> kRayHeights {1.7f, 1.0f, 0.4f};

// The render thread's reticle reading is used (rays, the log) only while at most this old, in real seconds.
inline constexpr double kAimStaleSeconds = 0.5;

// Whether screen segment ab touches the game's camera reticle, a circle 0.073 w around the center of a p_Width x
// p_Height screen (measured on the 1080p and Deck screenshots): the segment's closest point to the center is within
// it. Exact for any finite coordinates, so an end far off screen still counts; false for non-finite input.
bool SegmentInReticle(const ScreenPoint& p_A, const ScreenPoint& p_B, float p_Width, float p_Height);

// Whether a suspect's shape touches the reticle: some ShapeSegments segment with both ends projected touches it.
// p_Screen[i]: where ShapePoints' point i shows on screen (WorldToScreen), none when it would not project (behind the
// camera); segments using such a point are skipped.
bool ShapeInReticle(const std::array<std::optional<ScreenPoint>, kShapePointCount>& p_Screen, float p_Width,
                    float p_Height);

// The game thread's plain-view judgment of one suspect at the last poll.
enum class Sight : uint8_t {
    Unjudged,   // not in the circle at the poll, or no origin: no ray yet
    OutOfRange, // in the circle, but over kSightRangeMeters away
    Judged,     // in the circle and in range: rayed; visible and clearNow say what was found
};

// What the reticle shows, for the log.
enum class Pick : uint8_t {
    Sole,         // one suspect picked, its marks drawn
    NoneInCircle, // no suspect's shape touches the reticle
    OutOfRange,   // only suspects past kSightRangeMeters touch it
    TwoOrMore,    // two or more that may be seen touch it
    NotSeenYet,   // one or more touch it, none seen for sure yet
    LooksUnread,  // one picked, but its looks are not read (no marks)
};

// One suspect on the render thread this frame: its shape in the reticle (ShapeInReticle), the game thread's last
// judgment, and whether it has marks.
struct SuspectInView {
    bool inCircle = false;
    Sight sight = Sight::Unjudged;
    bool visible = false;  // its SightGate shows it
    bool clearNow = false; // the last ray reached it
    bool hasMarks = false;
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

// The projection check, run every frame on the render thread with the camera read in that frame: Project's point for
// a world point against WorldToScreen's. The two read the camera at different moments (the cached transform against
// the view the frame renders), so a moving camera can put them tens of pixels apart with both right (35 px seen on
// device); a frame is sampled only when the camera is steady: the point projects within kSteadyPixels of where the
// previous frame's camera put it (any move, turn or zoom that shifts it more is motion). A steady sample that agrees
// (AxisSample::Agree) passes the check and one that disagrees fails it; Inconclusive ones change nothing. Marks are
// drawn only while it has passed, so a disagreement hides them only until the next agreeing sample, never for the
// session: a wrong forward axis or field of view never passes, as agreeing samples are off center (JudgeProjection).
class ProjectionCheck {
public:
    enum class State : uint8_t {
        Unchecked, // no conclusive steady sample yet
        Passed,
        Failed,
    };

    // A frame's camera motion under this many pixels at the sampled point counts as steady.
    static constexpr float kSteadyPixels = 2.0f;

    // What one frame did.
    struct Step {
        bool sampled = false; // the camera was steady and the point on screen: p_Sdk was asked
        bool changed = false; // the state changed (log it)
        ScreenPoint ours {};  // with sampled: Project's point
        std::optional<ScreenPoint> sdk; // with sampled: p_Sdk's
    };

    // One frame: the camera read in it and the point to check on a p_Width x p_Height screen. p_Sdk (called only for
    // a steady sample, so WorldToScreen costs nothing while the camera moves) returns WorldToScreen's point for
    // p_Point, or none when it refuses it.
    template <class Sdk>
    Step Offer(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width, float p_Height, const Vec3& p_Point,
               Sdk&& p_Sdk);

    State Current() const { return m_State; }

    // Forget the previous frame's camera (no point to check this frame, or the camera is down), so the next frame is
    // not compared with an old one. The state stays.
    void Unsteady() { m_Last.reset(); }

private:
    struct Reading {
        CameraMatrix camera;
        float fov;
    };

    // Records p_Camera; whether p_Point projects within kSteadyPixels of where the previous reading put it.
    bool Steady(const Reading& p_Now, float p_Width, float p_Height, const Vec3& p_Point);
    bool Judge(AxisSample p_Sample); // true when the state changed

    State m_State = State::Unchecked;
    std::optional<Reading> m_Last;
};

// A suspect's capsule: a vertical segment above its origin (the actor's feet), every point of it a ball of
// kCapsuleRadiusMeters. The segment runs from kCapsuleLowMeters to kCapsuleHighMeters:
// - 1.8 m is about a tall standing adult's head center (eyes about 1.65-1.75 m), and the 0.15 m radius (a head's
//   half-width with some slack) reaches 1.95 m, over any hair or hat.
// - A seated head (1.2-1.3 m), a crouched one (about 1 m) and the 1.0-1.8 m span asked for are inside it.
// - It goes on down to 0.1 m for a body on the floor (knocked-out and dead suspects keep their marks): a body lies
//   0.1-0.3 m up, and seen from 47's eye height its head and torso project well below a segment that stops at 1 m.
//   Read on device, CalculateBounds gave the same local 2.9 m box for every posture, so no live posture is known to
//   cut the capsule short.
// So a reticle anywhere on a suspect, head to feet, counts; the pick stays strict as exactly one suspect's capsule
// may touch the reticle (SoleInReticle).
inline constexpr float kCapsuleRadiusMeters = 0.15f;
inline constexpr float kCapsuleLowMeters = 0.1f;
inline constexpr float kCapsuleHighMeters = 1.8f;
// Samples every 0.1 m, ends included: closer than the radius, so their balls cover the capsule (between two samples
// the cover is still 0.14 m thick).
inline constexpr size_t kCapsuleSamples = 18;

// The capsule's sample points for a suspect at p_Origin, from the bottom up.
std::array<Vec3, kCapsuleSamples> CapsulePointsOf(const Vec3& p_Origin);

// One sample's ball on screen: where its point projects, and how many pixels the ball reaches around that point (more
// the nearer it is and the narrower the view, so zooming in on a head does not shrink what counts as it).
struct ScreenBall {
    ScreenPoint point;
    float reach;
};

// Project for a point, with its ball's reach. None as Project gives none.
std::optional<ScreenBall> ProjectBall(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width, float p_Height,
                                      const Vec3& p_Point);

// Whether a ball touches the game's camera reticle, a circle 0.073 w around the screen center (measured on the 1080p
// and Deck screenshots): some of it is inside the circle, its point need not be.
bool BallInReticle(const ScreenBall& p_Ball, float p_Width, float p_Height);

// Where to aim the plain-view rays at a capsule that touches the reticle: the sample in the circle whose point is
// nearest the screen center (where the player aims), then the highest sample in the circle when it is another (a
// head over a table that hides the torso). Empty: no sample's ball touches the reticle (one behind the camera touches
// nothing).
FixedList<Vec3, 2> CapsuleInReticle(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width, float p_Height,
                                    const Vec3& p_Origin);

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

// A suspect while 47 looks through the camera: whether its shape touches the reticle, and whether it counts as seen.
struct ScreenSuspect {
    size_t index;           // the caller's
    bool inReticle;         // its shape touches the reticle (ShapeInReticle)
    bool visible;           // seen for sure: its SightGate shows it
    bool clearNow = false;  // the ray reached it at this reading, though the gate may not show it yet
};

// The one visible suspect whose capsule touches the reticle. None when no such suspect's does, and none when
// any other suspect whose capsule touches it may be seen too (visible, or clearNow: one just panned to, its gate not
// settled yet): which one the player means is then a guess, and a wrong guess marks the wrong suspect, so no marks
// beat a guess.
std::optional<size_t> SoleInReticle(std::span<const ScreenSuspect> p_Suspects);

// The suspects SoleInReticle chooses from, indexed by position in p_Suspects: those in the circle, except out of range
// ones. An Unjudged one may be seen (not visible, clearNow), so it is never picked but blocks any other; a Judged one
// keeps its own visible and clearNow. At most kMaxSuspects are read.
FixedList<ScreenSuspect, kMaxSuspects> Candidates(std::span<const SuspectInView> p_Suspects);

struct PickResult {
    Pick pick;
    std::optional<size_t> index; // the picked suspect, with Sole and LooksUnread
};

// SoleInReticle over Candidates. Picked: Sole with marks, LooksUnread without. Else TwoOrMore when two or more
// candidates may be seen (visible or clearNow), OutOfRange when a suspect in the circle was out of range, NotSeenYet
// when some candidate is there, NoneInCircle otherwise.
PickResult PickOf(std::span<const SuspectInView> p_Suspects);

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

private:
    double m_Period;
    double m_Next = 0.0;
};

// What the suspect set looks like at a poll, for ScanDue.
struct SuspectSetState {
    bool gone;        // a cached suspect is no longer listed (or no longer a suspect)
    bool empty;       // none cached
    bool looksUnread; // a cached suspect's looks are not read yet
    bool leaderFound; // the last poll found the leader
};

inline constexpr double kEmptyScanSeconds = 1.0;      // between outfit scans while none is found
inline constexpr double kIncompleteScanSeconds = 3.0; // between them while a suspect may be missing

// Whether to scan the actors for suspects again (real seconds; p_LastScan the last scan's time): at once when one left;
// every kEmptyScanSeconds while none is cached; every kIncompleteScanSeconds while the set may be missing one (a
// suspect's looks unread, or no leader yet); never while the set is complete. A clock that went back scans.
bool ScanDue(double p_Now, double p_LastScan, const SuspectSetState& p_State);

// How often the keyword -> holders read is tried while it leaves looks unread: every poll at first, then once every
// kSlowSeconds. A read cut short (the node cap, an implausible map) slows down at once; one that read some suspect
// empty (read too early) after kQuickMisses such reads in a row. A complete read resets it.
class HolderRetry {
public:
    enum class Outcome : uint8_t { Complete, Missing, Capped };

    static constexpr size_t kQuickMisses = 4;
    static constexpr double kSlowSeconds = 3.0;

    bool Due(double p_Now) const;
    // A read at p_Now; true when this read made it slow down.
    bool Record(double p_Now, Outcome p_Outcome);

private:
    bool m_Slow = false;
    size_t m_Misses = 0;
    std::optional<double> m_LastAt;
};

// Which "marks shown" or "no marks" lines to write: a line only when its text differs from the last one written, at
// most one per kGapSeconds (a change that reverts within the gap is never written), and at most kMaxLines per scene,
// then one note that further changes are not logged. Times are real seconds.
class MarksLog {
public:
    enum class Write : uint8_t { Nothing, Line, CapNote };

    static constexpr double kGapSeconds = 1.0;
    static constexpr size_t kMaxLines = 40;

    // The line p_Text at p_Now: what to write. Line: write p_Text. CapNote: the cap was reached; write the note
    // instead (once).
    Write Offer(double p_Now, std::string_view p_Text);

private:
    std::string m_Last;
    std::optional<double> m_LastAt;
    size_t m_Lines = 0;
    bool m_Capped = false;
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

template <class Sdk>
ProjectionCheck::Step ProjectionCheck::Offer(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width,
                                             float p_Height, const Vec3& p_Point, Sdk&& p_Sdk) {
    Step s_Step;
    const std::optional<ScreenPoint> s_Ours = Project(p_Camera, p_FovYDeg, p_Width, p_Height, p_Point);

    if (!Steady({p_Camera, p_FovYDeg}, p_Width, p_Height, p_Point) || !s_Ours || !OnScreen(*s_Ours, p_Width, p_Height))
        return s_Step;

    s_Step.sampled = true;
    s_Step.ours = *s_Ours;
    s_Step.sdk = p_Sdk();
    s_Step.changed = Judge(JudgeProjection(s_Step.ours, s_Step.sdk, p_Width, p_Height));
    return s_Step;
}

} // namespace fr::looks
