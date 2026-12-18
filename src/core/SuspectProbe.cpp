#include "SuspectProbe.h"

#include "TextNoCase.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace fr {

namespace {

constexpr Guid kSuspectFemale {0xf3f9061f, 0xa630, 0x4904, {0xa8, 0x25, 0xf2, 0xb1, 0xbd, 0x09, 0xab, 0x4d}};
constexpr Guid kSuspectMale {0xf7b58eca, 0x996c, 0x426f, {0x81, 0xa2, 0x1a, 0x16, 0x31, 0x0b, 0x51, 0x94}};

constexpr float kFovStep = 1.0f;     // degrees: a smaller change is not reported
constexpr float kZoomedShare = 0.9f; // of the usual field of view: narrower is zoomed

template <class T>
T Load(std::span<const uint8_t> p_Bytes) {
    T s_Value {};
    std::memcpy(&s_Value, p_Bytes.data(), sizeof(s_Value));
    return s_Value;
}

} // namespace

bool IsSuspectOutfit(const Guid& p_Outfit) {
    return p_Outfit == kSuspectFemale || p_Outfit == kSuspectMale;
}

bool IsSuspectProbeEvent(std::string_view p_Name) {
    return p_Name == "Evergreen_Suspect_Looks" || p_Name == "AddSuspectGlow" || p_Name == "RemoveSuspectGlow";
}

bool IsTellProbeEvent(std::string_view p_Name) {
    for (const std::string_view s_Word :
         {"Evergreen", "Tell", "Trait", "Agenda", "Intel", "Suspect", "Meeting", "Clue"}) {
        if (ContainsNoCase(p_Name, s_Word))
            return true;
    }

    return false;
}

KeywordChange DiffKeywords(std::span<const int32_t> p_Before, std::span<const int32_t> p_After) {
    const auto s_Sorted = [](std::span<const int32_t> p_Ids) {
        std::vector<int32_t> s_Ids(p_Ids.begin(), p_Ids.end());
        std::sort(s_Ids.begin(), s_Ids.end());
        s_Ids.erase(std::unique(s_Ids.begin(), s_Ids.end()), s_Ids.end());
        return s_Ids;
    };

    const std::vector<int32_t> s_Before = s_Sorted(p_Before);
    const std::vector<int32_t> s_After = s_Sorted(p_After);
    KeywordChange s_Change;
    std::set_difference(s_After.begin(), s_After.end(), s_Before.begin(), s_Before.end(),
                        std::back_inserter(s_Change.added));
    std::set_difference(s_Before.begin(), s_Before.end(), s_After.begin(), s_After.end(),
                        std::back_inserter(s_Change.removed));
    return s_Change;
}

std::optional<size_t> NearestToCenter(std::span<const ScreenSuspect> p_Suspects, float p_CenterX, float p_CenterY) {
    std::optional<size_t> s_Best;
    float s_BestDistance = 0.0f;

    for (const ScreenSuspect& s_Suspect : p_Suspects) {
        if (!s_Suspect.visible)
            continue;

        const float s_Distance = std::hypot(s_Suspect.x - p_CenterX, s_Suspect.y - p_CenterY);

        if (!s_Best || s_Distance < s_BestDistance) {
            s_Best = s_Suspect.index;
            s_BestDistance = s_Distance;
        }
    }

    return s_Best;
}

bool FovWatch::Add(float p_Degrees) {
    m_Last = p_Degrees;
    m_Usual.Add(static_cast<int>(std::lround(p_Degrees)));

    if (m_Reported && std::abs(p_Degrees - *m_Reported) <= kFovStep)
        return false;

    m_Reported = p_Degrees;
    return true;
}

bool FovWatch::Zoomed() const {
    const std::optional<int>& s_Usual = m_Usual.Usual();
    return s_Usual && m_Last < static_cast<float>(*s_Usual) * kZoomedShare;
}

void TimeStats::Add(double p_Us) {
    m_Min = m_Count ? std::min(m_Min, p_Us) : p_Us;
    m_Max = m_Count ? std::max(m_Max, p_Us) : p_Us;
    m_Total += p_Us;
    ++m_Count;
}

std::string TimeStats::Text() const {
    if (!m_Count)
        return "none";

    char s_Text[128];
    std::snprintf(s_Text, sizeof(s_Text), "min %.1f, avg %.1f, max %.1f us over %zu", m_Min,
                  m_Total / static_cast<double>(m_Count), m_Max, m_Count);
    return s_Text;
}

std::string RawValueText(std::string_view p_Type, std::span<const uint8_t> p_Bytes) {
    if (p_Bytes.empty())
        return "<not read>";

    if (p_Type == "bool" && p_Bytes.size() == 1)
        return p_Bytes[0] ? "true" : "false";

    if (p_Type == "int32" && p_Bytes.size() == 4)
        return std::to_string(Load<int32_t>(p_Bytes));

    if (p_Type == "uint32" && p_Bytes.size() == 4)
        return std::to_string(Load<uint32_t>(p_Bytes));

    if (p_Type == "float32" && p_Bytes.size() == 4) {
        char s_Text[48];
        std::snprintf(s_Text, sizeof(s_Text), "%.6g", static_cast<double>(Load<float>(p_Bytes)));
        return s_Text;
    }

    if ((p_Type == "ZRepositoryID" || p_Type == "ZGuid") && p_Bytes.size() == sizeof(Guid))
        return FormatGuid(Load<Guid>(p_Bytes));

    std::string s_Hex = "bytes";

    for (const uint8_t s_Byte : p_Bytes) {
        char s_Text[8];
        std::snprintf(s_Text, sizeof(s_Text), " %02x", static_cast<unsigned>(s_Byte));
        s_Hex += s_Text;
    }

    if (p_Bytes.size() == 4)
        s_Hex += " (int32 " + std::to_string(Load<int32_t>(p_Bytes)) + ")";

    return s_Hex;
}

} // namespace fr
