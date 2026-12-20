#pragma once

// The engine's actor types (EActorType), by number: shared by the randomizer's guard weapons (GuardWeapons.h) and
// the actor reads every edition uses (src/mod/ActorReads.*).

#include <cstdint>
#include <string>

namespace fr {

// EActorType::eAT_Guard.
inline constexpr int32_t kActorTypeGuard = 1;

// The EActorType enumerator's name, or "actor type <n>" for other values.
std::string ActorTypeName(int32_t type);

} // namespace fr
