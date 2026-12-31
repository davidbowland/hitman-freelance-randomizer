#include "SuspectLooks.h"

#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <string>
#include <utility>

namespace fr::looks {

namespace {

constexpr Guid kSuspectFemale {0xf3f9061f, 0xa630, 0x4904, {0xa8, 0x25, 0xf2, 0xb1, 0xbd, 0x09, 0xab, 0x4d}};
constexpr Guid kSuspectMale {0xf7b58eca, 0x996c, 0x426f, {0x81, 0xa2, 0x1a, 0x16, 0x31, 0x0b, 0x51, 0x94}};

constexpr std::string_view kIdentityPrefix = "EVERGREEN_SUSPECT_IDENTITY_";
constexpr std::string_view kTargetKeyword = "EVERGREEN_SUSPECT_TARGET";

struct LookWord {
    std::string_view word;
    Look look;
};

constexpr LookWord kLookWords[] {
    {"GLASSES", Look::Glasses},
    {"EARRINGS", Look::Earrings},
    {"NECKLACE", Look::Necklace},
    {"WATCH", Look::Watch},
    {"HAT", Look::Hat},
    {"TATTOO", Look::Tattoo},
    {"HAIR_BLACK", Look::BlackHair},
    {"HAIR_BROWN", Look::BrownHair},
    {"HAIR_BLONDE", Look::BlondeHair},
    {"HAIR_GREY", Look::GrayHair},
    {"HAIR_GRAY", Look::GrayHair},
    {"HAIR_RED", Look::RedHair},
    {"HAIR_BALD", Look::Bald},
};

// The game's clue rows, measured on screenshots: fractions of the viewport.
constexpr float kRowsCenterY = 0.496f;  // of h: the middle of the rows
constexpr float kRowPitch = 0.0515f;    // of w: one row to the next
constexpr float kMarkX = 0.670f;        // of w: between the frame's corner brackets and the icons
constexpr float kMarkDiameter = 0.021f; // of w
// The agenda and tell rows, left of the reticle, measured the same way.
constexpr size_t kTellRows = 3;
constexpr float kTellRowsCenterY = 0.519f; // of h: the middle row
constexpr float kTellRowPitch = 0.0518f;   // of w
constexpr float kTellMarkX = 0.331f;       // of w: between the icons and the frame's corner brackets
// The aspect range the three screenshots span (1.600, 1.633, 1.778), with a hair of room for rounding.
constexpr float kMinAspect = 1.60f - 0.001f;
constexpr float kMaxAspect = 1.78f + 0.001f;

// The fallback row, under the game's STATUS line and above the subtitles (0.90 h on the Deck).
constexpr float kFallbackTop = 0.805f;   // of h
constexpr float kFallbackBottom = 0.88f; // of h
constexpr float kFallbackMark = 0.018f;  // of w
constexpr float kFallbackSpan = 0.9f;    // of w: the most the row may take
constexpr float kFallbackSlotMax = 0.3f; // of h: so wide screens do not spread the row out

constexpr float kReticleRadius = 0.073f; // of w

// A mark's look: a dark outline 1.5 px wide at 1080 lines (never thinner), white strokes a third of the radius wide.
constexpr float kOutlineAt1080 = 1.5f;
constexpr float kStrokeOfRadius = 0.32f;

// A tiny allowance so debounce periods built from sums of poll times do not miss by rounding.
constexpr double kTimeSlack = 1e-6;

// Whether a usable viewport has a screen shape the game's rows were measured on.
bool MeasuredAspect(float p_Width, float p_Height) {
    const float s_Aspect = p_Width / p_Height;
    return s_Aspect >= kMinAspect && s_Aspect <= kMaxAspect;
}

// How many samples kShapeSegments' segment p_Segment has: the upright line comes first, then the arms.
constexpr size_t SamplesOf(size_t p_Segment) {
    return p_Segment == 0 ? kLineSamples : kArmSamples;
}

static_assert(kShapeSegments[0].from == 0 && kShapeSegments[0].to == 1, "SamplesOf takes segment 0 for the line");

} // namespace

std::optional<Look> ParseLook(std::string_view p_Keyword) {
    if (!StartsWithNoCase(p_Keyword, kIdentityPrefix))
        return std::nullopt;

    const std::string_view s_Rest = p_Keyword.substr(kIdentityPrefix.size());

    for (const LookWord& s_Word : kLookWords) {
        if (EqualsNoCase(s_Rest, s_Word.word))
            return s_Word.look;
    }

    return std::nullopt;
}

bool IsTargetKeyword(std::string_view p_Keyword) {
    return EqualsNoCase(p_Keyword, kTargetKeyword);
}

std::vector<Look> LookSet::List() const {
    std::vector<Look> s_Out;

    for (size_t i = 0; i < kLookCount; ++i) {
        if (Has(static_cast<Look>(i)))
            s_Out.push_back(static_cast<Look>(i));
    }

    return s_Out;
}

bool CountsAsRead(const LookSet& p_Looks) {
    constexpr std::array<Look, 6> kHair {Look::BlackHair, Look::BrownHair, Look::BlondeHair,
                                         Look::GrayHair,  Look::RedHair,   Look::Bald};
    return std::count_if(kHair.begin(), kHair.end(), [&](Look p_Hair) { return p_Looks.Has(p_Hair); }) == 1;
}

std::optional<LookSet> LooksAgreement::Offer(const LookSet& p_Read) {
    if (!CountsAsRead(p_Read)) {
        m_Pending.reset();
        return std::nullopt;
    }

    if (m_Pending && *m_Pending == p_Read)
        return p_Read;

    m_Pending = p_Read;
    return std::nullopt;
}

std::string_view LookName(Look p_Look) {
    switch (p_Look) {
        case Look::Glasses: return "GLASSES";
        case Look::Earrings: return "EARRINGS";
        case Look::Necklace: return "NECKLACE";
        case Look::Watch: return "WATCH";
        case Look::Hat: return "HAT";
        case Look::Tattoo: return "TATTOO";
        case Look::BlackHair: return "BLACK HAIR";
        case Look::BrownHair: return "BROWN HAIR";
        case Look::BlondeHair: return "BLONDE HAIR";
        case Look::GrayHair: return "GRAY HAIR";
        case Look::RedHair: return "RED HAIR";
        case Look::Bald: return "BALD";
    }

    return "?";
}

bool IsSuspectOutfit(const Guid& p_Outfit) {
    return p_Outfit == kSuspectFemale || p_Outfit == kSuspectMale;
}

LeaderPick LeaderOf(std::span<const SuspectFlags> p_Suspects) {
    std::optional<size_t> s_Leader;

    for (size_t i = 0; i < p_Suspects.size(); ++i) {
        if (!p_Suspects[i].holdsTarget || !p_Suspects[i].contractTarget)
            continue;

        if (s_Leader)
            return {std::nullopt, "more than one suspect holds the target keyword and is a contract target"};

        s_Leader = i;
    }

    if (!s_Leader)
        return {std::nullopt, "no suspect holds the target keyword and is a contract target"};

    return {s_Leader, "found"};
}

CluePick ClueList(const LookSet& p_Leader) {
    std::vector<Look> s_Clues;

    for (const Look s_Look : p_Leader.List()) {
        if (s_Look != Look::Watch)
            s_Clues.push_back(s_Look);
    }

    // Built once: the reasons outlive the call (CluePick::why is a view).
    static const std::string s_Rows = std::to_string(kClueRows);
    static const std::string s_More =
        "the leader has more than " + s_Rows + " looks besides the watch; which ones the camera lists is unknown";
    static const std::string s_Fewer =
        "the leader has fewer than " + s_Rows + " looks besides the watch; the camera always lists " + s_Rows;

    if (s_Clues.size() > kClueRows)
        return {{}, s_More};

    if (s_Clues.size() < kClueRows)
        return {{}, s_Fewer};

    return {std::move(s_Clues), "found"};
}

std::vector<Mark> Marks(std::span<const Look> p_Clues, const std::optional<LookSet>& p_Suspect) {
    if (p_Clues.empty() || !p_Suspect || !CountsAsRead(*p_Suspect))
        return {};

    std::vector<Mark> s_Marks;
    s_Marks.reserve(p_Clues.size());

    for (const Look s_Clue : p_Clues)
        s_Marks.push_back({s_Clue, p_Suspect->Has(s_Clue)});

    return s_Marks;
}

bool UsableViewport(float p_Width, float p_Height) {
    return std::isfinite(p_Width) && std::isfinite(p_Height) && p_Width > 0.0f && p_Height > 0.0f;
}

MarkRows MarkLayout(float p_Width, float p_Height, size_t p_Rows) {
    if (!UsableViewport(p_Width, p_Height) || p_Rows == 0)
        return {};

    if (!MeasuredAspect(p_Width, p_Height))
        return {MarkPlace::Fallback, {}, 0.0f};

    MarkRows s_Rows {MarkPlace::Rows, {}, kMarkDiameter * p_Width};
    const float s_Middle = (static_cast<float>(p_Rows) - 1.0f) / 2.0f;

    for (size_t i = 0; i < p_Rows; ++i) {
        s_Rows.centers.push_back(
            {kMarkX * p_Width, kRowsCenterY * p_Height + (static_cast<float>(i) - s_Middle) * kRowPitch * p_Width});
    }

    return s_Rows;
}

MarkRows TellLayout(float p_Width, float p_Height) {
    if (!UsableViewport(p_Width, p_Height) || !MeasuredAspect(p_Width, p_Height))
        return {};

    MarkRows s_Rows {MarkPlace::Rows, {}, kMarkDiameter * p_Width};

    for (size_t i = 0; i < kTellRows; ++i) {
        s_Rows.centers.push_back({kTellMarkX * p_Width, kTellRowsCenterY * p_Height +
                                                            (static_cast<float>(i) - 1.0f) * kTellRowPitch * p_Width});
    }

    return s_Rows;
}

std::optional<FallbackRow> FallbackLayout(float p_Width, float p_Height, size_t p_Items) {
    if (!UsableViewport(p_Width, p_Height))
        return std::nullopt;

    FallbackRow s_Row {};
    s_Row.top = kFallbackTop * p_Height;
    s_Row.bottom = kFallbackBottom * p_Height;
    s_Row.markDiameter = std::min(kFallbackMark * p_Width, s_Row.bottom - s_Row.top);

    if (p_Items == 0)
        return s_Row;

    s_Row.slotWidth = std::min(kFallbackSpan * p_Width / static_cast<float>(p_Items), kFallbackSlotMax * p_Height);
    const float s_Left = (p_Width - s_Row.slotWidth * static_cast<float>(p_Items)) / 2.0f;

    for (size_t i = 0; i < p_Items; ++i)
        s_Row.slotCenters.push_back(s_Left + (static_cast<float>(i) + 0.5f) * s_Row.slotWidth);

    return s_Row;
}

MarkShape ShapeOfMark(bool p_Has, const ScreenPoint& p_Center, float p_Diameter, float p_ViewHeight) {
    const float s_R = std::max(0.0f, p_Diameter) / 2.0f;
    const float s_Scaled = kOutlineAt1080 * p_ViewHeight / 1080.0f;
    const float s_Outline = std::isfinite(s_Scaled) ? std::max(kOutlineAt1080, s_Scaled) : kOutlineAt1080;
    MarkShape s_Shape {p_Center, s_R, s_Outline, kStrokeOfRadius * s_R, {}};
    const auto s_At = [&](float p_X, float p_Y) {
        return ScreenPoint {p_Center.x + p_X * s_R, p_Center.y + p_Y * s_R};
    };
    const auto s_Line = [&](std::initializer_list<ScreenPoint> p_Points) {
        MarkShape::Stroke s_Stroke;

        for (const ScreenPoint& s_Point : p_Points)
            s_Stroke.push_back(s_Point);

        s_Shape.strokes.push_back(s_Stroke);
    };

    if (p_Has) {
        // A check: down to the low point, then up to the right (screen y grows down).
        s_Line({s_At(-0.45f, 0.0f), s_At(-0.12f, 0.33f), s_At(0.45f, -0.30f)});
    }
    else {
        s_Line({s_At(-0.38f, -0.38f), s_At(0.38f, 0.38f)});
        s_Line({s_At(-0.38f, 0.38f), s_At(0.38f, -0.38f)});
    }

    return s_Shape;
}

std::optional<size_t> SoleInReticle(std::span<const ScreenSuspect> p_Suspects) {
    std::optional<size_t> s_Sole;
    size_t s_MaybeSeen = 0; // suspects that may be seen, s_Sole's included

    for (const ScreenSuspect& s_Suspect : p_Suspects) {
        if (!s_Suspect.visible && !s_Suspect.clearNow)
            continue;

        if (++s_MaybeSeen > 1)
            return std::nullopt;

        if (s_Suspect.visible)
            s_Sole = s_Suspect.index;
    }

    return s_Sole;
}

std::array<Vec3, kShapePointCount> ShapePoints(const Vec3& p_Origin) {
    std::array<Vec3, kShapePointCount> s_Points {};
    const float s_FootZ = p_Origin.z + kFeetMeters;
    s_Points[0] = {p_Origin.x, p_Origin.y, s_FootZ};
    s_Points[1] = {p_Origin.x, p_Origin.y, p_Origin.z + kHeadMeters};

    for (size_t k = 0; k < kStarArms; ++k) {
        const float s_Angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(k) / static_cast<float>(kStarArms);
        s_Points[2 + k] = {p_Origin.x + kStarMeters * std::cos(s_Angle), p_Origin.y + kStarMeters * std::sin(s_Angle),
                           s_FootZ};
    }

    return s_Points;
}

bool ReadingUsable(uint32_t p_ReadingGeneration, std::optional<double> p_At, uint32_t p_Generation, double p_Now) {
    return p_ReadingGeneration == p_Generation && p_At && p_Now - *p_At <= kReadingStaleSeconds;
}

// Whether screen segment ab comes within the reticle radius plus p_Widen pixels of the screen's center; false for
// non-finite input.
static bool SegmentNearReticle(const ScreenPoint& p_A, const ScreenPoint& p_B, float p_Width, float p_Height,
                               double p_Widen) {
    // In double, relative to the center, so ends far off screen keep their precision.
    const double s_Ax = static_cast<double>(p_A.x) - p_Width / 2.0;
    const double s_Ay = static_cast<double>(p_A.y) - p_Height / 2.0;
    const double s_Dx = static_cast<double>(p_B.x) - p_A.x;
    const double s_Dy = static_cast<double>(p_B.y) - p_A.y;

    if (!std::isfinite(s_Ax) || !std::isfinite(s_Ay) || !std::isfinite(s_Dx) || !std::isfinite(s_Dy) ||
        !std::isfinite(p_Widen))
        return false;

    // The closest point to the center (the origin here): A + t D, t = -(A . D) / (D . D), clamped to the segment.
    const double s_Length2 = s_Dx * s_Dx + s_Dy * s_Dy;
    const double s_T = s_Length2 > 0.0 ? std::clamp(-(s_Ax * s_Dx + s_Ay * s_Dy) / s_Length2, 0.0, 1.0) : 0.0;
    const double s_Radius = static_cast<double>(kReticleRadius) * p_Width + p_Widen;
    return std::hypot(s_Ax + s_T * s_Dx, s_Ay + s_T * s_Dy) <= s_Radius;
}

bool SegmentInReticle(const ScreenPoint& p_A, const ScreenPoint& p_B, float p_Width, float p_Height) {
    return SegmentNearReticle(p_A, p_B, p_Width, p_Height, 0.0);
}

std::array<Vec3, kShapeSampleCount> ShapeSamples(const Vec3& p_Origin) {
    const std::array<Vec3, kShapePointCount> s_Points = ShapePoints(p_Origin);
    std::array<Vec3, kShapeSampleCount> s_Samples {};
    size_t s_Next = 0;

    for (size_t s = 0; s < kShapeSegments.size(); ++s) {
        const Vec3& s_From = s_Points[kShapeSegments[s].from];
        const Vec3& s_To = s_Points[kShapeSegments[s].to];
        const size_t s_Count = SamplesOf(s);

        for (size_t k = 0; k < s_Count; ++k) {
            const float s_T = static_cast<float>(k) / static_cast<float>(s_Count - 1);
            s_Samples[s_Next++] = {s_From.x + s_T * (s_To.x - s_From.x), s_From.y + s_T * (s_To.y - s_From.y),
                                   s_From.z + s_T * (s_To.z - s_From.z)};
        }
    }

    return s_Samples;
}

bool ShapeInReticle(const std::array<std::optional<ScreenPoint>, kShapeSampleCount>& p_Screen, float p_Width,
                    float p_Height) {
    size_t s_First = 0;

    for (size_t s = 0; s < kShapeSegments.size(); ++s) {
        const size_t s_Count = SamplesOf(s);

        for (size_t k = s_First + 1; k < s_First + s_Count; ++k) {
            const std::optional<ScreenPoint>& s_A = p_Screen[k - 1];
            const std::optional<ScreenPoint>& s_B = p_Screen[k];

            if (!s_A || !s_B)
                continue;

            // The upright line is kLineHalfWidthMeters wide each side, in pixels at this stretch of it: the samples
            // are kSampleMeters apart, so |AB| / kSampleMeters pixels a meter. The star's arms have no width.
            double s_Widen = 0.0;

            if (s == 0) {
                const double s_PixelsPerMeter =
                    std::hypot(static_cast<double>(s_B->x) - s_A->x, static_cast<double>(s_B->y) - s_A->y) /
                    kSampleMeters;
                s_Widen = s_PixelsPerMeter * kLineHalfWidthMeters;
            }

            if (SegmentNearReticle(*s_A, *s_B, p_Width, p_Height, s_Widen))
                return true;
        }

        s_First += s_Count;
    }

    return false;
}

FixedList<ScreenSuspect, kMaxSuspects> Candidates(std::span<const SuspectInView> p_Suspects) {
    FixedList<ScreenSuspect, kMaxSuspects> s_Out;
    const size_t s_Count = std::min(p_Suspects.size(), kMaxSuspects);

    for (size_t i = 0; i < s_Count; ++i) {
        const SuspectInView& s_Suspect = p_Suspects[i];

        if (!s_Suspect.inCircle)
            continue;

        if (s_Suspect.sight != Sight::Judged)
            s_Out.push_back({i, false, true});
        else
            s_Out.push_back({i, s_Suspect.visible, s_Suspect.clearNow});
    }

    return s_Out;
}

PickResult PickOf(std::span<const SuspectInView> p_Suspects) {
    const FixedList<ScreenSuspect, kMaxSuspects> s_Candidates = Candidates(p_Suspects);
    const std::optional<size_t> s_Sole =
        SoleInReticle(std::span<const ScreenSuspect>(s_Candidates.begin(), s_Candidates.size()));

    PickResult s_Result;

    for (const ScreenSuspect& s_Suspect : s_Candidates) {
        s_Result.confirmed[s_Suspect.index] = s_Suspect.visible && p_Suspects[s_Suspect.index].hasMarks;
        s_Result.maybeSeen[s_Suspect.index] = s_Suspect.visible || s_Suspect.clearNow;
    }

    if (s_Sole) {
        s_Result.pick = p_Suspects[*s_Sole].hasMarks ? Pick::Sole : Pick::LooksUnread;
        s_Result.index = s_Sole;
        return s_Result;
    }

    if (std::count(s_Result.maybeSeen.begin(), s_Result.maybeSeen.end(), true) >= 2) {
        s_Result.pick = Pick::TwoOrMore;
        return s_Result;
    }

    if (s_Candidates.empty())
        return s_Result;

    const bool s_AllOutOfRange = std::all_of(s_Candidates.begin(), s_Candidates.end(), [&](const ScreenSuspect& s) {
        return p_Suspects[s.index].sight == Sight::OutOfRange;
    });

    s_Result.pick = s_AllOutOfRange ? Pick::OutOfRange : Pick::NotSeenYet;
    return s_Result;
}

bool ScanDue(double p_Now, double p_LastScan, const SuspectSetState& p_State) {
    if (p_State.gone || p_Now < p_LastScan)
        return true;

    if (p_State.empty)
        return p_Now - p_LastScan >= kEmptyScanSeconds;

    if (p_State.looksUnread || !p_State.leaderFound)
        return p_Now - p_LastScan >= kIncompleteScanSeconds;

    return false;
}

bool HolderRetry::Due(double p_Now) const {
    if (!m_Slow || !m_LastAt)
        return true;

    return p_Now < *m_LastAt || p_Now - *m_LastAt + kTimeSlack >= kSlowSeconds;
}

bool HolderRetry::Record(double p_Now, Outcome p_Outcome) {
    m_LastAt = p_Now;

    if (p_Outcome == Outcome::Complete) {
        m_Slow = false;
        m_Misses = 0;
        return false;
    }

    ++m_Misses;
    const bool s_WasSlow = m_Slow;
    m_Slow = m_Slow || p_Outcome == Outcome::CutShort || m_Misses >= kQuickMisses;
    return m_Slow && !s_WasSlow;
}

MarksLog::Write MarksLog::Offer(double p_Now, std::string_view p_Text) {
    if (m_LastAt && p_Text == m_Last)
        return Write::Nothing;

    if (m_LastAt && p_Now - *m_LastAt < kGapSeconds)
        return Write::Nothing;

    if (m_Lines >= kMaxLines) {
        if (m_Capped)
            return Write::Nothing;

        m_Capped = true;
        return Write::CapNote;
    }

    ++m_Lines;
    m_Last = p_Text;
    m_LastAt = p_Now;
    return Write::Line;
}

bool SightGate::Update(double p_Now, bool p_RayClear, float p_Meters) {
    // A clock that went back (a new session) or a long gap starts over.
    if (m_Started && (p_Now < m_Last || p_Now - m_Last > kStaleSeconds))
        Reset();

    m_Started = true;
    m_Last = p_Now;
    const bool s_Clear = p_RayClear && p_Meters >= 0.0f && p_Meters <= kSightRangeMeters;

    if (s_Clear == m_Shown) {
        m_FlipSince.reset();
        return m_Shown;
    }

    if (!m_FlipSince)
        m_FlipSince = p_Now;

    if (p_Now - *m_FlipSince + kTimeSlack >= kSettleSeconds) {
        m_Shown = s_Clear;
        m_FlipSince.reset();
    }

    return m_Shown;
}

} // namespace fr::looks
