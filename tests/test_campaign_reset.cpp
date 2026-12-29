#include "doctest.h"

#include "CampaignReset.h"
#include "PinIds.h"
#include "RandomizerPinIds.h"

TEST_CASE("campaign reset: Abort Campaign and the hardcore toggle's pins are matched on their own entity") {
    CHECK(fr::CampaignResetOf(fr::kCampaignAborterId, fr::kPinAbortCampaign) == fr::CampaignReset::Abort);
    CHECK(fr::CampaignResetOf(fr::kHardcoreToggleId, fr::kPinEnableHardcore) == fr::CampaignReset::HardcoreOn);
    CHECK(fr::CampaignResetOf(fr::kHardcoreToggleId, fr::kPinDisableHardcore) == fr::CampaignReset::HardcoreOff);

    // A pin on the other entity, another pin, another entity.
    CHECK(fr::CampaignResetOf(fr::kHardcoreToggleId, fr::kPinAbortCampaign) == fr::CampaignReset::None);
    CHECK(fr::CampaignResetOf(fr::kCampaignAborterId, fr::kPinEnableHardcore) == fr::CampaignReset::None);
    CHECK(fr::CampaignResetOf(fr::kCampaignAborterId, fr::kPinOut) == fr::CampaignReset::None);
    CHECK(fr::CampaignResetOf(0x1234ull, fr::kPinAbortCampaign) == fr::CampaignReset::None);
    CHECK(fr::CampaignResetOf(0, 0) == fr::CampaignReset::None);
}

TEST_CASE("campaign reset: the pin pre-check takes only the three pins") {
    CHECK(fr::IsCampaignResetPin(fr::kPinAbortCampaign));
    CHECK(fr::IsCampaignResetPin(fr::kPinEnableHardcore));
    CHECK(fr::IsCampaignResetPin(fr::kPinDisableHardcore));
    CHECK_FALSE(fr::IsCampaignResetPin(fr::kPinOut));
    CHECK_FALSE(fr::IsCampaignResetPin(0));
}

TEST_CASE("campaign reset: each signal has a campaign line; None has none") {
    CHECK(fr::CampaignResetLine(fr::CampaignReset::Abort) ==
          "campaign: Abort Campaign in the safehouse (the next campaign generation re-rolls payouts)");
    CHECK(fr::CampaignResetLine(fr::CampaignReset::HardcoreOn).starts_with("campaign: hardcore turned on"));
    CHECK(fr::CampaignResetLine(fr::CampaignReset::HardcoreOff).starts_with("campaign: hardcore turned off"));
    CHECK(fr::CampaignResetLine(fr::CampaignReset::None).empty());
}
