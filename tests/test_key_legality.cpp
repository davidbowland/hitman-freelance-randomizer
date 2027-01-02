#include "doctest.h"

#include "KeyLegality.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <span>

namespace {

// The blueprints of a chain of nested interactions, outermost first: the steps taken until the illegal action entity,
// or empty when the chain is refused or ends before it.
std::optional<size_t> StepsToIllegalAction(std::initializer_list<uint64_t> p_Blueprints) {
    size_t steps = 0;

    for (const uint64_t blueprint : p_Blueprints) {
        const std::optional<fr::InteractionStep> step = fr::NextInInteraction(blueprint, steps > 0);

        if (!step)
            return std::nullopt;

        ++steps;

        if (step->isIllegalAction)
            return steps;
    }

    return std::nullopt;
}

constexpr uint64_t kWrapper = 0x0001DA791B3E0ADFull;     // interaction_subaction
constexpr uint64_t kInteraction = 0x000EDE848016CBE4ull; // interaction_subaction_noinvestigate

} // namespace

TEST_CASE("key legality: every blueprint of the table is found, and the table can be searched") {
    const std::span<const uint64_t> keys = fr::IllegalKeyBlueprints();
    REQUIRE_FALSE(keys.empty());
    // Strictly ascending: sorted, and none twice.
    CHECK(std::adjacent_find(keys.begin(), keys.end(), std::greater_equal<>()) == keys.end());

    for (const uint64_t key : keys) {
        CAPTURE(key);
        CHECK(fr::IsIllegalKeyBlueprint(key));
    }
}

TEST_CASE("key legality: a blueprint that isn't in the table is no illegal key") {
    const std::span<const uint64_t> keys = fr::IllegalKeyBlueprints();

    // Right beside each entry, and both ends of the range.
    for (const uint64_t key : keys) {
        CAPTURE(key);

        for (const uint64_t other : {key - 1, key + 1})
            CHECK(fr::IsIllegalKeyBlueprint(other) == (std::find(keys.begin(), keys.end(), other) != keys.end()));
    }

    CHECK_FALSE(fr::IsIllegalKeyBlueprint(0));
    CHECK_FALSE(fr::IsIllegalKeyBlueprint(UINT64_MAX));

    // The templates a key or a reader is built with, which every other item and interaction has too.
    for (const uint64_t other : {fr::kItemCoreTblu, fr::kCardReaderTblu, kWrapper, kInteraction}) {
        CAPTURE(other);
        CHECK_FALSE(fr::IsIllegalKeyBlueprint(other));
    }
}

TEST_CASE("key legality: an interaction leads to its illegal action entity, directly or through one wrapper") {
    CHECK(StepsToIllegalAction({kInteraction}) == 1);
    CHECK(StepsToIllegalAction({kWrapper, kInteraction}) == 2);

    // The wrapper's inner interaction and the illegal action entity are different sub-entities.
    CHECK(fr::NextInInteraction(kWrapper, false)->id != fr::NextInInteraction(kInteraction, true)->id);
}

TEST_CASE("key legality: an interaction built another way is refused") {
    CHECK_FALSE(StepsToIllegalAction({kWrapper, kWrapper, kInteraction}).has_value());

    for (const uint64_t other : {uint64_t {0}, fr::kItemCoreTblu, kInteraction + 1}) {
        CAPTURE(other);
        CHECK_FALSE(StepsToIllegalAction({other}).has_value());
        CHECK_FALSE(StepsToIllegalAction({kWrapper, other}).has_value());
    }
}
