#include "SuspectLooks.h"

#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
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
constexpr float kMarkX = 0.856f;        // of w: just past the bars' end at 0.841 w
constexpr float kMarkDiameter = 0.021f; // of w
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

// Nearer than this (meters, along the view) counts as behind: the projection blows up at the camera itself.
constexpr float kNearMeters = 0.01f;

// A tiny allowance so debounce periods built from sums of poll times do not miss by rounding.
constexpr double kTimeSlack = 1e-6;

// A screen point's distance from the screen's center.
float FromCenter(const ScreenPoint& p_Point, float p_Width, float p_Height) {
    return std::hypot(p_Point.x - p_Width / 2.0f, p_Point.y - p_Height / 2.0f);
}

float Dot(const Vec3& p_A, const Vec3& p_B) {
    return p_A.x * p_B.x + p_A.y * p_B.y + p_A.z * p_B.z;
}

Vec3 Cross(const Vec3& p_A, const Vec3& p_B) {
    return {p_A.y * p_B.z - p_A.z * p_B.y, p_A.z * p_B.x - p_A.x * p_B.z, p_A.x * p_B.y - p_A.y * p_B.x};
}

// A world point in the camera's local axes: solves world - T = x X + y Y + z Z (Cramer's rule) rather than assuming
// unit axes, so a uniformly scaled camera matrix projects the same (the perspective divide cancels the scale). None
// when the axes are degenerate.
std::optional<Vec3> WorldToCameraLocal(const CameraMatrix& p_Camera, const Vec3& p_World) {
    const Vec3 s_D {p_World.x - p_Camera.trans.x, p_World.y - p_Camera.trans.y, p_World.z - p_Camera.trans.z};
    const Vec3& s_X = p_Camera.xAxis;
    const Vec3& s_Y = p_Camera.yAxis;
    const Vec3& s_Z = p_Camera.zAxis;
    const float s_Det = Dot(s_X, Cross(s_Y, s_Z));

    if (!std::isfinite(s_Det) || std::abs(s_Det) < 1e-12f)
        return std::nullopt;

    return Vec3 {Dot(s_D, Cross(s_Y, s_Z)) / s_Det, Dot(s_X, Cross(s_D, s_Z)) / s_Det,
                 Dot(s_X, Cross(s_Y, s_D)) / s_Det};
}

// A point in the camera's view: right, up and forward (into the screen) distances.
struct ViewPoint {
    float right;
    float up;
    float forward;
};

// The Glacier camera convention, kept to this one function because ZHMModSDK's headers do not settle it.
// Glacier/ZMath.h gives the matrix layout (rows X, Y, Z, T; world = x X + y Y + z Z + T) and ZCameraEntity.h gives
// GetViewMatrix() as GetObjectToWorldMatrix().Inverse(), so the view space is the camera's local space, but neither
// says which local axis looks into the scene. Taken here, as in Direct3D-style right-handed view spaces and the
// common reading of Glacier cameras: local +X is screen right, +Y screen up, and the camera looks along local -Z.
// Unverified in game: the projection check (CheckAxis, run from Draw) compares Project with the SDK's WorldToScreen
// and turns the marks off if they disagree; if this is wrong, it is the only place to change.
ViewPoint CameraLocalToView(const Vec3& p_Local) {
    return {p_Local.x, p_Local.y, -p_Local.z};
}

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

    if (s_Clues.size() > kClueRows)
        return {{}, "the leader has more than 4 looks besides the watch; which ones the camera lists is unknown"};

    if (s_Clues.size() < kClueRows)
        return {{}, "the leader has fewer than 4 looks besides the watch; the camera always lists 4"};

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

    const float s_Aspect = p_Width / p_Height;

    if (s_Aspect < kMinAspect || s_Aspect > kMaxAspect)
        return {MarkPlace::Fallback, {}, 0.0f};

    MarkRows s_Rows {MarkPlace::Rows, {}, kMarkDiameter * p_Width};
    const float s_Middle = (static_cast<float>(p_Rows) - 1.0f) / 2.0f;

    for (size_t i = 0; i < p_Rows; ++i) {
        s_Rows.centers.push_back(
            {kMarkX * p_Width, kRowsCenterY * p_Height + (static_cast<float>(i) - s_Middle) * kRowPitch * p_Width});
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

AxisCheck CompareProjections(const ScreenPoint& p_Ours, const ScreenPoint& p_Sdk) {
    const float s_Pixels = std::hypot(p_Ours.x - p_Sdk.x, p_Ours.y - p_Sdk.y);
    return {s_Pixels, !(s_Pixels <= kAxisCheckWarnPixels)};
}

bool OnScreen(const ScreenPoint& p_Point, float p_Width, float p_Height) {
    return p_Point.x >= 0.0f && p_Point.y >= 0.0f && p_Point.x <= p_Width && p_Point.y <= p_Height;
}

AxisSample JudgeProjection(const ScreenPoint& p_Ours, const std::optional<ScreenPoint>& p_Sdk, float p_Width,
                           float p_Height) {
    if (p_Sdk) {
        if (CompareProjections(p_Ours, *p_Sdk).warn)
            return AxisSample::Disagree;

        return OnScreen(p_Ours, p_Width, p_Height) &&
                       FromCenter(p_Ours, p_Width, p_Height) >= kAxisSampleOffCenter * p_Height
                   ? AxisSample::Agree
                   : AxisSample::Inconclusive;
    }

    const float s_Margin = kAxisCheckWarnPixels;
    const bool s_WellOn = p_Ours.x >= s_Margin && p_Ours.y >= s_Margin && p_Ours.x <= p_Width - s_Margin &&
                          p_Ours.y <= p_Height - s_Margin;
    return s_WellOn ? AxisSample::Disagree : AxisSample::Inconclusive;
}

std::optional<size_t> PickAxisSample(std::span<const ScreenPoint> p_Heads, float p_Width, float p_Height) {
    const float s_OffCenter = kAxisSampleOffCenter * p_Height;
    std::optional<size_t> s_Near; // the nearest at least s_OffCenter out
    std::optional<size_t> s_Far;  // the farthest
    float s_NearDistance = 0.0f;
    float s_FarDistance = 0.0f;

    for (size_t i = 0; i < p_Heads.size(); ++i) {
        if (!OnScreen(p_Heads[i], p_Width, p_Height))
            continue;

        const float s_Distance = FromCenter(p_Heads[i], p_Width, p_Height);

        if (s_Distance >= s_OffCenter && (!s_Near || s_Distance < s_NearDistance)) {
            s_Near = i;
            s_NearDistance = s_Distance;
        }

        if (!s_Far || s_Distance > s_FarDistance) {
            s_Far = i;
            s_FarDistance = s_Distance;
        }
    }

    return s_Near ? s_Near : s_Far;
}

AxisGate::Verdict AxisGate::Add(AxisSample p_Sample) {
    if (m_Verdict != Verdict::Undecided)
        return m_Verdict;

    switch (p_Sample) {
        case AxisSample::Agree: m_Verdict = Verdict::Passed; break;
        case AxisSample::Disagree:
            if (++m_Fails >= kFailsNeeded)
                m_Verdict = Verdict::Failed;
            break;
        case AxisSample::Inconclusive: break;
    }

    return m_Verdict;
}

std::optional<ScreenHead> ProjectHead(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width, float p_Height,
                                      const Vec3& p_Head) {
    if (!(p_Width > 0.0f) || !(p_Height > 0.0f) || !(p_FovYDeg > 0.0f) || !(p_FovYDeg < 180.0f))
        return std::nullopt;

    const std::optional<Vec3> s_Local = WorldToCameraLocal(p_Camera, p_Head);

    if (!s_Local)
        return std::nullopt;

    const ViewPoint s_View = CameraLocalToView(*s_Local);

    if (!(s_View.forward > kNearMeters))
        return std::nullopt;

    // Pixels per meter at the point's depth: the same across and up, as the aspect cancels.
    const float s_TanHalf = std::tan(p_FovYDeg * std::numbers::pi_v<float> / 360.0f);
    const float s_PerMeter = 0.5f * p_Height / (s_View.forward * s_TanHalf);
    const ScreenPoint s_Point {0.5f * p_Width + s_View.right * s_PerMeter, 0.5f * p_Height - s_View.up * s_PerMeter};
    const float s_Reach = kHeadReachMeters * s_PerMeter;

    if (!std::isfinite(s_Point.x) || !std::isfinite(s_Point.y) || !std::isfinite(s_Reach))
        return std::nullopt;

    return ScreenHead {s_Point, s_Reach};
}

std::optional<ScreenPoint> Project(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width, float p_Height,
                                   const Vec3& p_World) {
    const std::optional<ScreenHead> s_Head = ProjectHead(p_Camera, p_FovYDeg, p_Width, p_Height, p_World);

    if (!s_Head)
        return std::nullopt;

    return s_Head->point;
}

bool PlausibleBounds(const Vec3& p_Origin, const Box& p_Box) {
    const std::array<float, 6> s_All {p_Box.min.x, p_Box.min.y, p_Box.min.z, p_Box.max.x, p_Box.max.y, p_Box.max.z};

    if (!std::all_of(s_All.begin(), s_All.end(), [](float p_V) { return std::isfinite(p_V); }))
        return false;

    const float s_Height = p_Box.max.z - p_Box.min.z;
    const float s_Width = p_Box.max.x - p_Box.min.x;
    const float s_Depth = p_Box.max.y - p_Box.min.y;

    if (!(s_Height >= kBoundsMinHeight && s_Height <= kBoundsMaxHeight))
        return false;

    if (!(s_Width >= 0.0f && s_Width < kBoundsMaxWidth && s_Depth >= 0.0f && s_Depth < kBoundsMaxWidth))
        return false;

    const auto s_Near = [](float p_At, float p_Min, float p_Max) {
        return p_At >= p_Min - kBoundsOriginSlack && p_At <= p_Max + kBoundsOriginSlack;
    };

    return s_Near(p_Origin.x, p_Box.min.x, p_Box.max.x) && s_Near(p_Origin.y, p_Box.min.y, p_Box.max.y) &&
           s_Near(p_Origin.z, p_Box.min.z, p_Box.max.z);
}

std::string_view PostureName(Posture p_Posture) {
    switch (p_Posture) {
        case Posture::Upright: return "upright";
        case Posture::Low: return "low";
        case Posture::Guessed: return "fallback";
    }

    return "?";
}

BodyFrame FrameOf(const Vec3& p_Origin, const std::optional<Box>& p_Box) {
    if (!p_Box || !PlausibleBounds(p_Origin, *p_Box))
        return {};

    const Box& s_Box = *p_Box;
    const float s_Top = s_Box.max.z - kHeadBelowTop - p_Origin.z;
    BodyFrame s_Frame;

    if (s_Box.max.z - s_Box.min.z >= kLowBodyHeight) {
        s_Frame.posture = Posture::Upright;
        s_Frame.head = {0.0f, 0.0f, s_Top};
        s_Frame.spanFrom = {0.0f, 0.0f, std::min(s_Box.min.z + kSpanAboveBottom - p_Origin.z, s_Top)};
        s_Frame.spanTo = {0.0f, 0.0f, s_Box.max.z - p_Origin.z};
        return s_Frame;
    }

    // Lying: the center, and the span end to end along the longer horizontal axis.
    const float s_X = (s_Box.min.x + s_Box.max.x) / 2.0f - p_Origin.x;
    const float s_Y = (s_Box.min.y + s_Box.max.y) / 2.0f - p_Origin.y;
    s_Frame.posture = Posture::Low;
    s_Frame.head = {s_X, s_Y, s_Top};

    if (s_Box.max.x - s_Box.min.x >= s_Box.max.y - s_Box.min.y) {
        s_Frame.spanFrom = {s_Box.min.x - p_Origin.x, s_Y, s_Top};
        s_Frame.spanTo = {s_Box.max.x - p_Origin.x, s_Y, s_Top};
    }
    else {
        s_Frame.spanFrom = {s_X, s_Box.min.y - p_Origin.y, s_Top};
        s_Frame.spanTo = {s_X, s_Box.max.y - p_Origin.y, s_Top};
    }

    return s_Frame;
}

Vec3 HeadOf(const Vec3& p_Origin, const BodyFrame& p_Frame) {
    return {p_Origin.x + p_Frame.head.x, p_Origin.y + p_Frame.head.y, p_Origin.z + p_Frame.head.z};
}

bool HeadInReticle(const ScreenHead& p_Head, float p_Width, float p_Height) {
    const float s_Reach = p_Head.reach > 0.0f ? p_Head.reach : 0.0f;
    return FromCenter(p_Head.point, p_Width, p_Height) <= kReticleRadius * p_Width + s_Reach;
}

std::array<Vec3, kBodySamples> BodyPointsOf(const Vec3& p_Origin, const BodyFrame& p_Frame) {
    std::array<Vec3, kBodySamples> s_Points {};
    const Vec3& s_A = p_Frame.spanFrom;
    const Vec3& s_B = p_Frame.spanTo;

    for (size_t i = 0; i < kBodySamples; ++i) {
        const float s_T = static_cast<float>(i) / static_cast<float>(kBodySamples - 1);
        s_Points[i] = {p_Origin.x + s_A.x + (s_B.x - s_A.x) * s_T, p_Origin.y + s_A.y + (s_B.y - s_A.y) * s_T,
                       p_Origin.z + s_A.z + (s_B.z - s_A.z) * s_T};
    }

    return s_Points;
}

bool BodyInReticle(const CameraMatrix& p_Camera, float p_FovYDeg, float p_Width, float p_Height,
                   const Vec3& p_Origin, const BodyFrame& p_Frame) {
    for (const Vec3& s_Point : BodyPointsOf(p_Origin, p_Frame)) {
        const std::optional<ScreenHead> s_Screen = ProjectHead(p_Camera, p_FovYDeg, p_Width, p_Height, s_Point);

        if (s_Screen && HeadInReticle(*s_Screen, p_Width, p_Height))
            return true;
    }

    return false;
}

std::optional<size_t> SoleInReticle(std::span<const ScreenSuspect> p_Suspects, float p_Width, float p_Height) {
    std::optional<size_t> s_Sole;
    size_t s_MaybeSeen = 0; // suspects that may be seen and may be in the reticle, s_Sole's included

    for (const ScreenSuspect& s_Suspect : p_Suspects) {
        if (!(s_Suspect.visible || s_Suspect.clearNow))
            continue;

        const bool s_HeadIn = HeadInReticle({{s_Suspect.x, s_Suspect.y}, s_Suspect.reach}, p_Width, p_Height);

        if (!s_HeadIn && !s_Suspect.bodyInReticle)
            continue;

        if (++s_MaybeSeen > 1)
            return std::nullopt;

        if (s_Suspect.visible && s_HeadIn && s_Suspect.pickable)
            s_Sole = s_Suspect.index;
    }

    return s_Sole;
}

std::optional<Guid> KilledBy(DownKind p_Kind, const std::optional<Guid>& p_Victim) {
    if (p_Kind != DownKind::Dead)
        return std::nullopt;

    return p_Victim;
}

bool NotKilled(bool p_Alive, const std::optional<Guid>& p_Repo, const std::set<Guid>& p_Killed) {
    if (!p_Alive)
        return false;

    return !p_Repo || !p_Killed.contains(*p_Repo);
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
    m_Slow = m_Slow || p_Outcome == Outcome::Capped || m_Misses >= kQuickMisses;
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
