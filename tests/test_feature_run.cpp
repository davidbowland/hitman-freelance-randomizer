#include "doctest.h"

#include "FeatureRun.h"

#include <functional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// Writes its name to the log when it runs, then does what the test gave it.
struct FakeFeature {
    std::string name;
    std::vector<std::string>& log;
    bool armed = true;
    bool blocks = false;
    std::function<void()> then {};

    bool Handle() {
        log.push_back(name);

        if (then)
            then();

        return blocks;
    }
};

using Log = std::vector<std::string>;
using List = std::vector<FakeFeature*>;

void RunFrame(const List& p_List) {
    fr::RunAll<FakeFeature>(p_List, [](FakeFeature& p_Feature) { p_Feature.Handle(); });
}

bool RunPin(const List& p_List) {
    return fr::RunUntilBlocked<FakeFeature>(
        p_List, [](const FakeFeature& p_Feature) { return p_Feature.armed; },
        [](FakeFeature& p_Feature) { return p_Feature.Handle(); });
}

} // namespace

TEST_CASE("feature run: every feature runs, in the list's order") {
    Log log;
    FakeFeature a {"a", log}, b {"b", log}, c {"c", log};
    b.blocks = true; // means nothing outside the pin lists

    RunFrame({&c, &a, &b});
    CHECK(log == Log {"c", "a", "b"});

    RunFrame({});
    CHECK(log.size() == 3);
}

TEST_CASE("feature run: the first feature that blocks a signal stops the later ones only") {
    Log log;
    FakeFeature a {"a", log}, b {"b", log}, c {"c", log};

    CHECK_FALSE(RunPin({&a, &b, &c}));
    CHECK(log == Log {"a", "b", "c"});

    log.clear();
    b.blocks = true;
    c.blocks = true;
    CHECK(RunPin({&a, &b, &c}));
    CHECK(log == Log {"a", "b"});
}

TEST_CASE("feature run: a feature that isn't armed is skipped and can't block") {
    Log log;
    FakeFeature a {"a", log}, b {"b", log}, c {"c", log};
    a.armed = false;
    a.blocks = true;

    CHECK_FALSE(RunPin({&a, &b, &c}));
    CHECK(log == Log {"b", "c"});

    // Asked right before its call: an earlier feature's handler can still disarm or arm a later one.
    log.clear();
    a.armed = true;
    a.blocks = false;
    c.armed = false;
    a.then = [&] {
        b.armed = false;
        c.armed = true;
    };
    CHECK_FALSE(RunPin({&a, &b, &c}));
    CHECK(log == Log {"a", "c"});
}

TEST_CASE("feature run: a throw leaves the later features unrun and reaches the caller") {
    Log log;
    FakeFeature a {"a", log}, b {"b", log}, c {"c", log};
    b.then = [] { throw std::runtime_error("b failed"); };

    CHECK_THROWS_WITH_AS(RunFrame({&a, &b, &c}), "b failed", std::runtime_error);
    CHECK(log == Log {"a", "b"});

    log.clear();
    CHECK_THROWS_WITH_AS(RunPin({&a, &b, &c}), "b failed", std::runtime_error);
    CHECK(log == Log {"a", "b"});
}

TEST_CASE("feature run: a signal sent from inside a handler runs whole, then the outer one goes on") {
    Log log;
    FakeFeature a {"a", log}, b {"b", log}, c {"c", log};
    const List list {&a, &b, &c};
    bool sent = false;
    bool innerBlocked = false;

    // b sends one signal of its own, which c blocks; c lets the outer one through.
    b.then = [&] {
        if (sent)
            return;

        sent = true;
        c.blocks = true;
        innerBlocked = RunPin(list);
        c.blocks = false;
    };

    CHECK_FALSE(RunPin(list));
    CHECK(innerBlocked);
    CHECK(log == Log {"a", "b", "a", "b", "c", "c"});
}

TEST_CASE("feature run: cleaning a list drops nulls and repeats, keeping each feature's first place") {
    Log log;
    FakeFeature a {"a", log}, b {"b", log}, c {"c", log};

    List list {nullptr, &b, &a, &b, nullptr, &c, &a, &b};
    CHECK(fr::CleanList(list) == 5);
    CHECK(list == List {&b, &a, &c});

    CHECK(fr::CleanList(list) == 0);
    CHECK(list == List {&b, &a, &c});

    List nothing {nullptr, nullptr};
    CHECK(fr::CleanList(nothing) == 2);
    CHECK(nothing.empty());
}
