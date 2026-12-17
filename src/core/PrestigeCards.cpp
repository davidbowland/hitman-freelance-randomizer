#include "PrestigeCards.h"

#include "Rng.h"

#include <algorithm>
#include <charconv>
#include <vector>

namespace fr {

const PrestigeChoice* PrestigeChoiceByObjective(int32_t objective) {
    for (const PrestigeChoice& choice : kPrestigeChoices) {
        if (choice.objective == objective)
            return &choice;
    }

    return nullptr;
}

const PrestigeChoice* PrestigeChoiceByEntry(uint64_t entryId) {
    for (const PrestigeChoice& choice : kPrestigeChoices) {
        if (choice.entryId == entryId)
            return &choice;
    }

    return nullptr;
}

std::optional<ChainChoice> PrestigeChoiceInChain(std::span<const uint64_t> p_Chain) {
    for (size_t i = 0; i < p_Chain.size() && p_Chain[i] != 0; ++i) {
        if (const PrestigeChoice* choice = PrestigeChoiceByEntry(p_Chain[i]))
            return ChainChoice {choice, i};
    }

    return std::nullopt;
}

std::optional<size_t> PickerOfSelector(uint64_t p_Id, uintptr_t p_Parent, std::span<const uintptr_t> p_Pickers) {
    if (p_Id != kPrestigeSelectorId || p_Parent == 0)
        return std::nullopt;

    for (size_t i = 0; i < p_Pickers.size(); ++i) {
        if (p_Pickers[i] == p_Parent)
            return i;
    }

    return std::nullopt;
}

const std::set<int32_t>& DefaultPrestigeExclude() {
    static const std::set<int32_t> s_Default {115, 117, 118, 119, 120};
    return s_Default;
}

std::optional<PrestigePool> PrestigePoolOf(const PrestigeChoice& p_Choice) {
    if (!p_Choice.excluded)
        return PrestigePool::Regular;

    if (std::string_view(p_Choice.excluded) == kExcludedShowdown)
        return PrestigePool::Showdown;

    return std::nullopt;
}

namespace {

// A regular objective a regular pick's card A takes (Silent Assassin or Timed): a showdown pick's card A takes it too.
bool RegularCardA(const PrestigeChoice& p_Choice) {
    return PrestigePoolOf(p_Choice) == PrestigePool::Regular &&
           (p_Choice.category == PrestigeCategory::SilentAssassin || p_Choice.category == PrestigeCategory::Timed);
}

} // namespace

bool PrestigeInPickPool(const PrestigeChoice& p_Choice, PrestigePool p_Pool) {
    const std::optional<PrestigePool> pool = PrestigePoolOf(p_Choice);

    if (pool == p_Pool)
        return true;

    return p_Pool == PrestigePool::Showdown && RegularCardA(p_Choice);
}

std::set<int32_t> ShowdownPickExclude(const std::set<int32_t>& p_Regular, const std::set<int32_t>& p_Showdown) {
    std::set<int32_t> out;

    for (const PrestigeChoice& choice : kPrestigeChoices) {
        const std::optional<PrestigePool> pool = PrestigePoolOf(choice);

        if ((pool == PrestigePool::Showdown && p_Showdown.contains(choice.objective)) ||
            (RegularCardA(choice) && p_Regular.contains(choice.objective)))
            out.insert(choice.objective);
    }

    return out;
}

bool PrestigeChoiceDrawable(const PrestigeChoice& p_Choice, const std::set<int32_t>& p_Excluded, PrestigePool p_Pool) {
    return PrestigeInPickPool(p_Choice, p_Pool) && !p_Excluded.contains(p_Choice.objective);
}

const char* PrestigeNotDrawnReason(const PrestigeChoice& p_Choice, PrestigePool p_Pool,
                                   const std::set<int32_t>& p_Excluded) {
    const std::optional<PrestigePool> pool = PrestigePoolOf(p_Choice);

    if (!pool)
        return p_Choice.excluded;

    if (!PrestigeInPickPool(p_Choice, p_Pool))
        return p_Pool == PrestigePool::Regular ? kExcludedShowdown : kExcludedRegular;

    // A regular card A objective in a showdown pick is left out by prestige_exclude.
    if (p_Excluded.contains(p_Choice.objective))
        return *pool == PrestigePool::Regular ? kExcludedSetting : kExcludedShowdownSetting;

    return nullptr;
}

namespace {

// No picker's m_Choices lists them.
constexpr std::array<int32_t, 3> kNeverOffered {113, 114, 124};

constexpr bool IsExcludeOption(const PrestigeChoice& choice) {
    return !choice.excluded &&
           std::find(kNeverOffered.begin(), kNeverOffered.end(), choice.objective) == kNeverOffered.end();
}

constexpr size_t CountExcludeOptions() {
    size_t n = 0;

    for (const PrestigeChoice& choice : kPrestigeChoices)
        n += IsExcludeOption(choice) ? 1 : 0;

    return n;
}

constexpr std::array<int32_t, CountExcludeOptions()> MakeExcludeOptions() {
    std::array<int32_t, CountExcludeOptions()> out {};
    size_t n = 0;

    for (const PrestigeChoice& choice : kPrestigeChoices) {
        if (IsExcludeOption(choice))
            out[n++] = choice.objective;
    }

    return out;
}

constexpr auto kExcludeOptions = MakeExcludeOptions();

// The table's showdown-only rows.
constexpr bool IsShowdownOption(const PrestigeChoice& choice) {
    return choice.excluded && std::string_view(choice.excluded) == kExcludedShowdown;
}

constexpr size_t CountShowdownOptions() {
    size_t n = 0;

    for (const PrestigeChoice& choice : kPrestigeChoices)
        n += IsShowdownOption(choice) ? 1 : 0;

    return n;
}

constexpr std::array<int32_t, CountShowdownOptions()> MakeShowdownOptions() {
    std::array<int32_t, CountShowdownOptions()> out {};
    size_t n = 0;

    for (const PrestigeChoice& choice : kPrestigeChoices) {
        if (IsShowdownOption(choice))
            out[n++] = choice.objective;
    }

    return out;
}

constexpr auto kShowdownOptions = MakeShowdownOptions();

} // namespace

std::span<const int32_t> PrestigeExcludeOptions() {
    return kExcludeOptions;
}

bool PrestigeExcludeLeavesEnough(const std::set<int32_t>& p_Excluded) {
    return DrawPrestigeCards(0, 0, kExcludeOptions, PrestigeRejected {}, p_Excluded).has_value();
}

std::span<const int32_t> ShowdownPrestigeExcludeOptions() {
    return kShowdownOptions;
}

bool ShowdownPrestigeExcludeLeavesEnough(const std::set<int32_t>& p_Excluded,
                                         const std::set<int32_t>& p_RegularExcluded) {
    std::vector<int32_t> pickable;

    for (const PrestigeChoice& choice : kPrestigeChoices) {
        if (PrestigeInPickPool(choice, PrestigePool::Showdown))
            pickable.push_back(choice.objective);
    }

    return DrawPrestigeCards(0, 0, pickable, PrestigeRejected {}, ShowdownPickExclude(p_RegularExcluded, p_Excluded),
                             PrestigePool::Showdown)
        .has_value();
}

std::string PrestigeChoiceText(int32_t objective) {
    const PrestigeChoice* choice = PrestigeChoiceByObjective(objective);
    return std::to_string(objective) + " " + (choice ? choice->name : "(unknown)");
}

namespace {

bool Contains(std::span<const int32_t> p_Values, int32_t p_Value) {
    return std::find(p_Values.begin(), p_Values.end(), p_Value) != p_Values.end();
}

} // namespace

// The showdown pool's own card A objective: the only Timed objective among them. The regular card A
// objectives (Silent Assassin and Timed) also go on a showdown pick's card A.
constexpr int32_t kShowdownCardA = 126;

bool PrestigeCardAccepts(size_t p_Card, int32_t p_Objective, PrestigePool p_Pool) {
    const PrestigeChoice* choice = PrestigeChoiceByObjective(p_Objective);

    if (!choice || p_Card >= kPrestigeCards)
        return false;

    if (p_Pool == PrestigePool::Showdown) {
        if (p_Card == 0)
            return p_Objective == kShowdownCardA || RegularCardA(*choice);

        return PrestigePoolOf(*choice) == PrestigePool::Showdown && p_Objective != kShowdownCardA;
    }

    if (p_Card == 0)
        return choice->category == PrestigeCategory::SilentAssassin || choice->category == PrestigeCategory::Timed;

    return true;
}

namespace {

struct Candidate {
    const PrestigeChoice* choice;
    int outside; // 1: in the pool's exclude list (a fill only when the allowed ones cannot fill the cards)
};

void Shuffle(std::vector<Candidate>& p_List, uint64_t p_State) {
    // Fisher-Yates.
    for (size_t i = p_List.size(); i > 1; --i) {
        const size_t j = static_cast<size_t>(SplitMix64(p_State) % i);
        std::swap(p_List[i - 1], p_List[j]);
    }
}

// The pool's allowed objectives in the order the seed and the counter shuffle
// them, then (p_Fill) those only p_Excluded (the pool's exclude list) leaves
// out, shuffled apart. Each pool shuffles under its own labels. Both in table
// order before the shuffle, so the order of p_Available never matters.
std::vector<Candidate> Candidates(int32_t seed, uint32_t counter, std::span<const int32_t> p_Available,
                                  const std::set<int32_t>& p_Excluded, bool p_Fill, PrestigePool p_Pool) {
    std::vector<Candidate> allowed;
    std::vector<Candidate> fill;

    for (const PrestigeChoice& choice : kPrestigeChoices) {
        if (!PrestigeInPickPool(choice, p_Pool) || !Contains(p_Available, choice.objective))
            continue;

        if (!p_Excluded.contains(choice.objective))
            allowed.push_back({&choice, 0});
        else if (p_Fill)
            fill.push_back({&choice, 1});
    }

    const bool showdown = p_Pool == PrestigePool::Showdown;
    Shuffle(allowed, DialHash(seed, "", showdown ? "prestige_shuffle_showdown" : "prestige_shuffle",
                              static_cast<uint64_t>(counter)));
    Shuffle(fill, DialHash(seed, "", showdown ? "prestige_shuffle_showdown_fill" : "prestige_shuffle_fill",
                           static_cast<uint64_t>(counter)));
    allowed.insert(allowed.end(), fill.begin(), fill.end());
    return allowed;
}

bool Fits(size_t p_Card, const PrestigeChoice* p_Choice, const PrestigeRejected& p_Rejected, PrestigePool p_Pool) {
    return PrestigeCardAccepts(p_Card, p_Choice->objective, p_Pool) &&
           !Contains(p_Rejected[p_Card], p_Choice->objective);
}

bool Clash(const PrestigeChoice* a, const PrestigeChoice* b) {
    return a == b || (a->category != PrestigeCategory::None && a->category == b->category);
}

// Every way to put three candidates on the three cards (each card's picker
// accepting its own, no two of a category): the one with the fewest objectives
// from the exclude list, and among those the first in the shuffled order (card
// A first, then B, then C). With nothing to fill and no card rule in the way,
// that is the first candidate each card can take, as the old card-by-card draw.
std::optional<std::array<int32_t, kPrestigeCards>> Assign(const std::vector<Candidate>& p_List,
                                                          const PrestigeRejected& p_Rejected, PrestigePool p_Pool) {
    const size_t n = p_List.size();

    for (int target = 0; target <= static_cast<int>(kPrestigeCards); ++target) {
        for (size_t a = 0; a < n; ++a) {
            const Candidate& ca = p_List[a];

            if (ca.outside > target || !Fits(0, ca.choice, p_Rejected, p_Pool))
                continue;

            for (size_t b = 0; b < n; ++b) {
                const Candidate& cb = p_List[b];

                if (ca.outside + cb.outside > target || Clash(ca.choice, cb.choice) ||
                    !Fits(1, cb.choice, p_Rejected, p_Pool))
                    continue;

                for (size_t c = 0; c < n; ++c) {
                    const Candidate& cc = p_List[c];

                    if (ca.outside + cb.outside + cc.outside != target || Clash(ca.choice, cc.choice) ||
                        Clash(cb.choice, cc.choice) || !Fits(2, cc.choice, p_Rejected, p_Pool))
                        continue;

                    return std::array<int32_t, kPrestigeCards> {ca.choice->objective, cb.choice->objective,
                                                                cc.choice->objective};
                }
            }
        }
    }

    return std::nullopt;
}

// How many of the cards are outside the allowed list (in p_Excluded), when
// the cards could be shown as they are (cards in p_Excluded count as fills);
// empty when they could not.
std::optional<size_t> KeptOutside(const std::array<int32_t, kPrestigeCards>& p_Cards,
                                  std::span<const int32_t> p_Available, const PrestigeRejected& p_Rejected,
                                  const std::set<int32_t>& p_Excluded, PrestigePool p_Pool) {
    std::array<const PrestigeChoice*, kPrestigeCards> choices {};
    size_t outside = 0;

    for (size_t card = 0; card < kPrestigeCards; ++card) {
        const PrestigeChoice* choice = PrestigeChoiceByObjective(p_Cards[card]);

        if (!choice || !PrestigeInPickPool(*choice, p_Pool) || !Contains(p_Available, choice->objective) ||
            !Fits(card, choice, p_Rejected, p_Pool))
            return std::nullopt;

        if (p_Excluded.contains(choice->objective))
            ++outside;

        for (size_t earlier = 0; earlier < card; ++earlier) {
            if (Clash(choices[earlier], choice))
                return std::nullopt;
        }

        choices[card] = choice;
    }

    return outside;
}

} // namespace

std::optional<std::array<int32_t, kPrestigeCards>>
DrawPrestigeCards(int32_t seed, uint32_t counter, std::span<const int32_t> p_Available, PrestigePool p_Pool) {
    return DrawPrestigeCards(seed, counter, p_Available, PrestigeRejected {},
                             p_Pool == PrestigePool::Regular ? DefaultPrestigeExclude() : std::set<int32_t> {}, p_Pool);
}

std::optional<std::array<int32_t, kPrestigeCards>>
DrawPrestigeCards(int32_t seed, uint32_t counter, std::span<const int32_t> p_Available,
                  const PrestigeRejected& p_Rejected, const std::set<int32_t>& p_Excluded, PrestigePool p_Pool) {
    return Assign(Candidates(seed, counter, p_Available, p_Excluded, false, p_Pool), p_Rejected, p_Pool);
}

std::optional<std::array<int32_t, kPrestigeCards>>
AssignPrestigeCards(int32_t seed, uint32_t counter, std::span<const int32_t> p_Available,
                    const PrestigeRejected& p_Rejected, const std::set<int32_t>& p_Excluded, PrestigePool p_Pool) {
    return Assign(Candidates(seed, counter, p_Available, p_Excluded, true, p_Pool), p_Rejected, p_Pool);
}

size_t PrestigeCardsOutside(const std::array<int32_t, kPrestigeCards>& p_Cards, const std::set<int32_t>& p_Excluded) {
    return static_cast<size_t>(std::count_if(p_Cards.begin(), p_Cards.end(),
                                             [&](int32_t objective) { return p_Excluded.contains(objective); }));
}

std::vector<int32_t> PrestigeObjectivesOffered(std::span<const std::vector<PrestigeSlot>> p_Pickers) {
    std::vector<int32_t> offered;

    if (p_Pickers.empty())
        return offered;

    for (const PrestigeChoice& choice : kPrestigeChoices) {
        const bool everyPicker =
            std::all_of(p_Pickers.begin(), p_Pickers.end(), [&](const std::vector<PrestigeSlot>& slots) {
                return std::any_of(slots.begin(), slots.end(), [&](const PrestigeSlot& slot) {
                    return slot.objective == choice.objective && slot.weight > 0.0f;
                });
            });

        if (everyPicker)
            offered.push_back(choice.objective);
    }

    return offered;
}

std::optional<std::vector<float>> ForcedPrestigeWeights(std::span<const PrestigeSlot> p_Slots, int32_t p_Drawn) {
    std::vector<float> weights;
    bool pickable = false;

    for (const PrestigeSlot& slot : p_Slots) {
        if (slot.objective == p_Drawn) {
            weights.push_back(slot.weight);
            pickable = pickable || slot.weight > 0.0f;
        }
        else {
            weights.push_back(0.0f);
        }
    }

    if (!pickable)
        return std::nullopt;

    return weights;
}

PrestigeGuard PrestigeGuardVerdict(std::span<const PrestigePickerProgress> p_Pickers, double p_Elapsed,
                                   double p_Timeout) {
    if (std::any_of(p_Pickers.begin(), p_Pickers.end(), [](const PrestigePickerProgress& p) { return p.pickFailed; }))
        return PrestigeGuard::Failed;

    if (std::all_of(p_Pickers.begin(), p_Pickers.end(), [](const PrestigePickerProgress& p) { return p.pickDone; }))
        return PrestigeGuard::Done;

    return p_Elapsed >= p_Timeout ? PrestigeGuard::Failed : PrestigeGuard::Wait;
}

PrestigePickState AdvancePrestigePick(const PrestigePickState& p_State, int32_t p_Seed) {
    if (p_State.seed != p_Seed)
        return PrestigePickState {p_Seed, 0, false, std::nullopt};

    return p_State;
}

PrestigePickState ConsumePrestigePick(const PrestigePickState& p_State) {
    if (p_State.seed == 0 || !p_State.taken)
        return p_State;

    return PrestigePickState {p_State.seed, p_State.counter + 1, false, std::nullopt};
}

PrestigePickState RekeyPrestigePick(const PrestigePickState& p_State, int32_t p_From, int32_t p_To) {
    if (p_From == 0 || p_To == 0 || p_State.seed != p_From)
        return p_State;

    PrestigePickState next = p_State;
    next.seed = p_To;
    return next;
}

std::optional<std::array<int32_t, kPrestigeCards>>
ChoosePrestigeCards(const PrestigePickState& p_State, std::span<const int32_t> p_Available,
                    const PrestigeRejected& p_Rejected, const std::set<int32_t>& p_Excluded, PrestigePool p_Pool) {
    const auto assigned =
        AssignPrestigeCards(p_State.seed, p_State.counter, p_Available, p_Rejected, p_Excluded, p_Pool);

    if (p_State.cards && assigned) {
        const auto kept = KeptOutside(*p_State.cards, p_Available, p_Rejected, p_Excluded, p_Pool);

        if (kept && *kept <= PrestigeCardsOutside(*assigned, p_Excluded))
            return p_State.cards;
    }

    return assigned;
}

bool PrestigeCardRejected(std::optional<int32_t> p_Forced, std::optional<int32_t> p_Shown) {
    return p_Forced && p_Shown && *p_Forced != *p_Shown;
}

PrestigeRedraw PrestigeRedrawPath(bool p_ResetForkFound, int p_Redraws, int p_MaxRedraws) {
    return p_ResetForkFound && p_Redraws < p_MaxRedraws ? PrestigeRedraw::ThroughReset : PrestigeRedraw::Keep;
}

std::optional<int32_t> PrestigeTakeCorrection(std::optional<int32_t> p_Shown, int32_t p_Emitted) {
    if (!p_Shown || *p_Shown == 0 || *p_Shown == p_Emitted)
        return std::nullopt;

    return p_Shown;
}

PrestigePickDecision PrestigePickKindOf(const PrestigeShowdownFlags& p_Flags) {
    struct Flag {
        const char* name;
        std::optional<bool> value;
    };
    const std::array<Flag, 3> flags {{
        {"VBB_ShowdownUnlocked", p_Flags.unlocked},
        {"VBB_Activate_Showdown", p_Flags.activate},
        {"Showdown_Active", p_Flags.active},
    }};
    std::string trueNames;
    std::string unread;

    const auto add = [](std::string& list, const char* name) {
        list += (list.empty() ? "" : ", ") + std::string(name);
    };

    for (const Flag& flag : flags) {
        if (!flag.value)
            add(unread, flag.name);
        else if (*flag.value)
            add(trueNames, flag.name);
    }

    if (!trueNames.empty())
        return {PrestigePickKind::Showdown, "decided by " + trueNames + " true"};

    if (!unread.empty())
        return {PrestigePickKind::Unknown, unread + " not read and no showdown flag true"};

    return {PrestigePickKind::Regular, "decided by VBB_ShowdownUnlocked, VBB_Activate_Showdown and Showdown_Active "
                                       "all false"};
}

namespace {

// The whitespace-separated fields of p_Text.
std::vector<std::string_view> Fields(std::string_view p_Text) {
    std::vector<std::string_view> fields;
    size_t i = 0;

    while (i < p_Text.size()) {
        while (i < p_Text.size() && (p_Text[i] == ' ' || p_Text[i] == '\t'))
            ++i;

        const size_t start = i;

        while (i < p_Text.size() && p_Text[i] != ' ' && p_Text[i] != '\t')
            ++i;

        if (i > start)
            fields.push_back(p_Text.substr(start, i - start));
    }

    return fields;
}

template <typename T>
bool ParseWhole(std::string_view p_Text, T& p_Out) {
    const auto [end, error] = std::from_chars(p_Text.data(), p_Text.data() + p_Text.size(), p_Out);
    return error == std::errc() && end == p_Text.data() + p_Text.size();
}

const char* MissionKindText(bool p_Showdown) {
    return p_Showdown ? "a showdown" : "a regular mission";
}

} // namespace

PrestigeLastMission RekeyPrestigeLastMission(const PrestigeLastMission& p_Last, int32_t p_Live) {
    PrestigeLastMission next = p_Last;

    if (p_Live != 0)
        next.seed = p_Live;

    return next;
}

std::string FormatPrestigeLastMission(const PrestigeLastMission& p_Last) {
    return (p_Last.seed ? std::to_string(*p_Last.seed) : std::string("-")) + " " + std::to_string(p_Last.step) + " " +
           (p_Last.showdown ? "hot" : "mild");
}

std::optional<PrestigeLastMission> ParsePrestigeLastMission(std::string_view p_Text) {
    const std::vector<std::string_view> fields = Fields(p_Text);

    if (fields.size() != 3)
        return std::nullopt;

    PrestigeLastMission last;

    if (fields[0] != "-") {
        int32_t seed = 0;

        if (!ParseWhole(fields[0], seed))
            return std::nullopt;

        last.seed = seed;
    }

    if (!ParseWhole(fields[1], last.step) || last.step < 0)
        return std::nullopt;

    if (fields[2] == "hot")
        last.showdown = true;
    else if (fields[2] != "mild")
        return std::nullopt;

    return last;
}

PrestigePickDecision PrestigeNextMissionKind(const PrestigeNextMissionInput& p_Input) {
    std::string unknown;

    if (!p_Input.last)
        unknown = "no mission recorded";
    else if (!p_Input.step)
        unknown = "CPD_CampaignStep not known";
    else if (p_Input.last->seed && p_Input.seed && *p_Input.last->seed != *p_Input.seed)
        unknown = "the last mission (" + FormatPrestigeLastMission(*p_Input.last) + ") was in campaign seed " +
                  std::to_string(*p_Input.last->seed) + ", now " + std::to_string(*p_Input.seed);
    else if (*p_Input.step != p_Input.last->step)
        unknown = "CPD_CampaignStep " + std::to_string(*p_Input.step) + ", the last mission (" +
                  MissionKindText(p_Input.last->showdown) + ") loaded at step " + std::to_string(p_Input.last->step) +
                  ": a new step";

    if (unknown.empty()) {
        const bool showdown = p_Input.last->showdown;
        return {showdown ? PrestigePickKind::Showdown : PrestigePickKind::Regular,
                "decided by the campaign: CPD_CampaignStep " + std::to_string(*p_Input.step) +
                    " is still the step the last mission (" + MissionKindText(showdown) +
                    ") loaded at, so it did not count and is played again; the flags are not used",
                true};
    }

    PrestigePickDecision flags = PrestigePickKindOf(p_Input.flags);
    constexpr std::string_view kDecidedBy = "decided by ";
    const std::string_view flagsWhy = std::string_view(flags.why).starts_with(kDecidedBy)
                                          ? std::string_view(flags.why).substr(kDecidedBy.size())
                                          : std::string_view(flags.why);
    flags.why =
        "decided by the safehouse flags, " + std::string(flagsWhy) + " (the campaign step can't tell: " + unknown + ")";
    return flags;
}

bool PrestigeModDrew(PrestigeLastDraw p_Last) {
    return p_Last == PrestigeLastDraw::Showdown || p_Last == PrestigeLastDraw::Regular ||
           p_Last == PrestigeLastDraw::RegularUnknown;
}

namespace {

const char* LastDrawText(PrestigeLastDraw p_Last) {
    switch (p_Last) {
        case PrestigeLastDraw::NoDraw: return "the game (no draw)";
        case PrestigeLastDraw::Showdown: return "a showdown";
        case PrestigeLastDraw::Regular: return "a regular mission";
        case PrestigeLastDraw::RegularUnknown: return "a regular mission (signal unknown)";
        case PrestigeLastDraw::GameShowdownDoubt: return "the game (showdown doubt)";
        case PrestigeLastDraw::GameGuard: return "the game (guard)";
        case PrestigeLastDraw::GameAssert: return "the game (assert)";
        case PrestigeLastDraw::GameNothingToDraw: return "the game (nothing to draw)";
        case PrestigeLastDraw::GameSwitchedOff: return "the game (switched off)";
    }

    return "the game";
}

} // namespace

std::string PrestigeShowdownCheckText(PrestigeLastDraw p_Last, bool p_ShowdownScene, std::string_view p_Rule) {
    const bool drew = PrestigeModDrew(p_Last);
    const bool mismatch = drew && (p_Last == PrestigeLastDraw::Showdown) != p_ShowdownScene;
    const std::string rule = drew && !p_Rule.empty() ? " (decided by " + std::string(p_Rule) + ")" : std::string();
    return std::string("the cards were drawn for ") + LastDrawText(p_Last) + rule + "; the mission is " +
           (p_ShowdownScene ? "a showdown" : "a regular mission") + (mismatch ? ": MISMATCH" : ": MATCH");
}

std::string FormatPrestigePickState(const PrestigePickState& p_State) {
    std::string text =
        std::to_string(p_State.seed) + " " + std::to_string(p_State.counter) + " " + (p_State.taken ? "1" : "0");

    if (p_State.cards) {
        for (const int32_t card : *p_State.cards)
            text += " " + std::to_string(card);
    }

    return text;
}

std::optional<PrestigePickState> ParsePrestigePickState(std::string_view p_Text) {
    const std::vector<std::string_view> fields = Fields(p_Text);

    if (fields.size() != 3 && fields.size() != 3 + kPrestigeCards)
        return std::nullopt;

    PrestigePickState state;

    if (!ParseWhole(fields[0], state.seed) || !ParseWhole(fields[1], state.counter))
        return std::nullopt;

    if (fields[2] == "1")
        state.taken = true;
    else if (fields[2] != "0")
        return std::nullopt;

    if (fields.size() > 3) {
        std::array<int32_t, kPrestigeCards> cards {};

        for (size_t i = 0; i < kPrestigeCards; ++i) {
            if (!ParseWhole(fields[3 + i], cards[i]) || !PrestigeChoiceByObjective(cards[i]))
                return std::nullopt;
        }

        state.cards = cards;
    }

    return state;
}

} // namespace fr
