#pragma once

// Suspect look marks (setting suspect_look_marks; src/qol/mod/SuspectLooks.h): the pure part. In a showdown, while 47
// looks through the camera, the game lists the leader's looks as clue rows; this puts a check or an X beside each row's
// icon for one suspect (SuspectView.h says which). Here: which looks a suspect has (their EVERGREEN_SUSPECT_IDENTITY_*
// keywords), who the leader is, the clue list, the marks, where the marks and the tell checks (SuspectTells.h) go
// on screen, and when the game thread reads again and logs.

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
    bool operator==(const LookSet&) const = default;

private:
    static constexpr uint16_t Bit(Look p_Look) { return static_cast<uint16_t>(1u << static_cast<unsigned>(p_Look)); }

    uint16_t m_Bits = 0;
};

// Whether a looks read counts: it holds exactly one hair look (a hair color or bald). Every suspect has one, so a
// read with none or several is partial or wrong, and is treated as unread.
bool CountsAsRead(const LookSet& p_Looks);

// One suspect's looks reads, one after another: the looks are kept only once two reads in a row count
// (CountsAsRead) and agree, so a read taken while the game is still adding looks is not kept.
class LooksAgreement {
public:
    // A read: the looks to keep, when it counts and equals the read before it; else none. A read that counts and
    // differs becomes the one the next read is compared to; one that does not count leaves none to compare to.
    std::optional<LookSet> Offer(const LookSet& p_Read);

private:
    std::optional<LookSet> m_Pending;
};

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

// Whether a viewport can be drawn on: width and height finite and above zero. MarkLayout, TellLayout and
// FallbackLayout give nothing to draw for any other.
bool UsableViewport(float p_Width, float p_Height);

// What MarkLayout or TellLayout found.
enum class MarkPlace : uint8_t {
    Rows,     // marks beside the rows' icons, at MarkRows::centers
    Fallback, // a screen shape the rows were not measured on: draw FallbackLayout's row instead
    Nothing,  // nothing to draw: an unusable viewport, no rows, or (TellLayout) an unmeasured screen shape
};

// Where the marks go beside the icons of the game's rows, in pixels.
struct MarkRows {
    MarkPlace place = MarkPlace::Nothing;
    FixedList<ScreenPoint, kMaxMarks> centers; // top row first; only with MarkPlace::Rows
    float diameter = 0.0f;
};

// The game's rows, measured on three screenshots (1920 x 1080, 1280 x 800, 1264 x 774): row i of n centered at
// y = 0.496 h + (i - (n - 1) / 2) x 0.0515 w. The marks, 0.021 w across, sit left of the icons (from 0.684 w), toward
// the reticle, at 0.670 w: clear of them and of the corner brackets of the frame around the reticle (to 0.660 w).
// Fallback outside aspect (w / h) 1.60 to 1.78, where the model is unmeasured; Nothing for an unusable viewport
// (UsableViewport) or no rows. p_Rows: at most kMaxMarks.
MarkRows MarkLayout(float p_Width, float p_Height, size_t p_Rows);

// Where the tell checks (SuspectTells.h) go beside the game's agenda and tell rows, measured on the same screenshots:
// row i of 3 centered at y = 0.519 h + (i - 1) x 0.0518 w. They sit right of the icons (to 0.316 w), toward the
// reticle, at x = 0.331 w: clear of them and of the brackets (from 0.341 w); as wide as MarkLayout's marks. Nothing
// outside MarkLayout's aspect range: the fallback row has no room for them.
MarkRows TellLayout(float p_Width, float p_Height);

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

// The most suspects tracked at once.
inline constexpr size_t kMaxSuspects = 12;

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
// kSlowSeconds. A read cut short (the node cap, an implausible map, a fault) slows down at once; one that read some
// suspect empty (read too early) after kQuickMisses such reads in a row. A complete read resets it.
class HolderRetry {
public:
    enum class Outcome : uint8_t { Complete, Missing, CutShort };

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
    static constexpr size_t kMaxLines = 120;

    // The line p_Text at p_Now: what to write. Line: write p_Text. CapNote: the cap was reached; write the note
    // instead (once).
    Write Offer(double p_Now, std::string_view p_Text);

private:
    std::string m_Last;
    std::optional<double> m_LastAt;
    size_t m_Lines = 0;
    bool m_Capped = false;
};

} // namespace fr::looks
