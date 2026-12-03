#include "doctest.h"

#include "Merces.h"
#include "PrestigeCards.h"

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace {

// The exclusions these draws were written against (prestige_exclude's default
// before the Timed objectives joined it): 115 only.
const std::set<int32_t> kSuitOnly {115};

std::vector<int32_t> AllObjectives() {
    std::vector<int32_t> all;

    for (int32_t n = 101; n <= 136; ++n)
        all.push_back(n);

    return all;
}

void CheckRules(const std::array<int32_t, fr::kPrestigeCards>& cards) {
    std::set<int32_t> distinct(cards.begin(), cards.end());
    CHECK(distinct.size() == fr::kPrestigeCards);
    std::map<fr::PrestigeCategory, int> perCategory;

    for (const int32_t objective : cards) {
        const fr::PrestigeChoice* choice = fr::PrestigeChoiceByObjective(objective);
        REQUIRE(choice);
        CHECK(choice->excluded == nullptr);
        CHECK(objective != 115);
        CHECK(objective != 136);
        ++perCategory[choice->category];
    }

    CHECK(perCategory[fr::PrestigeCategory::SilentAssassin] <= 1);
    CHECK(perCategory[fr::PrestigeCategory::Timed] <= 1);
    CHECK(perCategory[fr::PrestigeCategory::Multikill] <= 1);

    for (size_t i = 0; i < cards.size(); ++i)
        CHECK(fr::PrestigeCardAccepts(i, cards[i]));
}

// CheckRules, but 115 may fill a card when prestige_exclude leaves too few.
void CheckRulesExcept115(const std::array<int32_t, fr::kPrestigeCards>& cards) {
    std::set<int32_t> distinct(cards.begin(), cards.end());
    CHECK(distinct.size() == fr::kPrestigeCards);
    std::map<fr::PrestigeCategory, int> perCategory;

    for (size_t i = 0; i < cards.size(); ++i) {
        const fr::PrestigeChoice* choice = fr::PrestigeChoiceByObjective(cards[i]);
        REQUIRE(choice);
        CHECK(choice->excluded == nullptr);
        CHECK(fr::PrestigeCardAccepts(i, cards[i]));

        if (choice->category != fr::PrestigeCategory::None)
            CHECK(++perCategory[choice->category] == 1);
    }
}

} // namespace

TEST_CASE("prestige cards: the table holds 101 to 136 once each, with distinct entry ids") {
    std::set<uint64_t> ids;

    for (size_t i = 0; i < fr::kPrestigeChoices.size(); ++i) {
        CHECK(fr::kPrestigeChoices[i].objective == static_cast<int32_t>(101 + i));
        ids.insert(fr::kPrestigeChoices[i].entryId);
    }

    CHECK(ids.size() == fr::kPrestigeChoices.size());
    // Spot checks against the game's picker template.
    CHECK(fr::PrestigeChoiceByObjective(115)->entryId == 0x6c9e057bf1722e55ull);
    CHECK(fr::PrestigeChoiceByObjective(124)->entryId == 0x51607fd0a9b00a19ull);
    CHECK(fr::PrestigeChoiceByObjective(136)->entryId == 0xf3917c0e5b1f94d8ull);
    CHECK(fr::PrestigeChoiceByEntry(0x9b97127ea6e1ae87ull)->objective == 101);
    CHECK(fr::PrestigeChoiceByEntry(0x1234) == nullptr);
    CHECK(fr::PrestigeChoiceByObjective(100) == nullptr);
    CHECK(fr::PrestigeChoiceText(124) == "124 Shoot Target into Water");
    CHECK(fr::PrestigeChoiceText(99) == "99 (unknown)");
}

TEST_CASE("prestige cards: exclusions and categories") {
    // The table's own exclusions; 115 and the Timed 117-120 are prestige_exclude's default instead.
    const std::set<int32_t> excluded {124, 126, 127, 128, 129, 130, 131, 132, 133, 135, 136};

    for (const fr::PrestigeChoice& choice : fr::kPrestigeChoices)
        CHECK_MESSAGE((choice.excluded != nullptr) == excluded.contains(choice.objective), choice.objective);

    CHECK(fr::DefaultPrestigeExclude() == std::set<int32_t> {115, 117, 118, 119, 120});
    CHECK_FALSE(fr::PrestigeChoiceDrawable(*fr::PrestigeChoiceByObjective(115)));
    CHECK(fr::PrestigeChoiceDrawable(*fr::PrestigeChoiceByObjective(115), {}));

    for (const int32_t n : {117, 118, 119, 120})
        CHECK(fr::PrestigeChoiceByObjective(n)->category == fr::PrestigeCategory::Timed);

    for (const int32_t n : {121, 122, 123})
        CHECK(fr::PrestigeChoiceByObjective(n)->category == fr::PrestigeCategory::Multikill);

    for (const int32_t n : {101, 115, 116})
        CHECK(fr::PrestigeChoiceByObjective(n)->category == fr::PrestigeCategory::SilentAssassin);

    CHECK(fr::PrestigeChoiceByObjective(124)->category == fr::PrestigeCategory::None);
    // 124 Shoot Target into Water is not in the game: never drawn, even if a picker offered it.
    CHECK(std::string_view(fr::PrestigeChoiceByObjective(124)->excluded) == fr::kExcludedNotInGame);
    CHECK_FALSE(fr::PrestigeChoiceDrawable(*fr::PrestigeChoiceByObjective(124), {}));
}

TEST_CASE("prestige cards: names agree with the safehouse helpers' objective numbers") {
    for (const fr::PrestigeChoice& choice : fr::kPrestigeChoices)
        CHECK(fr::PrestigeObjectiveName(choice.objective) != nullptr);
}

TEST_CASE("prestige cards: every draw follows the rules") {
    const std::vector<int32_t> all = AllObjectives();

    for (int32_t seed : {1, -7, 123456789, 2147483647}) {
        for (uint32_t counter = 0; counter < 300; ++counter) {
            const auto cards = fr::DrawPrestigeCards(seed, counter, all, {}, kSuitOnly);
            REQUIRE(cards);
            CheckRules(*cards);
        }
    }
}

TEST_CASE("prestige cards: draws are deterministic and change with the counter and the seed") {
    const std::vector<int32_t> all = AllObjectives();
    const auto a = fr::DrawPrestigeCards(42, 3, all, {}, kSuitOnly);
    const auto b = fr::DrawPrestigeCards(42, 3, all, {}, kSuitOnly);
    REQUIRE(a);
    CHECK(*a == *b);

    std::set<std::array<int32_t, 3>> byCounter;
    std::set<std::array<int32_t, 3>> bySeed;

    for (uint32_t counter = 0; counter < 20; ++counter)
        byCounter.insert(*fr::DrawPrestigeCards(42, counter, all, {}, kSuitOnly));

    for (int32_t seed = 1; seed <= 20; ++seed)
        bySeed.insert(*fr::DrawPrestigeCards(seed, 0, all, {}, kSuitOnly));

    CHECK(byCounter.size() >= 15);
    CHECK(bySeed.size() >= 15);
}

TEST_CASE("prestige cards: the available set's order does not matter, duplicates count once") {
    std::vector<int32_t> all = AllObjectives();
    std::vector<int32_t> reversed(all.rbegin(), all.rend());
    reversed.push_back(101);
    reversed.push_back(999);

    for (uint32_t counter = 0; counter < 50; ++counter)
        CHECK(*fr::DrawPrestigeCards(9, counter, all, {}, kSuitOnly) ==
              *fr::DrawPrestigeCards(9, counter, reversed, {}, kSuitOnly));
}

TEST_CASE("prestige cards: every allowed objective is drawn sometimes, on every card") {
    const std::vector<int32_t> all = AllObjectives();
    std::array<std::set<int32_t>, 3> seen;

    for (uint32_t counter = 0; counter < 3000; ++counter) {
        const auto cards = *fr::DrawPrestigeCards(77, counter, all, {}, kSuitOnly);

        for (size_t i = 0; i < 3; ++i)
            seen[i].insert(cards[i]);
    }

    // Card A only ever gets a Silent Assassin or Timed objective (its picker shows no other).
    for (const fr::PrestigeChoice& choice : fr::kPrestigeChoices) {
        for (size_t i = 0; i < 3; ++i)
            CHECK_MESSAGE(seen[i].contains(choice.objective) == (fr::PrestigeChoiceDrawable(choice, kSuitOnly) &&
                                                                 fr::PrestigeCardAccepts(i, choice.objective)),
                          choice.objective);
    }
}

TEST_CASE("prestige cards: only available objectives are drawn; too few gives none") {
    const std::vector<int32_t> some {102, 117, 118, 121, 124, 125, 136};

    for (uint32_t counter = 0; counter < 100; ++counter) {
        const auto cards = fr::DrawPrestigeCards(5, counter, some, {}, kSuitOnly);
        REQUIRE(cards);
        CheckRules(*cards);

        for (const int32_t objective : *cards)
            CHECK((objective == 102 || objective == 117 || objective == 118 || objective == 121 || objective == 125));
    }

    // Four timed objectives allow one card only.
    CHECK_FALSE(fr::DrawPrestigeCards(5, 0, std::vector<int32_t> {117, 118, 119, 120}, {}, kSuitOnly));
    // Excluded ones never fill a card.
    CHECK_FALSE(fr::DrawPrestigeCards(5, 0, std::vector<int32_t> {102, 115, 136, 128}, {}, kSuitOnly));
    CHECK_FALSE(fr::DrawPrestigeCards(5, 0, std::vector<int32_t> {}, {}, kSuitOnly));
    // 101 and 116 share the Silent Assassin category.
    CHECK_FALSE(fr::DrawPrestigeCards(5, 0, std::vector<int32_t> {101, 116, 117}, {}, kSuitOnly));
    CHECK(fr::DrawPrestigeCards(5, 0, std::vector<int32_t> {101, 117, 121}, {}, kSuitOnly));
}

TEST_CASE("prestige cards: pick state moves on only for a new campaign or a played card") {
    const fr::PrestigePickState none;
    CHECK(fr::AdvancePrestigePick(none, 10) == fr::PrestigePickState {10, 0, false, std::nullopt});

    const std::array<int32_t, 3> cards {118, 102, 104};
    const fr::PrestigePickState shown {10, 4, false, cards};
    CHECK(fr::AdvancePrestigePick(shown, 10) == shown);
    CHECK(fr::AdvancePrestigePick(shown, 11) == fr::PrestigePickState {11, 0, false, std::nullopt});

    // A taken card keeps the cards in the safehouse (a reload, a new session,
    // the laptop opened again): the laptop can move the cards on several times
    // a minute, and a take then a quit moves them on at the next start.
    const fr::PrestigePickState taken {10, 4, true, cards};
    CHECK(fr::AdvancePrestigePick(taken, 10) == taken);

    // A mission start plays it: the next pick draws new cards, once.
    const fr::PrestigePickState played = fr::ConsumePrestigePick(taken);
    CHECK(played == fr::PrestigePickState {10, 5, false, std::nullopt});
    CHECK(fr::ConsumePrestigePick(played) == played); // a restart of the same mission
    CHECK(fr::ConsumePrestigePick(shown) == shown);   // a mission without a card taken
    CHECK(fr::ConsumePrestigePick(none) == none);
}

TEST_CASE("prestige cards: the generated seed's pick state carries over to the campaign's own seed") {
    const std::array<int32_t, 3> cards {101, 121, 111};
    const fr::PrestigePickState drawn {-1676486928, 0, true, cards};

    const fr::PrestigePickState rekeyed = fr::RekeyPrestigePick(drawn, -1676486928, 1769965632);
    CHECK(rekeyed == fr::PrestigePickState {1769965632, 0, true, cards});
    // The next draw with the campaign's own seed is not a new campaign.
    CHECK(fr::AdvancePrestigePick(rekeyed, 1769965632) == rekeyed);

    // Another campaign's state, or a 0, stays.
    CHECK(fr::RekeyPrestigePick(drawn, 5, 1769965632) == drawn);
    CHECK(fr::RekeyPrestigePick(drawn, -1676486928, 0) == drawn);
    CHECK(fr::RekeyPrestigePick(fr::PrestigePickState {}, 0, 1769965632) == fr::PrestigePickState {});
}

TEST_CASE("prestige cards: a quit and reload shows the same cards until a taken card is played") {
    const std::vector<int32_t> all = AllObjectives();
    const fr::PrestigeRejected nothing {};
    fr::PrestigePickState state = fr::AdvancePrestigePick({}, 216926673);
    const auto first = fr::ChoosePrestigeCards(state, all, nothing, kSuitOnly);
    REQUIRE(first);
    state.cards = first;

    // Take card B, quit: the text in the ini is read back at the next start.
    state.taken = true;
    const auto reloaded = fr::ParsePrestigePickState(fr::FormatPrestigePickState(state));
    REQUIRE(reloaded);
    CHECK(*reloaded == state);
    const fr::PrestigePickState again = fr::AdvancePrestigePick(*reloaded, 216926673);
    CHECK(fr::ChoosePrestigeCards(again, all, nothing, kSuitOnly) == first);

    // The kept cards hold even when the draw for this counter would differ now
    // (fewer objectives offered), as long as they are still offered.
    std::vector<int32_t> fewer;

    for (const int32_t objective : all) {
        if (objective % 3 == 0 || std::find(first->begin(), first->end(), objective) != first->end())
            fewer.push_back(objective);
    }

    CHECK(fr::ChoosePrestigeCards(again, fewer, nothing, kSuitOnly) == first);

    // The mission starts: new cards next time.
    const fr::PrestigePickState next = fr::ConsumePrestigePick(again);
    CHECK(next.counter == again.counter + 1);
    CHECK(fr::ChoosePrestigeCards(next, all, nothing, kSuitOnly) ==
          fr::DrawPrestigeCards(216926673, next.counter, all, {}, kSuitOnly));
}

TEST_CASE("prestige cards: kept cards no longer offered or rejected are drawn again") {
    const std::vector<int32_t> all = AllObjectives();
    fr::PrestigePickState state {7, 2, false, std::array<int32_t, 3> {117, 109, 134}};
    fr::PrestigeRejected rejected {};
    CHECK(fr::ChoosePrestigeCards(state, all, rejected, kSuitOnly) == state.cards);

    // Card A's picker would not show 117 (its condition): card A changes.
    rejected[0].push_back(117);
    const auto redrawn = fr::ChoosePrestigeCards(state, all, rejected, kSuitOnly);
    REQUIRE(redrawn);
    CHECK((*redrawn)[0] != 117);
    CheckRules(*redrawn);

    // Not offered any more.
    std::vector<int32_t> without109;

    for (const int32_t objective : all) {
        if (objective != 109)
            without109.push_back(objective);
    }

    const auto withoutCards = fr::ChoosePrestigeCards(state, without109, {}, kSuitOnly);
    REQUIRE(withoutCards);
    CHECK(std::find(withoutCards->begin(), withoutCards->end(), 109) == withoutCards->end());

    // Invalid kept cards (a duplicate, an excluded one, two of a category) are never shown.
    for (const std::array<int32_t, 3> bad :
         {std::array<int32_t, 3> {102, 102, 117}, std::array<int32_t, 3> {115, 102, 117},
          std::array<int32_t, 3> {101, 116, 102}, std::array<int32_t, 3> {117, 118, 102}}) {
        state.cards = bad;
        const auto cards = fr::ChoosePrestigeCards(state, all, {}, kSuitOnly);
        REQUIRE(cards);
        CHECK(*cards != bad);
        CheckRules(*cards);
    }
}

TEST_CASE("prestige cards: a draw with rejected cards never gives a card what its picker rejected") {
    const std::vector<int32_t> all = AllObjectives();

    // Game data, Picker1: card A shows only Silent Assassin and Timed objectives.
    fr::PrestigeRejected rejected {};

    for (const fr::PrestigeChoice& choice : fr::kPrestigeChoices) {
        if (choice.category != fr::PrestigeCategory::SilentAssassin && choice.category != fr::PrestigeCategory::Timed)
            rejected[0].push_back(choice.objective);
    }

    for (uint32_t counter = 0; counter < 300; ++counter) {
        const auto cards = fr::DrawPrestigeCards(216926673, counter, all, rejected, kSuitOnly);
        REQUIRE(cards);
        CheckRules(*cards);
        const fr::PrestigeCategory category = fr::PrestigeChoiceByObjective((*cards)[0])->category;
        CHECK((category == fr::PrestigeCategory::SilentAssassin || category == fr::PrestigeCategory::Timed));
        CHECK(fr::DrawPrestigeCards(216926673, counter, all, rejected, kSuitOnly) == cards);
    }

    // Nothing rejected: the same draw as without the argument.
    for (uint32_t counter = 0; counter < 200; ++counter)
        CHECK(fr::DrawPrestigeCards(3, counter, all, {}) == fr::DrawPrestigeCards(3, counter, all));

    // Everything rejected for one card: nothing to draw.
    fr::PrestigeRejected everything {};
    everything[2] = all;
    CHECK_FALSE(fr::DrawPrestigeCards(3, 0, all, everything));
}

TEST_CASE("prestige cards: what a card shows is what a take assigns") {
    // A forced card the picker would not show (game data: forced 109, shown 132).
    CHECK(fr::PrestigeCardRejected(109, 132));
    CHECK_FALSE(fr::PrestigeCardRejected(109, 109));
    CHECK_FALSE(fr::PrestigeCardRejected(std::nullopt, 132));
    CHECK_FALSE(fr::PrestigeCardRejected(109, std::nullopt));

    // Game data: card B showed 121 (then 118) and its Poll emitted 102 (Melee
    // Kill - Epic) both times: the take sends what the card shows.
    CHECK(fr::PrestigeTakeCorrection(121, 102) == 121);
    CHECK(fr::PrestigeTakeCorrection(118, 102) == 118);
    CHECK_FALSE(fr::PrestigeTakeCorrection(109, 109));
    CHECK_FALSE(fr::PrestigeTakeCorrection(std::nullopt, 102)); // nothing seen on the card: left
    CHECK_FALSE(fr::PrestigeTakeCorrection(0, 102));

    // Invariant: after the correction the assigned objective equals the shown one whenever it is known.
    for (int32_t shown = 101; shown <= 136; ++shown) {
        for (int32_t emitted = 101; emitted <= 136; ++emitted)
            CHECK(fr::PrestigeTakeCorrection(shown, emitted).value_or(emitted) == shown);
    }
}

TEST_CASE("prestige cards: pick state text round-trips and rejects bad text") {
    for (const fr::PrestigePickState& state :
         {fr::PrestigePickState {}, fr::PrestigePickState {-123, 7, true, std::nullopt},
          fr::PrestigePickState {2147483647, 0, false, std::nullopt},
          fr::PrestigePickState {216926673, 9, true, std::array<int32_t, 3> {101, 118, 123}},
          fr::PrestigePickState {-731135754, 4, false, std::array<int32_t, 3> {126, 131, 135}}}) {
        CHECK(fr::ParsePrestigePickState(fr::FormatPrestigePickState(state)) == state);
    }

    CHECK(fr::FormatPrestigePickState({-5, 2, true, std::nullopt}) == "-5 2 1");
    CHECK(fr::FormatPrestigePickState({-5, 2, true, std::array<int32_t, 3> {134, 109, 117}}) == "-5 2 1 134 109 117");
    CHECK(fr::ParsePrestigePickState("  12\t3 0 ") == fr::PrestigePickState {12, 3, false, std::nullopt});
    CHECK(fr::ParsePrestigePickState("12 3 1 101 118 123") ==
          fr::PrestigePickState {12, 3, true, std::array<int32_t, 3> {101, 118, 123}});
    CHECK_FALSE(fr::ParsePrestigePickState(""));
    CHECK_FALSE(fr::ParsePrestigePickState("12 3"));
    CHECK_FALSE(fr::ParsePrestigePickState("12 3 2"));
    CHECK_FALSE(fr::ParsePrestigePickState("12 -3 0"));
    CHECK_FALSE(fr::ParsePrestigePickState("x 3 0"));
    CHECK_FALSE(fr::ParsePrestigePickState("12 3 0 9"));
    CHECK_FALSE(fr::ParsePrestigePickState("12 3 0 101 118"));
    CHECK_FALSE(fr::ParsePrestigePickState("12 3 0 101 118 99"));
    CHECK_FALSE(fr::ParsePrestigePickState("12 3 0 101 118 x"));
}

TEST_CASE("PrestigeChoiceInChain: the first choice entry in the owner chain") {
    // The element itself is a choice entry.
    {
        const std::array<uint64_t, 2> chain {0x9b97127ea6e1ae87ull, 0xd7ebe074ac4b64a3ull};
        const auto found = fr::PrestigeChoiceInChain(chain);
        REQUIRE(found);
        CHECK(found->choice->objective == 101);
        CHECK(found->depth == 0);
    }
    // The element is the entry's exposed RandomSelectorEntityChoice: its owner is the entry.
    {
        const std::array<uint64_t, 3> chain {0x1234ull, 0x3b02668960a3a4f8ull, 0x45df1f848528bca7ull};
        const auto found = fr::PrestigeChoiceInChain(chain);
        REQUIRE(found);
        CHECK(found->choice->objective == 103);
        CHECK(found->depth == 1);
    }
    // Deeper still.
    {
        const std::array<uint64_t, 4> chain {0x1ull, 0x2ull, 0x51607fd0a9b00a19ull, 0x8b754413bc7f64e2ull};
        const auto found = fr::PrestigeChoiceInChain(chain);
        REQUIRE(found);
        CHECK(found->choice->objective == 124);
        CHECK(found->depth == 2);
    }
    // A 0 ends the chain: ids after it are not looked at.
    {
        const std::array<uint64_t, 3> chain {0x1ull, 0x0ull, 0x9b97127ea6e1ae87ull};
        CHECK_FALSE(fr::PrestigeChoiceInChain(chain));
    }
    CHECK_FALSE(fr::PrestigeChoiceInChain(std::span<const uint64_t>()));
    const std::array<uint64_t, 2> none {0x1ull, 0xd7ebe074ac4b64a3ull};
    CHECK_FALSE(fr::PrestigeChoiceInChain(none));
}

TEST_CASE("PickerOfSelector: the RandomSelector under one of the pickers") {
    const std::array<uintptr_t, fr::kPrestigeCards> pickers {0x1000, 0x2000, 0x3000};
    CHECK(fr::PickerOfSelector(fr::kPrestigeSelectorId, 0x1000, pickers) == std::optional<size_t>(0));
    CHECK(fr::PickerOfSelector(fr::kPrestigeSelectorId, 0x3000, pickers) == std::optional<size_t>(2));
    // Another id under a picker (a choice entry), or the selector id elsewhere.
    CHECK_FALSE(fr::PickerOfSelector(0x9b97127ea6e1ae87ull, 0x1000, pickers));
    CHECK_FALSE(fr::PickerOfSelector(fr::kPrestigeSelectorId, 0x4000, pickers));
    CHECK_FALSE(fr::PickerOfSelector(fr::kPrestigeSelectorId, 0, pickers));
    // A picker not found (null) never matches a null parent.
    const std::array<uintptr_t, fr::kPrestigeCards> missing {0, 0x2000, 0};
    CHECK_FALSE(fr::PickerOfSelector(fr::kPrestigeSelectorId, 0, missing));
    CHECK(fr::PickerOfSelector(fr::kPrestigeSelectorId, 0x2000, missing) == std::optional<size_t>(1));
}

namespace {

fr::PrestigeSlot Slot(int32_t objective, float weight) {
    return fr::PrestigeSlot {objective, weight};
}

} // namespace

TEST_CASE("PrestigeObjectivesOffered: offered with a weight above 0 by every picker, in table order") {
    std::vector<std::vector<fr::PrestigeSlot>> pickers(3);
    // 134 listed first, 102 later: the result is in table order.
    for (auto& slots : pickers) {
        slots.push_back(Slot(134, 1.0f));
        slots.push_back(Slot(102, 1.0f));
        slots.push_back(Slot(105, 1.0f));
        slots.push_back(fr::PrestigeSlot {std::nullopt, 1.0f}); // not named: never offered
    }

    CHECK(fr::PrestigeObjectivesOffered(pickers) == std::vector<int32_t> {102, 105, 134});

    // Weight 0 in one picker only (as the game zeroes an unavailable choice): not offered.
    pickers[0][1].weight = 0.0f;
    CHECK(fr::PrestigeObjectivesOffered(pickers) == std::vector<int32_t> {105, 134});

    // Missing from one picker: not offered.
    pickers[2].erase(pickers[2].begin());
    CHECK(fr::PrestigeObjectivesOffered(pickers) == std::vector<int32_t> {105});

    // A duplicate element with a weight above 0 is enough.
    pickers[0].push_back(Slot(102, 2.0f));
    pickers[2].push_back(Slot(134, 0.5f));
    CHECK(fr::PrestigeObjectivesOffered(pickers) == std::vector<int32_t> {102, 105, 134});

    CHECK(fr::PrestigeObjectivesOffered(std::span<const std::vector<fr::PrestigeSlot>>()).empty());
}

TEST_CASE("ForcedPrestigeWeights: only the drawn objective keeps a weight; the array is never needed") {
    const std::vector<fr::PrestigeSlot> slots {
        Slot(132, 1.0f), Slot(102, 1.0f), Slot(105, 3.0f), fr::PrestigeSlot {std::nullopt, 1.0f}, Slot(102, 0.0f),
    };

    const auto forced = fr::ForcedPrestigeWeights(slots, 102);
    REQUIRE(forced);
    // Same length and order as the elements; drawn elements keep theirs (0 stays 0).
    CHECK(*forced == std::vector<float> {0.0f, 1.0f, 0.0f, 0.0f, 0.0f});

    const auto smg = fr::ForcedPrestigeWeights(slots, 105);
    REQUIRE(smg);
    CHECK(*smg == std::vector<float> {0.0f, 0.0f, 3.0f, 0.0f, 0.0f});

    // Not offered, or only with weight 0: the selector could not pick it.
    CHECK_FALSE(fr::ForcedPrestigeWeights(slots, 134));
    const std::vector<fr::PrestigeSlot> zero {Slot(102, 0.0f), Slot(105, 1.0f)};
    CHECK_FALSE(fr::ForcedPrestigeWeights(zero, 102));
    CHECK_FALSE(fr::ForcedPrestigeWeights(std::span<const fr::PrestigeSlot>(), 102));
}

TEST_CASE("ForcedPrestigeWeights: every drawn card leaves exactly one objective pickable") {
    std::vector<std::vector<fr::PrestigeSlot>> pickers(3);

    for (auto& slots : pickers) {
        for (const fr::PrestigeChoice& choice : fr::kPrestigeChoices)
            slots.push_back(Slot(choice.objective, 1.0f));
    }

    const std::vector<int32_t> offered = fr::PrestigeObjectivesOffered(pickers);
    const auto cards = fr::DrawPrestigeCards(228851961, 0, offered);
    REQUIRE(cards);

    for (size_t i = 0; i < fr::kPrestigeCards; ++i) {
        const auto forced = fr::ForcedPrestigeWeights(pickers[i], (*cards)[i]);
        REQUIRE(forced);
        std::set<int32_t> pickable;

        for (size_t k = 0; k < forced->size(); ++k) {
            if ((*forced)[k] > 0.0f)
                pickable.insert(*pickers[i][k].objective);
        }

        CHECK(pickable == std::set<int32_t> {(*cards)[i]});
    }
}

TEST_CASE("PrestigeGuardVerdict: done, wait, a failed pick, a timeout") {
    using G = fr::PrestigeGuard;
    std::array<fr::PrestigePickerProgress, fr::kPrestigeCards> p {};

    CHECK(fr::PrestigeGuardVerdict(p, 0.0, 1.0) == G::Wait);
    CHECK(fr::PrestigeGuardVerdict(p, 0.99, 1.0) == G::Wait);
    // Every element pointed at one choice: Picker1's selector signals OnPickFailed, nothing else comes.
    p[0].pickFailed = true;
    CHECK(fr::PrestigeGuardVerdict(p, 0.0, 1.0) == G::Failed);

    p = {};
    p[0].pickDone = true;
    CHECK(fr::PrestigeGuardVerdict(p, 0.5, 1.0) == G::Wait);
    // Picker 1 done but the chain stopped there: failed once the time is up.
    CHECK(fr::PrestigeGuardVerdict(p, 1.0, 1.0) == G::Failed);

    p[1].pickDone = true;
    p[2].pickDone = true;
    CHECK(fr::PrestigeGuardVerdict(p, 0.01, 1.0) == G::Done);
    CHECK(fr::PrestigeGuardVerdict(p, 5.0, 1.0) == G::Done);

    // A failure wins over done (the loop guard after OnPickDone).
    p[2].pickFailed = true;
    CHECK(fr::PrestigeGuardVerdict(p, 0.01, 1.0) == G::Failed);
}

TEST_CASE("prestige cards: Perfect Run is never drawn, even when every picker offers it") {
    // Game data: with 136 swapped into the pickers, its card shows no laptop
    // screen and taking it assigns nothing.
    const std::vector<int32_t> all = AllObjectives();
    const fr::PrestigeRejected nothing {};
    const fr::PrestigeChoice& perfectRun = *fr::PrestigeChoiceByObjective(136);
    CHECK(perfectRun.excluded != nullptr);
    CHECK_FALSE(fr::PrestigeChoiceDrawable(perfectRun));
    CHECK_FALSE(fr::PrestigeChoiceDrawable(perfectRun, {}));

    for (uint32_t counter = 0; counter < 3000; ++counter) {
        const auto cards = fr::DrawPrestigeCards(77, counter, all, nothing, {});
        REQUIRE(cards);
        CHECK(std::find(cards->begin(), cards->end(), 136) == cards->end());
    }

    // 136 cannot fill a card.
    CHECK_FALSE(fr::DrawPrestigeCards(5, 0, std::vector<int32_t> {101, 117, 136}, nothing, {}));

    // Kept cards holding 136: drawn again without it.
    const std::array<int32_t, 3> kept {136, 102, 117};
    const fr::PrestigePickState state {7, 2, false, kept};
    const auto redrawn = fr::ChoosePrestigeCards(state, all, nothing);
    REQUIRE(redrawn);
    CHECK(*redrawn != kept);
    CHECK(std::find(redrawn->begin(), redrawn->end(), 136) == redrawn->end());
    CHECK(redrawn == fr::DrawPrestigeCards(7, 2, all, nothing));
}

TEST_CASE("PrestigeRedrawPath: a new pick only through the game's reset") {
    using R = fr::PrestigeRedraw;
    // Game data: re-picks through SignalFork_Void_04 .In alone moved card B's
    // laptop screen to 103 while its text and its take stayed on 134.
    CHECK(fr::PrestigeRedrawPath(true, 0, 16) == R::ThroughReset);
    CHECK(fr::PrestigeRedrawPath(true, 15, 16) == R::ThroughReset);
    // The cap: the cards stay as shown (text, screen and take agree).
    CHECK(fr::PrestigeRedrawPath(true, 16, 16) == R::Keep);
    CHECK(fr::PrestigeRedrawPath(true, 17, 16) == R::Keep);
    // No reset fork: no re-pick at all (never SignalFork_Void_04 .In alone).
    CHECK(fr::PrestigeRedrawPath(false, 0, 16) == R::Keep);
}

TEST_CASE("prestige cards: prestige_exclude's ids are never drawn; an empty one lets 115 in") {
    const std::vector<int32_t> all = AllObjectives();
    const fr::PrestigeRejected nothing {};
    const std::set<int32_t> mine {102, 109, 117};
    std::set<int32_t> seen;

    for (uint32_t counter = 0; counter < 2000; ++counter) {
        const auto cards = fr::DrawPrestigeCards(77, counter, all, nothing, mine);
        REQUIRE(cards);

        for (const int32_t objective : *cards) {
            CHECK_FALSE(mine.contains(objective));
            seen.insert(objective);
        }

        // Kept cards holding an excluded one are drawn again.
        const fr::PrestigePickState kept {77, counter, false, std::array<int32_t, 3> {102, 101, 121}};
        const auto redrawn = fr::ChoosePrestigeCards(kept, all, nothing, mine);
        REQUIRE(redrawn);
        CHECK(std::find(redrawn->begin(), redrawn->end(), 102) == redrawn->end());
    }

    CHECK(seen.contains(115));
    CHECK(seen.contains(101));
    CHECK_FALSE(seen.contains(126)); // the table's exclusions stay

    // The default argument is prestige_exclude's default.
    for (uint32_t counter = 0; counter < 100; ++counter)
        CHECK(fr::DrawPrestigeCards(5, counter, all, nothing, fr::DefaultPrestigeExclude()) ==
              fr::DrawPrestigeCards(5, counter, all));
}

TEST_CASE("prestige cards: the never-pick options and the guard") {
    const auto options = fr::PrestigeExcludeOptions();
    const std::set<int32_t> listed(options.begin(), options.end());
    CHECK(listed.size() == options.size());
    CHECK(listed.contains(115));
    CHECK(listed.contains(134));

    // Never offered by a picker or excluded by the table (136 Perfect Run among them): not listed.
    for (const int32_t n : {113, 114, 124, 126, 127, 128, 129, 130, 131, 132, 133, 135, 136})
        CHECK_FALSE(listed.contains(n));

    CHECK(fr::PrestigeExcludeLeavesEnough(fr::DefaultPrestigeExclude()));
    CHECK(fr::PrestigeExcludeLeavesEnough({}));

    // Everything but one per category: three cards still fit.
    std::set<int32_t> allBut(listed);
    allBut.erase(101);
    allBut.erase(117);
    allBut.erase(121);
    CHECK(fr::PrestigeExcludeLeavesEnough(allBut));

    // Two Silent Assassins and a Timed one: two cards only.
    std::set<int32_t> sameCategory(listed);
    sameCategory.erase(101);
    sameCategory.erase(116);
    sameCategory.erase(117);
    CHECK_FALSE(fr::PrestigeExcludeLeavesEnough(sameCategory));

    // Three of no category.
    std::set<int32_t> plain(listed);
    plain.erase(102);
    plain.erase(103);
    plain.erase(134);
    // Card A takes only a Silent Assassin or Timed objective: three of no category are not enough.
    CHECK_FALSE(fr::PrestigeExcludeLeavesEnough(plain));
    plain.erase(119);
    CHECK(fr::PrestigeExcludeLeavesEnough(plain));
    CHECK_FALSE(fr::PrestigeExcludeLeavesEnough(listed));

    // A list with 101-112, 115-122 never picked (123, 125 and 134 left): no card A.
    std::set<int32_t> bat(listed);
    for (const int32_t n : {123, 125, 134})
        bat.erase(n);
    CHECK_FALSE(fr::PrestigeExcludeLeavesEnough(bat));
    bat.erase(118);
    CHECK(fr::PrestigeExcludeLeavesEnough(bat));
}

TEST_CASE("PrestigeCardAccepts: card A only Silent Assassin or Timed; B and C anything") {
    for (const int32_t n : {101, 115, 116, 117, 118, 119, 120})
        CHECK(fr::PrestigeCardAccepts(0, n));

    // Each one Picker1 shows another objective for.
    for (const int32_t n : {103, 104, 105, 106, 109, 112, 123, 125, 134})
        CHECK_FALSE(fr::PrestigeCardAccepts(0, n));

    for (const fr::PrestigeChoice& choice : fr::kPrestigeChoices) {
        CHECK(fr::PrestigeCardAccepts(1, choice.objective));
        CHECK(fr::PrestigeCardAccepts(2, choice.objective));
    }

    CHECK_FALSE(fr::PrestigeCardAccepts(3, 101));
    CHECK_FALSE(fr::PrestigeCardAccepts(0, 99));
}

TEST_CASE("prestige cards: every placement of the allowed objectives is tried") {
    // What the pickers offer in game: every never-pick option (not 113, 114, 124).
    const auto options = fr::PrestigeExcludeOptions();
    const std::vector<int32_t> all(options.begin(), options.end());
    const fr::PrestigeRejected nothing {};

    // Allowed: 125, 134 and 117. Only 117 fits card A, whatever the shuffle puts first.
    std::set<int32_t> excluded;
    for (const int32_t n : fr::PrestigeExcludeOptions())
        excluded.insert(n);
    for (const int32_t n : {117, 125, 134})
        excluded.erase(n);

    std::set<std::array<int32_t, 3>> seen;

    for (uint32_t counter = 0; counter < 200; ++counter) {
        const auto cards = fr::DrawPrestigeCards(-731135754, counter, all, nothing, excluded);
        REQUIRE(cards);
        CHECK((*cards)[0] == 117);
        CHECK(std::set<int32_t> {(*cards)[1], (*cards)[2]} == std::set<int32_t> {125, 134});
        seen.insert(*cards);
        // Assign finds the same: nothing to fill.
        CHECK(fr::AssignPrestigeCards(-731135754, counter, all, nothing, excluded) == cards);
    }

    // Both orders of B and C turn up.
    CHECK(seen.size() == 2);

    // A rejection on card C moves the objective to card B instead of giving up.
    fr::PrestigeRejected rejected {};
    rejected[2].push_back(125);

    for (uint32_t counter = 0; counter < 50; ++counter) {
        const auto cards = fr::DrawPrestigeCards(-731135754, counter, all, rejected, excluded);
        REQUIRE(cards);
        CHECK(*cards == std::array<int32_t, 3> {117, 125, 134});
    }
}

TEST_CASE("prestige cards: a short list fills only the card it cannot fill, from prestige_exclude") {
    // What the pickers offer in game: every never-pick option (not 113, 114, 124).
    const auto options = fr::PrestigeExcludeOptions();
    const std::vector<int32_t> all(options.begin(), options.end());
    const fr::PrestigeRejected nothing {};

    // Everything but 123, 125 and 134 never picked. Card A's picker takes none
    // of them, so the game's own cards come back (117, 134, 101).
    std::set<int32_t> excluded;
    for (int32_t n = 101; n <= 112; ++n)
        excluded.insert(n);
    for (int32_t n = 115; n <= 122; ++n)
        excluded.insert(n);

    std::set<int32_t> cardA;

    for (uint32_t counter = 0; counter < 300; ++counter) {
        CHECK_FALSE(fr::DrawPrestigeCards(-731135754, counter, all, nothing, excluded));
        const auto cards = fr::AssignPrestigeCards(-731135754, counter, all, nothing, excluded);
        REQUIRE(cards);
        CheckRulesExcept115(*cards);
        // One card from outside the list: card A, a Silent Assassin or Timed objective.
        CHECK(fr::PrestigeCardsOutside(*cards, excluded) == 1);
        CHECK(excluded.contains((*cards)[0]));
        CHECK(fr::PrestigeCardAccepts(0, (*cards)[0]));
        cardA.insert((*cards)[0]);
        // B and C are two of the player's: 125 and one of 123 and 134 (or 123 and 134).
        CHECK_FALSE(excluded.contains((*cards)[1]));
        CHECK_FALSE(excluded.contains((*cards)[2]));
        // Deterministic.
        CHECK(fr::AssignPrestigeCards(-731135754, counter, all, nothing, excluded) == cards);
    }

    // The fill varies with the counter.
    CHECK(cardA.size() >= 3);

    // The pick state the player had (123 125 134 kept): not shown as is, the
    // new cards keep two of the list.
    const fr::PrestigePickState state {-731135754, 2, false, std::array<int32_t, 3> {123, 125, 134}};
    const auto chosen = fr::ChoosePrestigeCards(state, all, nothing, excluded);
    REQUIRE(chosen);
    CHECK(fr::PrestigeCardsOutside(*chosen, excluded) == 1);
    CHECK(fr::PrestigeCardAccepts(0, (*chosen)[0]));

    // Cards already holding one fill are kept (the laptop opened again)...
    const fr::PrestigePickState again {-731135754, 2, false, *chosen};
    CHECK(fr::ChoosePrestigeCards(again, all, nothing, excluded) == chosen);
    // ...but not once the list allows a card A: then no fill is needed.
    std::set<int32_t> withTimed(excluded);
    withTimed.erase(118);
    const auto better = fr::ChoosePrestigeCards(again, all, nothing, withTimed);
    REQUIRE(better);
    CHECK(fr::PrestigeCardsOutside(*better, withTimed) == 0);
    CHECK((*better)[0] == 118);

    // Fewer than three on the list: two fills, still never a showdown objective (regular pick) or 136.
    std::set<int32_t> onlyBat;
    for (const int32_t n : fr::PrestigeExcludeOptions())
        if (n != 125)
            onlyBat.insert(n);

    for (uint32_t counter = 0; counter < 100; ++counter) {
        const auto cards = fr::AssignPrestigeCards(5, counter, all, nothing, onlyBat);
        REQUIRE(cards);
        CheckRulesExcept115(*cards);
        CHECK(fr::PrestigeCardsOutside(*cards, onlyBat) == 2);
        CHECK(std::find(cards->begin(), cards->end(), 125) != cards->end());
    }

    // Everything in the list rejected for card A this visit: card A is filled, the rest stay the player's.
    std::set<int32_t> withTwoTimed(excluded);
    withTwoTimed.erase(117);
    fr::PrestigeRejected rejected {};
    rejected[0].push_back(117);
    const auto filled = fr::AssignPrestigeCards(-731135754, 0, all, rejected, withTwoTimed);
    REQUIRE(filled);
    CHECK((*filled)[0] != 117);
    CHECK(fr::PrestigeCardsOutside(*filled, withTwoTimed) == 1);

    // Nothing available at all: nothing.
    CHECK_FALSE(fr::AssignPrestigeCards(5, 0, std::vector<int32_t> {}, nothing, excluded));
    // Only objectives the table excludes: nothing (never a showdown objective (regular pick) or 136).
    CHECK_FALSE(fr::AssignPrestigeCards(5, 0, std::vector<int32_t> {126, 127, 128, 136}, nothing, {}));
}

TEST_CASE("prestige cards: a regular draw is unchanged by the showdown pool") {
    // Values computed before the showdown pool existed.
    const std::vector<int32_t> all = AllObjectives();
    const auto drawn = fr::DrawPrestigeCards(-731135754, 7, all);
    REQUIRE(drawn);
    CHECK(*drawn == std::array<int32_t, 3> {101, 106, 111});
    const auto chosen = fr::ChoosePrestigeCards({5, 3, false, std::nullopt}, all, {}, fr::DefaultPrestigeExclude());
    REQUIRE(chosen);
    CHECK(*chosen == std::array<int32_t, 3> {101, 122, 106});
}

namespace {

constexpr std::array<int32_t, 4> kShowdownSeeds {5, -731135754, 1, 99999};
const std::set<int32_t> kShowdownIds {126, 127, 128, 129, 130, 131, 132, 133, 135};
// What card A takes in a regular pick (Silent Assassin, Timed): also a showdown pick's card A.
const std::set<int32_t> kRegularCardA {101, 115, 116, 117, 118, 119, 120};

bool IsShowdown(int32_t objective) {
    const fr::PrestigeChoice* choice = fr::PrestigeChoiceByObjective(objective);
    return choice && fr::PrestigePoolOf(*choice) == fr::PrestigePool::Showdown;
}

// A showdown pick's exclusions: showdown_prestige_exclude and (for card A's
// regular objectives) prestige_exclude.
std::optional<std::array<int32_t, 3>> ShowdownDraw(int32_t seed, uint32_t counter,
                                                   const std::set<int32_t>& showdown = {},
                                                   const std::set<int32_t>& regular = fr::DefaultPrestigeExclude()) {
    return fr::DrawPrestigeCards(seed, counter, AllObjectives(), {}, fr::ShowdownPickExclude(regular, showdown),
                                 fr::PrestigePool::Showdown);
}

// Card A's candidates: 126 unless showdown_prestige_exclude has it, the
// regular Silent Assassin and Timed objectives prestige_exclude leaves.
std::set<int32_t> CardACandidates(const std::set<int32_t>& showdown, const std::set<int32_t>& regular) {
    std::set<int32_t> out;

    if (!showdown.contains(126))
        out.insert(126);

    for (const int32_t n : kRegularCardA) {
        if (!regular.contains(n))
            out.insert(n);
    }

    return out;
}

} // namespace

TEST_CASE("PrestigePoolOf: every row") {
    for (const fr::PrestigeChoice& choice : fr::kPrestigeChoices) {
        const auto pool = fr::PrestigePoolOf(choice);

        if (kShowdownIds.contains(choice.objective))
            CHECK_MESSAGE(pool == fr::PrestigePool::Showdown, choice.objective);
        else if (choice.objective == 124 || choice.objective == 136)
            CHECK_FALSE_MESSAGE(pool.has_value(), choice.objective);
        else
            CHECK_MESSAGE(pool == fr::PrestigePool::Regular, choice.objective);
    }
}

TEST_CASE("ShowdownPickExclude: card A's regular objectives from prestige_exclude, the showdown pool from its own") {
    // prestige_exclude's other entries (102, 121...) never matter to a showdown pick.
    CHECK(fr::ShowdownPickExclude(fr::DefaultPrestigeExclude(), {}) == fr::DefaultPrestigeExclude());
    CHECK(fr::ShowdownPickExclude({101, 102, 117, 121}, {126, 128}) == std::set<int32_t> {101, 117, 126, 128});
    // An entry of the wrong list is not taken from it.
    CHECK(fr::ShowdownPickExclude({128}, {101}).empty());
}

TEST_CASE("prestige cards: showdown draws") {
    for (const int32_t seed : kShowdownSeeds) {
        for (uint32_t counter = 0; counter < 300; ++counter) {
            const auto cards = ShowdownDraw(seed, counter);
            REQUIRE(cards);
            // No showdown exclusions, default prestige_exclude: 126, 101 or 116 (that default leaves 115 out).
            CHECK(std::set<int32_t> {126, 101, 116}.contains((*cards)[0]));
            CHECK((*cards)[1] != (*cards)[2]);

            for (size_t i = 1; i < 3; ++i) {
                CHECK(IsShowdown((*cards)[i]));
                CHECK((*cards)[i] != 126);
                CHECK_FALSE(kRegularCardA.contains((*cards)[i]));
            }

            for (const int32_t objective : *cards) {
                CHECK(objective != 124);
                CHECK(objective != 136);
            }
        }
    }
}

TEST_CASE("prestige cards: showdown card A comes from 126 and the regular card A objectives") {
    const std::vector<std::pair<std::set<int32_t>, std::set<int32_t>>> lists {
        {{}, fr::DefaultPrestigeExclude()},        {{}, {}},
        {{126}, fr::DefaultPrestigeExclude()},     {{126}, {}},
        {{}, {101, 115, 116, 117, 118, 119, 120}}, {{126, 127}, {101, 115, 117, 118, 119, 120}},
        {{126}, {101, 115, 116, 117, 118}},        {{128, 131}, {116}},
    };

    for (const auto& [showdown, regular] : lists) {
        const std::set<int32_t> candidates = CardACandidates(showdown, regular);
        std::set<int32_t> seenA;

        for (const int32_t seed : kShowdownSeeds) {
            for (uint32_t counter = 0; counter < 200; ++counter) {
                const auto cards = ShowdownDraw(seed, counter, showdown, regular);
                REQUIRE(cards);
                CHECK(candidates.contains((*cards)[0]));
                seenA.insert((*cards)[0]);

                for (size_t i = 1; i < 3; ++i) {
                    CHECK(IsShowdown((*cards)[i]));
                    CHECK((*cards)[i] != 126);
                    CHECK_FALSE(showdown.contains((*cards)[i]));
                }
            }
        }

        // Every candidate comes up on card A.
        CHECK(seenA == candidates);
    }

    // 126 excluded: card A is a regular one prestige_exclude leaves (by default 101 or 116).
    for (uint32_t counter = 0; counter < 100; ++counter) {
        const auto cards = ShowdownDraw(5, counter, {126});
        REQUIRE(cards);
        CHECK(((*cards)[0] == 101 || (*cards)[0] == 116));
    }

    // A candidate no picker offers with a weight above 0 is never drawn.
    std::vector<int32_t> without126;

    for (const int32_t n : AllObjectives()) {
        if (n != 126 && n != 116)
            without126.push_back(n);
    }

    for (uint32_t counter = 0; counter < 100; ++counter) {
        const auto cards =
            fr::DrawPrestigeCards(5, counter, without126, {}, fr::ShowdownPickExclude(fr::DefaultPrestigeExclude(), {}),
                                  fr::PrestigePool::Showdown);
        REQUIRE(cards);
        CHECK((*cards)[0] == 101);
    }
}

TEST_CASE("prestige cards: every showdown objective but 126 comes up on B and C") {
    std::array<std::set<int32_t>, 3> seen;

    for (const int32_t seed : kShowdownSeeds) {
        for (uint32_t counter = 0; counter < 300; ++counter) {
            const auto cards = ShowdownDraw(seed, counter);
            REQUIRE(cards);

            for (size_t i = 0; i < 3; ++i)
                seen[i].insert((*cards)[i]);
        }
    }

    for (const int32_t n : {127, 128, 129, 130, 131, 132, 133, 135}) {
        CHECK_MESSAGE(seen[1].contains(n), n);
        CHECK_MESSAGE(seen[2].contains(n), n);
    }
}

TEST_CASE("prestige cards: showdown and regular draws are independent") {
    const std::vector<int32_t> all = AllObjectives();
    // The regular draw for this seed and counter is still the pinned one.
    CHECK(fr::DrawPrestigeCards(-731135754, 7, all) == std::array<int32_t, 3> {101, 106, 111});
    CHECK(fr::DrawPrestigeCards(-731135754, 7, all, {}, fr::DefaultPrestigeExclude(), fr::PrestigePool::Regular) ==
          std::array<int32_t, 3> {101, 106, 111});

    std::set<std::array<int32_t, 3>> showdown;

    for (uint32_t counter = 0; counter < 20; ++counter)
        showdown.insert(*ShowdownDraw(-731135754, counter));

    CHECK(showdown.size() > 1);
}

TEST_CASE("prestige cards: kept cards stay in their pool") {
    const std::vector<int32_t> all = AllObjectives();
    const fr::PrestigeRejected nothing {};
    using P = fr::PrestigePool;
    const std::set<int32_t> showdownExclude = fr::ShowdownPickExclude(fr::DefaultPrestigeExclude(), {});

    // Kept regular cards: a showdown pick draws afresh.
    const fr::PrestigePickState regular {7, 2, false, std::array<int32_t, 3> {117, 109, 134}};
    CHECK(fr::ChoosePrestigeCards(regular, all, nothing, showdownExclude, P::Showdown) == ShowdownDraw(7, 2));
    // ...also with a Silent Assassin objective on card A: B and C are regular.
    const fr::PrestigePickState regularSa {7, 2, false, std::array<int32_t, 3> {101, 109, 134}};
    CHECK(fr::ChoosePrestigeCards(regularSa, all, nothing, showdownExclude, P::Showdown) == ShowdownDraw(7, 2));

    // Kept showdown cards: a regular pick draws afresh.
    const fr::PrestigePickState showdown {7, 2, false, std::array<int32_t, 3> {126, 128, 132}};
    CHECK(fr::ChoosePrestigeCards(showdown, all, nothing, fr::DefaultPrestigeExclude(), P::Regular) ==
          fr::DrawPrestigeCards(7, 2, all));

    // ...and a showdown pick keeps them, with a Silent Assassin card A too.
    CHECK(fr::ChoosePrestigeCards(showdown, all, nothing, showdownExclude, P::Showdown) == showdown.cards);
    const fr::PrestigePickState showdownSa {7, 2, false, std::array<int32_t, 3> {116, 128, 132}};
    CHECK(fr::ChoosePrestigeCards(showdownSa, all, nothing, showdownExclude, P::Showdown) == showdownSa.cards);
}

TEST_CASE("prestige cards: a regular pick never returns a showdown objective") {
    const std::vector<int32_t> all = AllObjectives();
    const std::array<std::array<int32_t, 3>, 3> kept {
        std::array<int32_t, 3> {126, 128, 132},
        std::array<int32_t, 3> {117, 109, 134},
        std::array<int32_t, 3> {101, 128, 104},
    };

    for (const int32_t seed : kShowdownSeeds) {
        for (uint32_t counter = 0; counter < 300; ++counter) {
            for (const auto& cards : kept) {
                const fr::PrestigePickState state {seed, counter, false, cards};
                const auto chosen =
                    fr::ChoosePrestigeCards(state, all, {}, fr::DefaultPrestigeExclude(), fr::PrestigePool::Regular);
                REQUIRE(chosen);

                for (const int32_t objective : *chosen)
                    CHECK_FALSE(IsShowdown(objective));
            }
        }
    }
}

TEST_CASE("prestige cards: showdown_prestige_exclude") {
    const std::vector<int32_t> all = AllObjectives();
    const fr::PrestigeRejected nothing {};
    using P = fr::PrestigePool;
    const auto pick = [](const std::set<int32_t>& showdown,
                         const std::set<int32_t>& regular = fr::DefaultPrestigeExclude()) {
        return fr::ShowdownPickExclude(regular, showdown);
    };

    // Excluded ids are never drawn.
    const std::set<int32_t> mine {128, 131, 135};

    for (uint32_t counter = 0; counter < 300; ++counter) {
        const auto cards = ShowdownDraw(5, counter, mine);
        REQUIRE(cards);

        for (const int32_t objective : *cards)
            CHECK_FALSE(mine.contains(objective));
    }

    // Six of the eight others excluded: still drawn, without fills.
    const std::set<int32_t> six {127, 128, 129, 130, 131, 132};

    for (uint32_t counter = 0; counter < 100; ++counter) {
        const auto cards = ShowdownDraw(5, counter, six);
        REQUIRE(cards);
        CHECK(std::set<int32_t> {126, 101, 116}.contains((*cards)[0]));
        CHECK(std::set<int32_t> {(*cards)[1], (*cards)[2]} == std::set<int32_t> {133, 135});
        CHECK(fr::AssignPrestigeCards(5, counter, all, nothing, pick(six), P::Showdown) == cards);
    }

    // Seven: no draw; the fill takes one card from the list.
    const std::set<int32_t> seven {127, 128, 129, 130, 131, 132, 133};
    CHECK_FALSE(ShowdownDraw(5, 0, seven));
    const auto filled = fr::AssignPrestigeCards(5, 0, all, nothing, pick(seven), P::Showdown);
    REQUIRE(filled);
    CHECK(fr::PrestigeCardsOutside(*filled, pick(seven)) == 1);
    CHECK(std::set<int32_t> {126, 101, 116}.contains((*filled)[0]));

    for (size_t i = 1; i < 3; ++i)
        CHECK(IsShowdown((*filled)[i]));

    // 126 excluded and every regular card A objective in prestige_exclude: no draw; the fill puts one of them
    // on card A.
    const std::set<int32_t> allSa = kRegularCardA;
    CHECK_FALSE(ShowdownDraw(5, 0, {126}, allSa));
    const auto noA = fr::AssignPrestigeCards(5, 0, all, nothing, pick({126}, allSa), P::Showdown);
    REQUIRE(noA);
    CHECK((kRegularCardA.contains((*noA)[0]) || (*noA)[0] == 126));
    CHECK(fr::PrestigeCardsOutside(*noA, pick({126}, allSa)) == 1);

    // The guard agrees with the draw.
    const auto options = fr::ShowdownPrestigeExcludeOptions();
    std::vector<int32_t> pickable(options.begin(), options.end());
    pickable.insert(pickable.end(), allSa.begin(), allSa.end());

    for (const std::set<int32_t>& regular : {fr::DefaultPrestigeExclude(), std::set<int32_t> {}, allSa}) {
        for (const std::set<int32_t>& ids : {std::set<int32_t> {}, std::set<int32_t> {126}, six, seven})
            CHECK(fr::ShowdownPrestigeExcludeLeavesEnough(ids, regular) ==
                  fr::DrawPrestigeCards(0, 0, pickable, {}, pick(ids, regular), P::Showdown).has_value());
    }

    CHECK(fr::ShowdownPrestigeExcludeLeavesEnough({}));
    CHECK(fr::ShowdownPrestigeExcludeLeavesEnough(six));
    CHECK_FALSE(fr::ShowdownPrestigeExcludeLeavesEnough(seven));
    // 126 can be checked while a regular card A objective stays...
    CHECK(fr::ShowdownPrestigeExcludeLeavesEnough({126}));
    CHECK(fr::ShowdownPrestigeExcludeLeavesEnough({126}, {101, 115}));
    CHECK(fr::ShowdownPrestigeExcludeLeavesEnough({126}, {101, 115, 116, 117, 118, 119}));
    CHECK(fr::ShowdownPrestigeExcludeLeavesEnough(six, {101, 115}));
    // ...but not when prestige_exclude leaves none.
    CHECK_FALSE(fr::ShowdownPrestigeExcludeLeavesEnough({126}, allSa));
    CHECK(fr::ShowdownPrestigeExcludeLeavesEnough({}, allSa));
    // Nine checked: never.
    CHECK_FALSE(fr::ShowdownPrestigeExcludeLeavesEnough(kShowdownIds, {}));
    // 126 and seven others: card A is fine, B and C are not.
    std::set<int32_t> eight = seven;
    eight.insert(126);
    CHECK_FALSE(fr::ShowdownPrestigeExcludeLeavesEnough(eight, {}));

    CHECK(std::vector<int32_t>(options.begin(), options.end()) ==
          std::vector<int32_t> {126, 127, 128, 129, 130, 131, 132, 133, 135});
}

TEST_CASE("PrestigeCardAccepts: showdown cards") {
    using P = fr::PrestigePool;

    for (const fr::PrestigeChoice& choice : fr::kPrestigeChoices) {
        const int32_t n = choice.objective;
        CHECK_MESSAGE(fr::PrestigeCardAccepts(0, n, P::Showdown) == (n == 126 || kRegularCardA.contains(n)), n);
        // The same regular objectives as a regular pick's card A.
        if (n != 126 && !kShowdownIds.contains(n))
            CHECK_MESSAGE(fr::PrestigeCardAccepts(0, n, P::Showdown) == fr::PrestigeCardAccepts(0, n, P::Regular), n);
        const bool bc = kShowdownIds.contains(n) && n != 126;
        CHECK_MESSAGE(fr::PrestigeCardAccepts(1, n, P::Showdown) == bc, n);
        CHECK_MESSAGE(fr::PrestigeCardAccepts(2, n, P::Showdown) == bc, n);
    }

    CHECK_FALSE(fr::PrestigeCardAccepts(3, 127, P::Showdown));
}

TEST_CASE("PrestigeNotDrawnReason") {
    using P = fr::PrestigePool;
    const auto reason = [](int32_t n, P pool, const std::set<int32_t>& excluded) {
        const char* text = fr::PrestigeNotDrawnReason(*fr::PrestigeChoiceByObjective(n), pool, excluded);
        return text ? std::optional<std::string_view>(text) : std::nullopt;
    };

    CHECK(reason(128, P::Regular, {}) == std::string_view(fr::kExcludedShowdown));
    CHECK(reason(126, P::Regular, {}) == std::string_view(fr::kExcludedShowdown));
    CHECK(reason(102, P::Showdown, {}) == std::string_view(fr::kExcludedRegular));
    CHECK(reason(121, P::Showdown, {}) == std::string_view(fr::kExcludedRegular));
    CHECK(reason(124, P::Regular, {}) == std::string_view(fr::kExcludedNotInGame));
    CHECK(reason(124, P::Showdown, {}) == std::string_view(fr::kExcludedNotInGame));
    CHECK(reason(136, P::Regular, {}) == std::string_view(fr::kExcludedPerfectRun));
    CHECK(reason(136, P::Showdown, {}) == std::string_view(fr::kExcludedPerfectRun));
    CHECK(reason(117, P::Regular, {117}) == std::string_view(fr::kExcludedSetting));
    CHECK(reason(128, P::Showdown, {128}) == std::string_view(fr::kExcludedShowdownSetting));
    CHECK(reason(126, P::Showdown, {126}) == std::string_view(fr::kExcludedShowdownSetting));
    // A regular card A objective in a showdown pick: drawable for card A, left out by prestige_exclude.
    CHECK(reason(115, P::Showdown, {115}) == std::string_view(fr::kExcludedSetting));
    CHECK(reason(117, P::Showdown, {117}) == std::string_view(fr::kExcludedSetting));
    CHECK_FALSE(reason(101, P::Showdown, {}));
    CHECK_FALSE(reason(117, P::Showdown, {}));
    CHECK_FALSE(reason(102, P::Regular, {}));
    CHECK_FALSE(reason(128, P::Showdown, {}));
    CHECK(fr::PrestigeChoiceDrawable(*fr::PrestigeChoiceByObjective(116), {}, P::Showdown));
    CHECK_FALSE(fr::PrestigeChoiceDrawable(*fr::PrestigeChoiceByObjective(115), {115}, P::Showdown));
    CHECK(fr::PrestigeChoiceDrawable(*fr::PrestigeChoiceByObjective(117), {}, P::Showdown));
    CHECK_FALSE(fr::PrestigeChoiceDrawable(*fr::PrestigeChoiceByObjective(102), {}, P::Showdown));
}

TEST_CASE("PrestigePickKindOf") {
    using K = fr::PrestigePickKind;
    const auto kind = [](std::optional<bool> unlocked, std::optional<bool> activate, std::optional<bool> active) {
        return fr::PrestigePickKindOf({unlocked, activate, active});
    };

    SUBCASE("all false: regular") {
        const fr::PrestigePickDecision d = kind(false, false, false);
        CHECK(d.kind == K::Regular);
        CHECK(d.why == "decided by VBB_ShowdownUnlocked, VBB_Activate_Showdown and Showdown_Active all false");
    }

    SUBCASE("VBB_Activate_Showdown and Showdown_Active true (the logged visit before a showdown): showdown") {
        const fr::PrestigePickDecision d = kind(false, true, true);
        CHECK(d.kind == K::Showdown);
        CHECK(d.why == "decided by VBB_Activate_Showdown, Showdown_Active true");
    }

    SUBCASE("either one alone: showdown") {
        CHECK(kind(false, true, false).kind == K::Showdown);
        CHECK(kind(false, true, false).why == "decided by VBB_Activate_Showdown true");
        CHECK(kind(false, false, true).kind == K::Showdown);
        CHECK(kind(false, false, true).why == "decided by Showdown_Active true");
    }

    SUBCASE("VBB_ShowdownUnlocked true: showdown") {
        CHECK(kind(true, false, false).kind == K::Showdown);
        CHECK(kind(true, false, false).why == "decided by VBB_ShowdownUnlocked true");
        CHECK(kind(true, true, true).kind == K::Showdown);
    }

    SUBCASE("a true flag decides even when another is not read") {
        CHECK(kind(std::nullopt, true, std::nullopt).kind == K::Showdown);
        CHECK(kind(true, std::nullopt, std::nullopt).kind == K::Showdown);
    }

    SUBCASE("not read and none true: unknown (drawn as regular)") {
        CHECK(kind(std::nullopt, std::nullopt, std::nullopt).kind == K::Unknown);
        CHECK(kind(std::nullopt, std::nullopt, std::nullopt).why ==
              "VBB_ShowdownUnlocked, VBB_Activate_Showdown, Showdown_Active not read and no showdown flag true");
        CHECK(kind(std::nullopt, false, false).kind == K::Unknown);
        CHECK(kind(false, std::nullopt, false).kind == K::Unknown);
        CHECK(kind(false, false, std::nullopt).why == "Showdown_Active not read and no showdown flag true");
    }
}

TEST_CASE("PrestigeNextMissionKind") {
    using K = fr::PrestigePickKind;
    // The flags of every logged visit below (VBB_ShowdownUnlocked false,
    // VBB_Activate_Showdown and Showdown_Active true).
    const fr::PrestigeShowdownFlags showdownFlags {false, true, true};
    const fr::PrestigeShowdownFlags regularFlags {false, false, false};
    const auto contains = [](const std::string& text, std::string_view part) {
        return text.find(part) != std::string::npos;
    };

    SUBCASE("quit to the menu with No Penalty at step 1, flags on: the same regular mission again") {
        // FreelancerRandomizer-20261130-005302.log: golden_mild_chess loaded at
        // CPD_CampaignStep 1, quit to the menu; the visit's step is still 1.
        const fr::PrestigePickDecision d =
            fr::PrestigeNextMissionKind({fr::PrestigeLastMission {-901159731, 1, false}, -901159731, 1, showdownFlags});
        CHECK(d.kind == K::Regular);
        CHECK(d.byCampaign);
        CHECK(contains(d.why, "decided by the campaign: CPD_CampaignStep 1"));
        CHECK(contains(d.why, "a regular mission"));
        // FreelancerRandomizer-20261129-142447.log: mild_bridge, step 1.
        CHECK(fr::PrestigeNextMissionKind(
                  {fr::PrestigeLastMission {-1452947728, 1, false}, -1452947728, 1, showdownFlags})
                  .kind == K::Regular);
    }

    SUBCASE("a real showdown: the step moved on, the flags decide") {
        // FreelancerRandomizer-20261129-232822.log: magpie_mild_whist loaded at
        // step 1 and finished; the visit before the Berlin showdown is at step 2.
        const fr::PrestigePickDecision d =
            fr::PrestigeNextMissionKind({fr::PrestigeLastMission {1536276297, 1, false}, 1536276297, 2, showdownFlags});
        CHECK(d.kind == K::Showdown);
        CHECK_FALSE(d.byCampaign);
        CHECK(d.why == "decided by the safehouse flags, VBB_Activate_Showdown, Showdown_Active true (the campaign step "
                       "can't tell: CPD_CampaignStep 2, the last mission (a regular mission) loaded at step 1: a new "
                       "step)");
        // The step moved on with all flags false: regular.
        CHECK(fr::PrestigeNextMissionKind({fr::PrestigeLastMission {1536276297, 0, false}, 1536276297, 1, regularFlags})
                  .kind == K::Regular);
    }

    SUBCASE("a showdown left without counting is a showdown again, whatever the flags") {
        const fr::PrestigePickDecision d =
            fr::PrestigeNextMissionKind({fr::PrestigeLastMission {1536276297, 2, true}, 1536276297, 2, regularFlags});
        CHECK(d.kind == K::Showdown);
        CHECK(d.byCampaign);
    }

    SUBCASE("plan unknown: the flags decide") {
        // No mission recorded (FreelancerRandomizer-20261130-000408.log line 929,
        // a session started at the showdown's step).
        const fr::PrestigePickDecision none = fr::PrestigeNextMissionKind({std::nullopt, 1536276297, 2, showdownFlags});
        CHECK(none.kind == K::Showdown);
        CHECK_FALSE(none.byCampaign);
        CHECK(contains(none.why, "no mission recorded"));

        const fr::PrestigePickDecision noStep =
            fr::PrestigeNextMissionKind({fr::PrestigeLastMission {7, 1, false}, 7, std::nullopt, showdownFlags});
        CHECK(noStep.kind == K::Showdown);
        CHECK(contains(noStep.why, "CPD_CampaignStep not known"));

        // Another campaign at the same step.
        const fr::PrestigePickDecision other =
            fr::PrestigeNextMissionKind({fr::PrestigeLastMission {7, 2, true}, 8, 2, regularFlags});
        CHECK(other.kind == K::Regular);
        CHECK_FALSE(other.byCampaign);
        CHECK(contains(other.why, "campaign seed 7, now 8"));

        // Unread flags with nothing recorded: unknown, drawn as regular.
        CHECK(fr::PrestigeNextMissionKind({std::nullopt, std::nullopt, std::nullopt, {}}).kind == K::Unknown);
    }

    SUBCASE("a seed not known on either side does not stop the campaign rule") {
        CHECK(fr::PrestigeNextMissionKind({fr::PrestigeLastMission {std::nullopt, 1, false}, 5, 1, showdownFlags})
                  .byCampaign);
        CHECK(fr::PrestigeNextMissionKind({fr::PrestigeLastMission {5, 1, false}, std::nullopt, 1, showdownFlags})
                  .byCampaign);
    }
}

TEST_CASE("PrestigeLastMission text") {
    using M = fr::PrestigeLastMission;

    for (const M& last : {M {-901159731, 1, false}, M {1536276297, 2, true}, M {std::nullopt, 0, false}})
        CHECK(fr::ParsePrestigeLastMission(fr::FormatPrestigeLastMission(last)) == last);

    CHECK(fr::FormatPrestigeLastMission(M {-901159731, 1, false}) == "-901159731 1 mild");
    CHECK(fr::FormatPrestigeLastMission(M {std::nullopt, 2, true}) == "- 2 hot");
    CHECK(fr::ParsePrestigeLastMission(" 12\t3  hot ") == M {12, 3, true});
    CHECK_FALSE(fr::ParsePrestigeLastMission(""));
    CHECK_FALSE(fr::ParsePrestigeLastMission("12 3"));
    CHECK_FALSE(fr::ParsePrestigeLastMission("12 3 warm"));
    CHECK_FALSE(fr::ParsePrestigeLastMission("12 -1 mild"));
    CHECK_FALSE(fr::ParsePrestigeLastMission("x 3 mild"));
    CHECK_FALSE(fr::ParsePrestigeLastMission("12 3 mild 4"));
}

TEST_CASE("prestige cards: only the mod's draws count against the pick state") {
    using L = fr::PrestigeLastDraw;

    for (const L last :
         {L::NoDraw, L::GameShowdownDoubt, L::GameGuard, L::GameAssert, L::GameNothingToDraw, L::GameSwitchedOff})
        CHECK_FALSE(fr::PrestigeModDrew(last));

    for (const L last : {L::Showdown, L::Regular, L::RegularUnknown})
        CHECK(fr::PrestigeModDrew(last));
}

TEST_CASE("PrestigeShowdownCheckText") {
    using L = fr::PrestigeLastDraw;
    const auto endsWith = [](const std::string& text, std::string_view tail) {
        return text.size() >= tail.size() && text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
    };

    CHECK(fr::PrestigeShowdownCheckText(L::Showdown, true) ==
          "the cards were drawn for a showdown; the mission is a showdown: MATCH");
    CHECK(endsWith(fr::PrestigeShowdownCheckText(L::Showdown, false), ": MISMATCH"));
    CHECK(endsWith(fr::PrestigeShowdownCheckText(L::Regular, false), ": MATCH"));
    CHECK(endsWith(fr::PrestigeShowdownCheckText(L::Regular, true), ": MISMATCH"));
    CHECK(fr::PrestigeShowdownCheckText(L::Regular, false, "the campaign step") ==
          "the cards were drawn for a regular mission (decided by the campaign step); the mission is a regular "
          "mission: MATCH");
    // Only the mod's draws name a rule.
    CHECK(fr::PrestigeShowdownCheckText(L::NoDraw, false, "the safehouse flags").find("decided by") ==
          std::string::npos);

    const std::string unknown = fr::PrestigeShowdownCheckText(L::RegularUnknown, true);
    CHECK(unknown.find("a regular mission (signal unknown)") != std::string::npos);
    CHECK(endsWith(unknown, ": MISMATCH"));

    const std::string doubt = fr::PrestigeShowdownCheckText(L::GameShowdownDoubt, false);
    CHECK(doubt.find("the game (showdown doubt)") != std::string::npos);
    CHECK(endsWith(doubt, ": MATCH"));

    const std::string none = fr::PrestigeShowdownCheckText(L::NoDraw, true);
    CHECK(none.find("the game (no draw)") != std::string::npos);
    CHECK(endsWith(none, ": MATCH"));

    for (const L last : {L::GameGuard, L::GameAssert, L::GameNothingToDraw, L::GameSwitchedOff}) {
        CHECK(endsWith(fr::PrestigeShowdownCheckText(last, true), ": MATCH"));
        CHECK(endsWith(fr::PrestigeShowdownCheckText(last, false), ": MATCH"));
    }
}
