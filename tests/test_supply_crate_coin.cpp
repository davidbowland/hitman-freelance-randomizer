#include "doctest.h"

#include "SupplyCrateCoin.h"

#include <array>
#include <optional>
#include <utility>
#include <vector>

namespace {

using Flag = fr::CrateCoinFlag;
using Result = fr::CrateCoinResult;

// What a write does.
enum class WriteMode {
    Takes,
    Ignored, // the flag keeps its value
    Blind,   // it takes, but the flag can't be read until a later write takes
};

// The option's two flags. Records every state they go through and every write asked for.
class FakeFlags {
public:
    using State = std::pair<bool, bool>; // Stash, Reward crate

    FakeFlags(bool stash, bool reward) : m_Values {stash, reward} { Record(); }

    void SetMode(Flag flag, bool value, WriteMode mode) { m_Modes[Index(flag)][value] = mode; }
    void SetReadable(Flag flag, bool readable) { m_Readable[Index(flag)] = readable; }

    fr::CrateCoinOutcome Fix() {
        return fr::FixCrateCoin([this](Flag flag) { return Read(flag); },
                                [this](Flag flag, bool value) { Write(flag, value); });
    }

    std::optional<bool> Read(Flag flag) const {
        return m_Readable[Index(flag)] ? std::optional<bool>(m_Values[Index(flag)]) : std::nullopt;
    }

    State Now() const { return m_States.back(); }
    const std::vector<std::pair<Flag, bool>>& Writes() const { return m_Writes; }

    bool EverBoth() const {
        for (const auto& [stash, reward] : m_States) {
            if (stash && reward)
                return true;
        }

        return false;
    }

private:
    static size_t Index(Flag flag) { return flag == Flag::Stash ? 0 : 1; }
    void Record() { m_States.emplace_back(m_Values[0], m_Values[1]); }

    void Write(Flag flag, bool value) {
        m_Writes.emplace_back(flag, value);
        const WriteMode mode = m_Modes[Index(flag)][value];

        if (mode == WriteMode::Ignored)
            return;

        m_Values[Index(flag)] = value;
        m_Readable[Index(flag)] = mode == WriteMode::Takes;
        Record();
    }

    std::array<bool, 2> m_Values;
    std::array<bool, 2> m_Readable {true, true};
    std::array<std::array<WriteMode, 2>, 2> m_Modes {}; // by flag, then by the value written
    std::vector<State> m_States;
    std::vector<std::pair<Flag, bool>> m_Writes;
};

constexpr FakeFlags::State kWanted {true, false};
constexpr FakeFlags::State kGame {false, true};

FakeFlags GameFlags() {
    return {kGame.first, kGame.second};
}

} // namespace

TEST_CASE("supply crate coin: the game's reward crate item becomes a stash item") {
    FakeFlags flags = GameFlags();
    const fr::CrateCoinOutcome outcome = flags.Fix();

    CHECK(outcome.result == Result::Fixed);
    CHECK(outcome.stashBefore == false);
    CHECK(outcome.rewardCrateBefore == true);
    CHECK(flags.Now() == kWanted);
    CHECK_FALSE(flags.EverBoth());

    // A second pass finds nothing to do.
    const size_t writes = flags.Writes().size();
    CHECK(flags.Fix().result == Result::AlreadyRight);
    CHECK(flags.Writes().size() == writes);
}

TEST_CASE("supply crate coin: a flag that can't be read leaves both alone") {
    for (const auto& [stash, reward] : {std::pair {false, true}, std::pair {true, false}, std::pair {false, false}}) {
        CAPTURE(stash);
        CAPTURE(reward);
        FakeFlags flags = GameFlags();
        flags.SetReadable(Flag::Stash, stash);
        flags.SetReadable(Flag::RewardCrate, reward);
        const fr::CrateCoinOutcome outcome = flags.Fix();

        CHECK(outcome.result == Result::Unreadable);
        CHECK(outcome.stashBefore.has_value() == stash);
        CHECK(outcome.rewardCrateBefore.has_value() == reward);
        CHECK(flags.Writes().empty());
    }
}

TEST_CASE("supply crate coin: only the flag that differs is written") {
    using Writes = std::vector<std::pair<Flag, bool>>;

    FakeFlags neither {false, false};
    CHECK(neither.Fix().result == Result::Fixed);
    CHECK(neither.Now() == kWanted);
    CHECK(neither.Writes() == Writes {{Flag::Stash, true}});

    FakeFlags both {true, true};
    CHECK(both.Fix().result == Result::Fixed);
    CHECK(both.Now() == kWanted);
    CHECK(both.Writes() == Writes {{Flag::RewardCrate, false}});
}

TEST_CASE("supply crate coin: Stash isn't touched while Reward crate stays true") {
    FakeFlags flags = GameFlags();
    flags.SetMode(Flag::RewardCrate, false, WriteMode::Ignored);

    CHECK(flags.Fix().result == Result::PutBack);
    CHECK(flags.Now() == kGame);

    for (const auto& [flag, value] : flags.Writes())
        CHECK(flag == Flag::RewardCrate);
}

TEST_CASE("supply crate coin: a Stash write that doesn't take puts Reward crate back") {
    FakeFlags flags = GameFlags();
    flags.SetMode(Flag::Stash, true, WriteMode::Ignored);

    CHECK(flags.Fix().result == Result::PutBack);
    CHECK(flags.Now() == kGame);
    CHECK_FALSE(flags.EverBoth());
}

TEST_CASE("supply crate coin: a Stash write that can't be read back is undone, then Reward crate's") {
    FakeFlags flags = GameFlags();
    flags.SetMode(Flag::Stash, true, WriteMode::Blind);

    CHECK(flags.Fix().result == Result::PutBack);
    CHECK(flags.Now() == kGame);
    CHECK_FALSE(flags.EverBoth());
}

TEST_CASE("supply crate coin: a put-back that doesn't take is reported") {
    FakeFlags flags = GameFlags();
    flags.SetMode(Flag::Stash, true, WriteMode::Ignored);
    flags.SetMode(Flag::RewardCrate, true, WriteMode::Ignored);

    CHECK(flags.Fix().result == Result::Stuck);
    CHECK(flags.Now() == FakeFlags::State {false, false});
}

TEST_CASE("supply crate coin: Reward crate stays false while Stash can't be put back") {
    // Stash became true but can't be read back, and its put-back does nothing.
    FakeFlags flags = GameFlags();
    flags.SetMode(Flag::Stash, true, WriteMode::Blind);
    flags.SetMode(Flag::Stash, false, WriteMode::Ignored);

    CHECK(flags.Fix().result == Result::Stuck);
    CHECK(flags.Now() == kWanted);
    CHECK_FALSE(flags.EverBoth());
}

TEST_CASE("supply crate coin: whatever writes fail, never both flags, and the result is what the flags read") {
    constexpr std::array kModes {WriteMode::Takes, WriteMode::Ignored, WriteMode::Blind};

    for (const WriteMode stashOn : kModes) {
        for (const WriteMode stashOff : kModes) {
            for (const WriteMode rewardOn : kModes) {
                for (const WriteMode rewardOff : kModes) {
                    CAPTURE(static_cast<int>(stashOn));
                    CAPTURE(static_cast<int>(stashOff));
                    CAPTURE(static_cast<int>(rewardOn));
                    CAPTURE(static_cast<int>(rewardOff));
                    FakeFlags flags = GameFlags();
                    flags.SetMode(Flag::Stash, true, stashOn);
                    flags.SetMode(Flag::Stash, false, stashOff);
                    flags.SetMode(Flag::RewardCrate, true, rewardOn);
                    flags.SetMode(Flag::RewardCrate, false, rewardOff);
                    const fr::CrateCoinOutcome outcome = flags.Fix();

                    CHECK_FALSE(flags.EverBoth());
                    CHECK(outcome.stashBefore == kGame.first);
                    CHECK(outcome.rewardCrateBefore == kGame.second);

                    const bool readable = flags.Read(Flag::Stash) && flags.Read(Flag::RewardCrate);
                    Result expected = Result::Stuck;

                    if (readable && flags.Now() == kWanted)
                        expected = Result::Fixed;
                    else if (readable && flags.Now() == kGame)
                        expected = Result::PutBack;

                    CHECK(outcome.result == expected);
                }
            }
        }
    }
}
