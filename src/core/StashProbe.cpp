#include "StashProbe.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace fr {

namespace {

// devpkg Glacier/ZActor.h, from 0x1178 bit 0 on.
constexpr std::array<std::string_view, 48> kBitNames {
    "m_bActorActivated",
    "m_bEnabled",
    "m_bAlive",
    "m_bUnk3",
    "m_bUnk4",
    "m_bUnk5",
    "m_bIsBeingDragged",
    "m_bIsBeingDumped",
    "m_bHasAIIcon",
    "m_bUnk9",
    "m_bUnk10",
    "m_bUnk11",
    "m_bUnk12",
    "m_bUnk13",
    "m_bUnk14",
    "m_bUnk15",
    "m_bContractTarget",
    "m_bContractTargetLive",
    "m_bContractTargetHidden",
    "m_bIsNamedNPC",
    "m_bNude",
    "m_bIsActiveEnforcer",
    "m_bIsPotentialEnforcer",
    "m_bIsDynamicEnforcer",
    "m_bCrowdCharacter",
    "m_bActiveSentry",
    "m_bUnk26",
    "m_bUnk27",
    "m_bUnk28",
    "m_bUnk29",
    "m_bUnk30",
    "m_bUnk31",
    "m_bUnk32",
    "m_bUnk33",
    "m_bUnk34",
    "m_bUnk35",
    "m_bBodyHidden",
    "m_bUnk37",
    "m_bUnk38",
    "m_bUnk39",
    "m_bUnk40",
    "m_bUnk41",
    "m_bUnk42",
    "m_bUnk43",
    "m_bUnk44",
    "m_bUnk45",
    "m_bUnk46",
    "m_bHasClothOutfit",
};

static_assert(kStashProbeBitsAt + kBitNames.size() / 8 <= kStashProbeEnd);
static_assert(kActorRuntimeIdAt + 4 <= kStashProbeEnd);

std::string Hex(size_t p_Value, const char* p_Format) {
    char s_Text[24];
    std::snprintf(s_Text, sizeof(s_Text), p_Format, static_cast<unsigned>(p_Value));
    return s_Text;
}

} // namespace

std::string StashProbeHex(const StashProbeBytes& p_Bytes) {
    std::string s_Text;

    for (size_t i = 0; i < p_Bytes.size(); ++i) {
        if (i % 16 == 0)
            s_Text += (i ? " | " : "") + Hex(kStashProbeBegin + i, "%04X:");

        s_Text += " " + Hex(p_Bytes[i], "%02X");
    }

    return s_Text;
}

std::string StashProbeNamedBits(const StashProbeBytes& p_Bytes) {
    std::string s_Set;

    for (size_t i = 0; i < kBitNames.size(); ++i) {
        const uint8_t s_Byte = p_Bytes[kStashProbeBitsAt - kStashProbeBegin + i / 8];

        if (s_Byte & (1u << (i % 8)))
            s_Set += (s_Set.empty() ? "" : ", ") + std::string(kBitNames[i]);
    }

    int32_t s_RuntimeId = 0;
    std::memcpy(&s_RuntimeId, &p_Bytes[kActorRuntimeIdAt - kStashProbeBegin], sizeof(s_RuntimeId));
    return "bits set: " + (s_Set.empty() ? std::string("none") : s_Set) + "; m_nActorRuntimeId " +
           std::to_string(s_RuntimeId);
}

std::vector<size_t> StashProbeDiff(const StashProbeBytes& p_A, const StashProbeBytes& p_B) {
    std::vector<size_t> s_Out;

    for (size_t i = 0; i < p_A.size(); ++i) {
        if (p_A[i] != p_B[i])
            s_Out.push_back(kStashProbeBegin + i);
    }

    return s_Out;
}

std::string StashProbeDiffText(const StashProbeBytes& p_A, const StashProbeBytes& p_B, size_t p_Max) {
    const std::vector<size_t> s_Diff = StashProbeDiff(p_A, p_B);

    if (s_Diff.empty())
        return "none";

    std::string s_Text;

    for (size_t k = 0; k < s_Diff.size() && k < p_Max; ++k) {
        const size_t s_At = s_Diff[k] - kStashProbeBegin;
        s_Text += (k ? ", " : "") + Hex(s_Diff[k], "0x%04X") + " (" + Hex(p_A[s_At], "%02X") + " -> " +
                  Hex(p_B[s_At], "%02X") + ")";
    }

    if (s_Diff.size() > p_Max)
        s_Text += ", ... " + std::to_string(s_Diff.size() - p_Max) + " more";

    return s_Text;
}

namespace {

// The value every dump in p_Group has at p_At (masked), or -1 when they differ.
int Uniform(std::span<const StashProbeBytes> p_Group, size_t p_At, uint8_t p_Mask) {
    int s_Value = -1;

    for (const StashProbeBytes& s_Bytes : p_Group) {
        const int s_Now = s_Bytes[p_At] & p_Mask;

        if (s_Value == -1)
            s_Value = s_Now;
        else if (s_Value != s_Now)
            return -1;
    }

    return s_Value;
}

} // namespace

std::string StashProbeMarkCandidates(std::span<const StashProbeBytes> p_Pool,
                                     std::span<const StashProbeBytes> p_Controls, size_t p_Begin, size_t p_End) {
    if (p_Pool.empty())
        return "no pool dumps";

    if (p_Controls.empty())
        return "no control dumps";

    p_Begin = std::max(p_Begin, kStashProbeBegin);
    p_End = std::min(p_End, kStashProbeEnd);
    std::string s_Text;

    for (size_t s_Abs = p_Begin; s_Abs < p_End; ++s_Abs) {
        const size_t s_At = s_Abs - kStashProbeBegin;
        const int s_Pool = Uniform(p_Pool, s_At, 0xFF);
        const int s_Controls = Uniform(p_Controls, s_At, 0xFF);

        if (s_Pool >= 0 && s_Controls >= 0 && s_Pool != s_Controls)
            s_Text += (s_Text.empty() ? "" : "; ") + std::string("byte ") + Hex(s_Abs, "0x%04X") + " (pool " +
                      Hex(static_cast<size_t>(s_Pool), "%02X") + ", controls " +
                      Hex(static_cast<size_t>(s_Controls), "%02X") + ")";

        for (unsigned s_Bit = 0; s_Bit < 8; ++s_Bit) {
            const uint8_t s_Mask = static_cast<uint8_t>(1u << s_Bit);
            const int s_PoolBit = Uniform(p_Pool, s_At, s_Mask);
            const int s_ControlBit = Uniform(p_Controls, s_At, s_Mask);

            if (s_PoolBit < 0 || s_ControlBit < 0 || s_PoolBit == s_ControlBit)
                continue;

            std::string s_Name;

            if (s_Abs >= kStashProbeBitsAt && (s_Abs - kStashProbeBitsAt) * 8 + s_Bit < kBitNames.size())
                s_Name = " " + std::string(kBitNames[(s_Abs - kStashProbeBitsAt) * 8 + s_Bit]);

            s_Text += (s_Text.empty() ? "" : "; ") + std::string("bit ") + Hex(s_Abs, "0x%04X") + "." +
                      std::to_string(s_Bit) + s_Name + " (pool " + (s_PoolBit ? "1" : "0") + ", controls " +
                      (s_ControlBit ? "1" : "0") + ")";
        }
    }

    return s_Text.empty() ? std::string("none") : s_Text;
}

} // namespace fr
