#include "doctest.h"

#include "Config.h"
#include "Places.h"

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
    using N = fr::PlaceNotice;

    struct Case {
        bool campaign, escalations, freelancer;
        N alone;          // the notice with no active Randomizer
        N withRandomizer; // and with one
    };

    constexpr Case cases[] = {
        {false, false, false, N::NothingChecked, N::NothingChecked},
        {false, false, true, N::None, N::PausedFreelancerOnly},
        {false, true, false, N::None, N::None},
        {false, true, true, N::None, N::None},
        {true, false, false, N::None, N::None},
        {true, false, true, N::None, N::None},
        {true, true, false, N::None, N::None},
        {true, true, true, N::None, N::None},
    };

    for (const Case& c : cases) {
        CAPTURE(c.campaign);
        CAPTURE(c.escalations);
        CAPTURE(c.freelancer);
        const fr::PlaceChoices choices {c.campaign, c.escalations, c.freelancer};
        CHECK(fr::PlaceNoticeFor(true, choices, false) == c.alone);
        CHECK(fr::PlaceNoticeFor(true, choices, true) == c.withRandomizer);
    }
}

TEST_CASE("places: every notice but None has text") {
    CHECK(fr::PlaceNoticeText(fr::PlaceNotice::None).empty());
    CHECK_FALSE(fr::PlaceNoticeText(fr::PlaceNotice::NothingChecked).empty());
    CHECK_FALSE(fr::PlaceNoticeText(fr::PlaceNotice::PausedFreelancerOnly).empty());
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
