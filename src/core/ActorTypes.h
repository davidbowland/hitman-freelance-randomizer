#pragma once

// The engine's actor types (EActorType), by number, for the actor reads (src/mod/ActorReads.*) and the features.

#include <cstdint>
#include <string>

namespace fr {

// EActorType::eAT_Guard.
inline constexpr int32_t kActorTypeGuard = 1;

// The EActorType enumerator's name, or "actor type <n>" for other values.
std::string ActorTypeName(int32_t type);

} // namespace fr
