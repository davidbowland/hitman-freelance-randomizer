#include "doctest.h"

#include "StashProbe.h"

#include <array>
#include <string>

TEST_CASE("stash probe: hex rows start at 0x1140") {
    fr::StashProbeBytes s_Bytes {};
    s_Bytes[0] = 0xAB;
    s_Bytes[16] = 0x01;
    const std::string s_Hex = fr::StashProbeHex(s_Bytes);
    CHECK(s_Hex.starts_with("1140: AB 00"));
    CHECK(s_Hex.find(" | 1150: 01 00") != std::string::npos);
    CHECK(s_Hex.find(" | 11B0:") != std::string::npos);
    CHECK(s_Hex.find("11C0") == std::string::npos);
}

TEST_CASE("stash probe: named bits follow ZActor.h") {
    fr::StashProbeBytes s_Bytes {};
    CHECK(fr::StashProbeNamedBits(s_Bytes) == "bits set: none; m_nActorRuntimeId 0");

    s_Bytes[0x1178 - fr::kStashProbeBegin] = 0x07; // activated, enabled, alive
    s_Bytes[fr::kContractTargetByte - fr::kStashProbeBegin] = fr::kContractTargetBit;
    s_Bytes[0x117C - fr::kStashProbeBegin] = 0x10; // m_bBodyHidden
    s_Bytes[0x117D - fr::kStashProbeBegin] = 0x80; // m_bHasClothOutfit
    s_Bytes[fr::kActorRuntimeIdAt - fr::kStashProbeBegin] = 42;
    CHECK(fr::StashProbeNamedBits(s_Bytes) ==
          "bits set: m_bActorActivated, m_bEnabled, m_bAlive, m_bContractTarget, m_bBodyHidden, m_bHasClothOutfit; "
          "m_nActorRuntimeId 42");
}

TEST_CASE("stash probe: differences between two actors") {
    fr::StashProbeBytes s_A {};
    fr::StashProbeBytes s_B {};
    CHECK(fr::StashProbeDiff(s_A, s_B).empty());
    CHECK(fr::StashProbeDiffText(s_A, s_B, 4) == "none");

    s_B[0x1178 - fr::kStashProbeBegin] = 0x08;
    s_B[0x117C - fr::kStashProbeBegin] = 0x01;
    s_B[0] = 0xFF;
    CHECK(fr::StashProbeDiff(s_A, s_B) == std::vector<size_t> {0x1140, 0x1178, 0x117C});
    CHECK(fr::StashProbeDiffText(s_A, s_B, 2) == "0x1140 (00 -> FF), 0x1178 (00 -> 08), ... 1 more");
}

TEST_CASE("stash probe: the mark candidates are uniform per group and differ between them") {
    fr::StashProbeBytes s_PoolA {};
    fr::StashProbeBytes s_PoolB {};
    fr::StashProbeBytes s_Control {};
    const size_t s_At = 0x117C - fr::kStashProbeBegin;
    s_PoolA[s_At] = 0x11; // bit 0 varies within the pool, bit 4 (m_bBodyHidden) is the mark
    s_PoolB[s_At] = 0x10;
    s_PoolA[0x1171 - fr::kStashProbeBegin] = 0x05; // byte 0x1171: pool 05, controls 00
    s_PoolB[0x1171 - fr::kStashProbeBegin] = 0x05;
    s_PoolA[0x1190 - fr::kStashProbeBegin] = 0x01; // outside the range searched
    s_PoolB[0x1190 - fr::kStashProbeBegin] = 0x01;

    const std::array<fr::StashProbeBytes, 2> s_Pool {s_PoolA, s_PoolB};
    const std::array<fr::StashProbeBytes, 1> s_Controls {s_Control};
    CHECK(fr::StashProbeMarkCandidates(s_Pool, s_Controls) ==
          "byte 0x1171 (pool 05, controls 00); bit 0x1171.0 (pool 1, controls 0); bit 0x1171.2 (pool 1, controls 0); "
          "bit 0x117C.4 m_bBodyHidden (pool 1, controls 0)");

    const std::array<fr::StashProbeBytes, 1> s_Same {s_Control};
    CHECK(fr::StashProbeMarkCandidates(s_Same, s_Controls) == "none");
    CHECK(fr::StashProbeMarkCandidates({}, s_Controls) == "no pool dumps");
    CHECK(fr::StashProbeMarkCandidates(s_Pool, {}) == "no control dumps");
}
