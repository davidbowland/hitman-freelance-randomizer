#pragma once

// The prestige objectives' table and names: shared by the randomizer's prestige shuffle (PrestigeCards.h) and the
// Arrange Meeting watch (MeetingWatch.h), which logs a taken objective by name.

#include <array>
#include <cstdint>
#include <string>

namespace fr {

// Vanilla rule (IOI, May 2023): at most one card per category.
enum class PrestigeCategory : uint8_t {
    None,
    SilentAssassin, // 101, 115, 116
    Timed,          // 117-120 (and the showdown-only 126)
    Multikill,      // 121-123 (collateral kills)
};

struct PrestigeChoice {
    int32_t objective; // 101 to 136 (the CPD's OptinPayoutObjective number)
    uint64_t entryId;  // the choice entry's sub-entity id in the picker template
    const char* name;
    PrestigeCategory category;
    const char* excluded; // why a regular pick never draws it (kExcludedShowdown: the showdown pool), or nullptr
};

// Why an objective is not drawn (for the log). Pointers to
// literals: compare the text, not the pointer (a build need not merge them).
inline constexpr const char* kExcludedSetting = "in prestige_exclude";
inline constexpr const char* kExcludedPerfectRun = "disabled by IOI: no laptop screen, cannot be taken";
inline constexpr const char* kExcludedShowdown = "showdown only";
inline constexpr const char* kExcludedNotInGame = "not in the game: no picker offers it";
inline constexpr const char* kExcludedRegular = "a regular objective: not for a showdown pick";
inline constexpr const char* kExcludedShowdownSetting = "in showdown_prestige_exclude";

// The names are the game's own; 124 is not on the game's prestige list and
// no picker offers it: excluded, so the shuffle never draws it even if a
// picker listed it.
inline constexpr std::array<PrestigeChoice, 36> kPrestigeChoices {{
    {101, 0x9b97127ea6e1ae87ull, "Silent Assassin", PrestigeCategory::SilentAssassin, nullptr},
    {102, 0xe3f800bc9c7a263full, "Melee Kill - Epic", PrestigeCategory::None, nullptr},
    {103, 0x3b02668960a3a4f8ull, "Sniper Kill - Epic", PrestigeCategory::None, nullptr},
    {104, 0xff0235162a39b068ull, "Shotgun Kill - Epic", PrestigeCategory::None, nullptr},
    {105, 0x8be3189041b605a1ull, "Sub Machine Gun Kill - Epic", PrestigeCategory::None, nullptr},
    {106, 0xf239d77121d109dcull, "Silenced Pistol Kill - Epic", PrestigeCategory::None, nullptr},
    {107, 0xbbc2e5d5ee2b5f93ull, "Unsilenced Pistol Kill - Epic", PrestigeCategory::None, nullptr},
    {108, 0x19974dc3351a3f58ull, "Assault Rifle Kill - Epic", PrestigeCategory::None, nullptr},
    {109, 0x29b64020f77bda46ull, "Headshot Kill - Legendary", PrestigeCategory::None, nullptr},
    {110, 0x924e9edceccb053eull, "Icepick Kill", PrestigeCategory::None, nullptr},
    {111, 0x43aeef70d54f7e9dull, "Katana Kill", PrestigeCategory::None, nullptr},
    {112, 0x076581a5383136bbull, "Shuriken Kill", PrestigeCategory::None, nullptr},
    {113, 0xcb2812589bac9e88ull, "Axe Kill", PrestigeCategory::None, nullptr},
    {114, 0xe6a60953ebf17fc6ull, "Knife Kill", PrestigeCategory::None, nullptr},
    {115, 0x6c9e057bf1722e55ull, "Silent Assassin - Suit Only", PrestigeCategory::SilentAssassin, nullptr},
    {116, 0x52c5abe4483bcd05ull, "Silent Assassin - No Firearms", PrestigeCategory::SilentAssassin, nullptr},
    {117, 0x0d1c293eeae33cf3ull, "Timed - Get Disguises", PrestigeCategory::Timed, nullptr},
    {118, 0x51aabf81a790fe1dull, "Timed - Hide and Seek", PrestigeCategory::Timed, nullptr},
    {119, 0x127cac3fcc421b01ull, "Timed - Time Trial", PrestigeCategory::Timed, nullptr},
    {120, 0x50fba0929ef004b4ull, "Timed - Silent Takedown", PrestigeCategory::Timed, nullptr},
    {121, 0x64b20bff335772dbull, "Collateral Kill - Firearms", PrestigeCategory::Multikill, nullptr},
    {122, 0xceac0e17f2876c58ull, "Collateral Kill - Accident", PrestigeCategory::Multikill, nullptr},
    {123, 0x84c8d9ae802103f6ull, "Collateral Kill - Explosion", PrestigeCategory::Multikill, nullptr},
    {124, 0x51607fd0a9b00a19ull, "Shoot Target into Water", PrestigeCategory::None, kExcludedNotInGame},
    {125, 0xfd261f342e61afd9ull, "Pacify - Baseball Bat", PrestigeCategory::None, nullptr},
    {126, 0x02b3da6037391e5cull, "Timed - Pacify Suspects - Silent", PrestigeCategory::Timed, kExcludedShowdown},
    // Not in the task's showdown list, but the leader only exists in showdowns
    // (the safehouse names its helper "Showdown Kill Meeting").
    {127, 0xa8e34ea0af2245b8ull, "Eliminate Leader - Heading for a Meeting", PrestigeCategory::None, kExcludedShowdown},
    {128, 0x577028b6c5a23080ull, "Eliminate Leader - During Tell", PrestigeCategory::None, kExcludedShowdown},
    {129, 0x9ae96239ae91344dull, "Eliminate Leader - Escaping", PrestigeCategory::None, kExcludedShowdown},
    {130, 0xe94f3aa849f9b76aull, "Pacify Suspects - Silent", PrestigeCategory::None, kExcludedShowdown},
    {131, 0x090cf5683f1781a7ull, "Eliminate Leader - Oil or Water Canister Trap", PrestigeCategory::None,
     kExcludedShowdown},
    {132, 0x58a46205bc0da5dfull, "Neutralize an Assassin", PrestigeCategory::None, kExcludedShowdown},
    {133, 0x8a31b1be4e250847ull, "Neutralize Lookout", PrestigeCategory::None, kExcludedShowdown},
    {134, 0x7f5805c1f5644663ull, "Open Safe - Explosive", PrestigeCategory::None, nullptr},
    {135, 0x57c047415a7dbd37ull, "Arrange Meeting", PrestigeCategory::None, kExcludedShowdown},
    {136, 0xf3917c0e5b1f94d8ull, "Perfect Run", PrestigeCategory::None, kExcludedPerfectRun},
}};

const PrestigeChoice* PrestigeChoiceByObjective(int32_t objective);

// "<number> <name>", or "<number> (unknown)".
std::string PrestigeChoiceText(int32_t objective);

} // namespace fr
