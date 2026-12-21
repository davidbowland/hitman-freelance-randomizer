#include "doctest.h"

#include "Config.h"
#include "Places.h"

#include <string_view>

namespace {

constexpr std::string_view kNothingChecked = "Nothing is checked under Where it works, so this mod does nothing.";
constexpr std::string_view kPaused = "Paused: Freelancer Randomizer handles Freelancer, and you chose Freelancer only.";

} // namespace

TEST_CASE("places: each mission kind follows its own box, Freelancer only without an active Randomizer") {
    using V = fr::PlaceVerdict;

    for (int bits = 0; bits < 8; ++bits) {
        const fr::PlaceChoices choices {(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0};
        CAPTURE(choices.campaign);
        CAPTURE(choices.escalations);
        CAPTURE(choices.freelancer);

        for (const bool active : {false, true}) {
            CAPTURE(active);
            CHECK(fr::DecidePlace(fr::MissionKind::None, choices, active) == V::NotAPlace);
            CHECK(fr::DecidePlace(fr::MissionKind::Campaign, choices, active) ==
                  (choices.campaign ? V::Run : V::SwitchedOff));
            CHECK(fr::DecidePlace(fr::MissionKind::Escalation, choices, active) ==
                  (choices.escalations ? V::Run : V::SwitchedOff));
        }

        CHECK(fr::DecidePlace(fr::MissionKind::Freelancer, choices, false) ==
              (choices.freelancer ? V::Run : V::SwitchedOff));
        CHECK(fr::DecidePlace(fr::MissionKind::Freelancer, choices, true) == V::RandomizerHandles);
    }
}

TEST_CASE("places: an untouched ini runs the mod in campaign and Freelancer missions, not in escalations") {
    const fr::Config config;
    const fr::PlaceChoices fromIni {config.whereCampaign, config.whereEscalations, config.whereFreelancer};

    for (const fr::PlaceChoices& choices : {fromIni, fr::PlaceChoices {}}) {
        CHECK(fr::DecidePlace(fr::MissionKind::Campaign, choices, false) == fr::PlaceVerdict::Run);
        CHECK(fr::DecidePlace(fr::MissionKind::Freelancer, choices, false) == fr::PlaceVerdict::Run);
        CHECK(fr::DecidePlace(fr::MissionKind::Escalation, choices, false) == fr::PlaceVerdict::SwitchedOff);
    }
}

TEST_CASE("places: the notice for every choice of boxes") {
    struct Case {
        bool campaign, escalations, freelancer;
        std::string_view alone;          // the text with no active Randomizer
        std::string_view withRandomizer; // and with one
    };

    constexpr Case cases[] = {
        {false, false, false, kNothingChecked, kNothingChecked},
        {false, false, true, "", kPaused},
        {false, true, false, "", ""},
        {false, true, true, "", ""},
        {true, false, false, "", ""},
        {true, false, true, "", ""},
        {true, true, false, "", ""},
        {true, true, true, "", ""},
    };

    for (const Case& c : cases) {
        CAPTURE(c.campaign);
        CAPTURE(c.escalations);
        CAPTURE(c.freelancer);
        const fr::PlaceChoices choices {c.campaign, c.escalations, c.freelancer};
        CHECK(fr::PlaceNoticeText(fr::PlaceNoticeFor(true, choices, false)) == c.alone);
        CHECK(fr::PlaceNoticeText(fr::PlaceNoticeFor(true, choices, true)) == c.withRandomizer);
    }
}

TEST_CASE("places: with the mod enabled, a notice shows exactly when it runs in no mission kind") {
    for (int bits = 0; bits < 8; ++bits) {
        const fr::PlaceChoices choices {(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0};
        CAPTURE(bits);

        for (const bool active : {false, true}) {
            CAPTURE(active);
            bool runs = false;

            for (const fr::MissionKind kind :
                 {fr::MissionKind::Campaign, fr::MissionKind::Escalation, fr::MissionKind::Freelancer})
                runs = runs || fr::DecidePlace(kind, choices, active) == fr::PlaceVerdict::Run;

            CHECK((fr::PlaceNoticeFor(true, choices, active) == fr::PlaceNotice::None) == runs);
        }
    }
}

TEST_CASE("places: no notice while the mod is disabled, whatever is checked") {
    for (int bits = 0; bits < 8; ++bits) {
        const fr::PlaceChoices choices {(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0};
        CAPTURE(bits);

        for (const bool active : {false, true}) {
            CAPTURE(active);
            CHECK(fr::PlaceNoticeText(fr::PlaceNoticeFor(false, choices, active)).empty());
        }
    }
}
