#include "SuspectLooks.h"

#include "TextNoCase.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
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

// A mark's look: a dark outline 1.5 px wide at 1080 lines (never thinner), white strokes a third of the radius wide.
constexpr float kOutlineAt1080 = 1.5f;
constexpr float kStrokeOfRadius = 0.32f;

// A tiny allowance so periods built from sums of poll times do not miss by rounding.
constexpr double kTimeSlack = 1e-6;

// Whether a usable viewport has a screen shape the game's rows were measured on.
bool MeasuredAspect(float p_Width, float p_Height) {
    const float s_Aspect = p_Width / p_Height;
    return s_Aspect >= kMinAspect && s_Aspect <= kMaxAspect;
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

} // namespace fr::looks
