#pragma once

// The safehouse's Abort Campaign and hardcore toggle, as seen by the output
// pin hook (src/mod/PinHooks.cpp). Logging only: each ends the campaign, and
// the next campaign generation rolls a new seed (and the payouts with it).
// Ids from the safehouse brick (as hitman-no-penalty's EntityIds.h has them).

#include <cstdint>
#include <string_view>

namespace fr {

// The safehouse's AbortCampaign output pin sender.
inline constexpr uint64_t kCampaignAborterId = 0xfc37e5f52414557cull;
// The safehouse's hardcore toggle: its enableHardcore / disableHardcore output pins.
inline constexpr uint64_t kHardcoreToggleId = 0x3a92ebeb469fce93ull;

enum class CampaignReset : uint8_t {
    None,
    Abort,       // kCampaignAborterId AbortCampaign
    HardcoreOn,  // kHardcoreToggleId enableHardcore
    HardcoreOff, // kHardcoreToggleId disableHardcore
};

// Whether p_PinId is one of the three pins (the hot path's first check, before the entity id is read).
bool IsCampaignResetPin(uint32_t p_PinId);

// What an output pin signal of entity p_EntityId is; None for any other entity or pin.
CampaignReset CampaignResetOf(uint64_t p_EntityId, uint32_t p_PinId);

// The log line ("campaign: ..."); empty for None.
std::string_view CampaignResetLine(CampaignReset p_Reset);

} // namespace fr
