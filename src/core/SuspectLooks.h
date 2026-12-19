#pragma once

// Suspect look marks (setting suspect_look_marks; src/mod/SuspectLooks.h): the pure part. In a showdown, while 47 looks
// through the camera, the game lists the leader's looks as clue rows; this puts a check or an X at the end of each row
// for the suspect in the camera's reticle. Here: which looks a suspect has (their EVERGREEN_SUSPECT_IDENTITY_*
// keywords), who the leader is, the clue list, the marks, where the marks go on screen, the projection the game thread
// uses (ImGui's WorldToScreen is render-thread only), and the line-of-sight debounce.

#include "Guid.h"
#include "NpcDown.h" // DownKind

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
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

// The check of Project against the SDK's WorldToScreen: a sample more than this many pixels off disagrees, and
// AxisGate::kFailsNeeded such samples with no agreeing one mean the camera's forward axis or field of view is read
// wrong, and the marks go off for the session.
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

// The projection check's verdict from its samples: passed at the first agreeing one (an off-center agreement proves
// the axis and field of view), failed after kFailsNeeded disagreeing ones, so a clear majority of the conclusive
// samples (all of them, as any agreeing one passes). Inconclusive samples change nothing. Once decided, it stays
// decided.
class AxisGate {
public:
    enum class Verdict : uint8_t { Undecided, Passed, Failed };

    static constexpr size_t kFailsNeeded = 3;

    Verdict Add(AxisSample p_Sample);
    Verdict Current() const { return m_Verdict; }

private:
    Verdict m_Verdict = Verdict::Undecided;
    size_t m_Fails = 0;
};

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

// The head is the ball kHeadReachMeters around a head point (BodyFrame::head), as the point is never exact.
inline constexpr float kHeadReachMeters = 0.15f;

// With no usable bounds: the head point is kHeadHeightMeters above the actor's origin (its feet), about where a
// standing adult's head is, and the body span (BodyFrame) runs from kBodyLowMeters to kBodyHighMeters above the
// origin, covering a seated, crouched or tall suspect's head too.
inline constexpr float kHeadHeightMeters = 1.7f;
inline constexpr float kBodyLowMeters = 0.9f;
inline constexpr float kBodyHighMeters = 1.9f;

// An axis-aligned world box around a suspect's body (ZSpatialEntity::CalculateBounds), meters.
struct Box {
    Vec3 min;
    Vec3 max;
};

// Usable bounds (PlausibleBounds): finite, min <= max, kBoundsMinHeight to kBoundsMaxHeight tall, under
// kBoundsMaxWidth across on each horizontal axis, and the actor's origin inside the box grown by kBoundsOriginSlack.
inline constexpr float kBoundsMinHeight = 0.2f;
inline constexpr float kBoundsMaxHeight = 2.4f;
inline constexpr float kBoundsMaxWidth = 3.0f;
inline constexpr float kBoundsOriginSlack = 0.5f;

// From usable bounds: the head point is kHeadBelowTop below the box's top. A box at least kLowBodyHeight tall is
// upright (standing, seated, crouched): the head is over the origin. A lower one is a body lying down: which end
// the head is at is unknown, so the head point is the box's center (a reticle on the body counts). The body span
// runs from kSpanAboveBottom above the box's bottom up to its top (upright), or along the box's long horizontal axis
// at the head point's height (lying).
inline constexpr float kHeadBelowTop = 0.12f;
inline constexpr float kLowBodyHeight = 0.8f;
inline constexpr float kSpanAboveBottom = 0.3f;

bool PlausibleBounds(const Vec3& p_Origin, const Box& p_Box);

// Where the body frame came from.
enum class Posture : uint8_t {
    Upright, // usable bounds at least kLowBodyHeight tall
    Low,     // usable bounds lower than that: lying down
    Guessed, // no usable bounds: the fixed heights
};

// "upright", "low", "fallback".
std::string_view PostureName(Posture p_Posture);

// Where on a suspect to look, as offsets from its origin, so a frame found at one poll can follow the origin between
// polls: the head point, and the body span's two ends (the span is sampled by BodyPointsOf). Default: Guessed.
struct BodyFrame {
    Vec3 head {0.0f, 0.0f, kHeadHeightMeters};
    Vec3 spanFrom {0.0f, 0.0f, kBodyLowMeters};
    Vec3 spanTo {0.0f, 0.0f, kBodyHighMeters};
    Posture posture = Posture::Guessed;
};

// The frame from the bounds read for a suspect at p_Origin; Guessed when there are none or they are not usable.
BodyFrame FrameOf(const Vec3& p_Origin, const std::optional<Box>& p_Box);

// The head point in the world for a suspect at p_Origin.
Vec3 HeadOf(const Vec3& p_Origin, const BodyFrame& p_Frame = {});

// A head on screen: where its point projects, and how many pixels the head's ball reaches around that point (more
// the nearer the head and the narrower the view, so zooming in on a head does not shrink what counts as it).
struct ScreenHead {
    ScreenPoint point;
    float reach;
};

// Project for a head point, with its reach. None as Project gives none.
std::optional<ScreenHead> ProjectHead(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width, float p_Height,
                                      const Vec3& p_Head);

// Whether a head touches the game's camera reticle, a circle 0.073 w around the screen center (measured on the 1080p
// and Deck screenshots): some of its ball is inside the circle, the head's point need not be.
bool HeadInReticle(const ScreenHead& p_Head, float p_Width, float p_Height);

// Points spread evenly along a suspect's body span (BodyFrame), ends included: where its head may be when the head
// point is off (a guess, or a lying body's unknown head end). Used only to rule a pick out, never to make one.
inline constexpr size_t kBodySamples = 7;

// The span's sample points, from spanFrom to spanTo.
std::array<Vec3, kBodySamples> BodyPointsOf(const Vec3& p_Origin, const BodyFrame& p_Frame = {});

// Whether any of the span's sample balls touches the reticle (ProjectHead and HeadInReticle per point; a point
// behind the camera touches nothing).
bool BodyInReticle(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width, float p_Height,
                   const Vec3& p_Origin, const BodyFrame& p_Frame = {});

// The repository id a Kill or Pacify event takes out of the marks: a Kill's victim. None for a Pacify: a knocked-out
// suspect keeps its marks (its looks still tell it apart).
std::optional<Guid> KilledBy(DownKind p_Kind, const std::optional<Guid>& p_Victim);

// Whether a suspect still counts (gets marks, or blocks another's as a rival): alive, and not named by a Kill event
// this scene (p_Killed: KilledBy's ids; the alive bit can lag the event). A knocked-out suspect counts. A suspect
// whose repository id is unread (p_Repo empty) cannot be matched to an event, so it counts whatever the events say:
// it still blocks a pick as a rival, and the caller never picks it (ScreenSuspect::pickable).
bool NotKilled(bool p_Alive, const std::optional<Guid>& p_Repo, const std::set<Guid>& p_Killed);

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
    bool visible;               // seen for sure: its SightGate shows it
    float reach = 0.0f;         // the head's reach in pixels (ScreenHead::reach)
    bool clearNow = false;      // the ray reached it at this reading, though the gate may not show it yet
    bool bodyInReticle = false; // BodyInReticle: its head may be in the reticle though its head point's ball is not
    bool pickable = true;       // false: it only ever blocks (its repository id is unread, see NotKilled)
};

// The one visible, pickable suspect whose head touches the reticle (HeadInReticle on a p_Width x p_Height screen).
// None when no such suspect's does, and none when any other suspect whose head or body span touches it may be seen
// too (visible, or clearNow: one just panned to, its gate not settled yet): which one the player means is then a
// guess, and a wrong guess marks the wrong suspect, so no marks beat a guess. The pick is strict (the head's ball),
// the rivals generous (bodyInReticle too: a head point may be off, as a guess or a lying body's center).
std::optional<size_t> SoleInReticle(std::span<const ScreenSuspect> p_Suspects, float p_Width, float p_Height);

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

} // namespace fr::looks
