#pragma once

// Pure part of waive_death_penalty (qol/mod/DeathPenalty.h): whether 47 pays for a non-target's death. Freelancer's
// evergreen_setup brick takes 50 Merces (1,000 for a suspect) in one chain of signals per dead actor:
//   ActorGenericEventListener .Actor (the dead actor) -> SignalFork_Actor
//     .Out01 -> ActorData, which signals what the game knows of the death (DeathContext, KillClass, IsTarget, ...)
//     .Out04 -> ValueBool_Poll .PollTrue (dead, no target, no guard) -> Non_Target_Kill_Penalty .Subtract
// So the cause is known before the Merces are taken. The Kill event's KillContext is the same value, but the game
// sends that event up to seconds later. A crowd member's death has its own listener, which names no cause.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace fr {

// The chain's entities (blueprint 00C681E41ADBD918).
inline constexpr uint64_t kDeathListenerId = 0x82d218c04f30c2daull;
inline constexpr uint64_t kDeathActorDataId = 0xb1cacd9a90bef6b2ull;
inline constexpr uint64_t kDeathPollId = 0xb6227251908ae8cdull;

// The engine's EDeathContext.
enum class DeathContext : int32_t {
    Undefined = 0,
    NotHero = 1, // the game says 47 did not do it
    Hidden = 2,
    Accident = 3, // 47's accidents and poisonings
    Murder = 4,
};

struct DeathRuling {
    bool waive = false;
    uint64_t actor = 0; // 0: the poll came with no death before it
    std::string why;
};

// One death at a time, as the chain signals it. Charged unless the game says of this very actor that 47 did not
// kill him; explosions and poison are always charged.
class DeathCharge {
public:
    // The listener named a dead actor (0: unreadable). What was known of the last one is dropped.
    void OnDeath(uint64_t actor);
    // ActorData's DeathContext and KillClass for that actor (empty: the value was unreadable).
    void OnContext(std::optional<int32_t> context);
    void OnKillClass(std::optional<std::string_view> killClass);
    // The game is about to charge for him. Used up: a second charge needs a new death.
    DeathRuling OnCharge();

    void Reset();

private:
    uint64_t m_Actor = 0;
    std::optional<int32_t> m_Context;
    std::optional<std::string> m_KillClass;
    bool m_Doubt = false; // a value was unreadable, or two differed
};

} // namespace fr
