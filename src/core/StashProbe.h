#pragma once

// The target stash probe (logging only; src/mod/TargetPoolSwap.cpp): which
// ZActor bytes mark a target pool member as a "potential target" that cannot
// be stashed alive. The pool swap runs after the game marked the original
// pool, so a replaced candidate stays unstashable and a swapped-in actor can
// be stashed alive (a softlock). The probe dumps ZActor bytes
// kStashProbeBegin to kStashProbeEnd (around the m_bUnk* bit fields at
// 0x1178-0x117D, devpkg Glacier/ZActor.h) for each swap pair and a few
// controls, and names the known bits.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace fr {

inline constexpr size_t kStashProbeBegin = 0x1140;
inline constexpr size_t kStashProbeEnd = 0x11C0;
inline constexpr size_t kStashProbeSize = kStashProbeEnd - kStashProbeBegin;

// ZActor's bit fields: byte 0x1178 bit 0 is m_bActorActivated, ... (48 bits to 0x117D).
inline constexpr size_t kStashProbeBitsAt = 0x1178;
// m_bContractTarget: byte 0x117A, bit 0.
inline constexpr size_t kContractTargetByte = 0x117A;
inline constexpr uint8_t kContractTargetBit = 0x01;
// m_nActorRuntimeId (int32).
inline constexpr size_t kActorRuntimeIdAt = 0x119C;

using StashProbeBytes = std::array<uint8_t, kStashProbeSize>;

// The bytes as hex, 16 per group: "1140: 00 01 ... | 1150: ...".
std::string StashProbeHex(const StashProbeBytes& p_Bytes);

// The bit fields at 0x1178-0x117D that are set, by name ("m_bEnabled,
// m_bUnk3, ..."), and m_nActorRuntimeId; "none" when no bit is set.
std::string StashProbeNamedBits(const StashProbeBytes& p_Bytes);

// The absolute offsets (0x1140 based) where the two dumps differ.
std::vector<size_t> StashProbeDiff(const StashProbeBytes& p_A, const StashProbeBytes& p_B);

// "0x1178 (01 -> 03), 0x117C (10 -> 00)" for StashProbeDiff's offsets, at most p_Max; "none" when empty.
std::string StashProbeDiffText(const StashProbeBytes& p_A, const StashProbeBytes& p_B, size_t p_Max);

// The mark search: the bytes and bits in [p_Begin, p_End) (absolute
// offsets inside the probe range) whose value is the same within every dump
// of p_Pool, the same within every dump of p_Controls, and different between
// the two: "byte 0x117C (pool 10, controls 00); bit 0x117C.4 m_bBodyHidden
// (pool 1, controls 0)". "none" when nothing qualifies; empty groups give
// "no pool dumps" / "no control dumps".
std::string StashProbeMarkCandidates(std::span<const StashProbeBytes> p_Pool,
                                     std::span<const StashProbeBytes> p_Controls, size_t p_Begin = 0x1170,
                                     size_t p_End = 0x1180);

} // namespace fr
