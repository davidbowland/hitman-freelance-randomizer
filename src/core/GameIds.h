#pragma once

// Game ids the shared entity reads use (mod/EntityWalk.cpp): the runtime resource id of a brick, and the id of a
// sub-entity (m_nEntityID) in it. The quality-of-life features' ids are in qol/core/QolGameIds.h and the Randomizer's
// in randomizer/core/RandomizerGameIds.h.

#include <cstdint>

namespace fr {

// The evergreen_setup brick ([assembly:/_pro/scenes/bricks/evergreen_setup.brick].pc_entitytype),
// Freelancer's own systems, loaded in every Freelancer scene.
inline constexpr uint64_t kEvergreenSetupBrick = 0x006864DBF5FD7CD4ull;

// The campaign seed's entity (ZValueInt, m_nValue) in evergreen_setup: the
// supplier's five gun selectors take their m_Seed from it.
inline constexpr uint64_t kCampaignSeedEntityId = 0xb73d9349324f8074ull;

} // namespace fr
