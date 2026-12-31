#include "ShowdownSelect.h"

namespace fr {

ShowdownStep ShowdownSelector::Next(const ShowdownReading& reading, double seconds) {
    switch (m_State) {
        case State::Waiting: return Wait(reading, seconds);
        case State::Confirming: return Confirm(reading, seconds);
        case State::Done: break;
    }

    return ShowdownStep::None;
}

ShowdownStep ShowdownSelector::Wait(const ShowdownReading& reading, double seconds) {
    if (!reading.dataLoaded || !reading.showdownActive || !reading.anySelected || !reading.mapOpen)
        return Finish(ShowdownStep::Unreadable);

    const bool showdown = *reading.dataLoaded && *reading.showdownActive;

    if (showdown && *reading.anySelected)
        return Finish(ShowdownStep::AlreadySelected);

    if (!showdown || *reading.mapOpen) {
        m_ReadySeconds.reset();
        return ShowdownStep::None;
    }

    // The time before the first reading that finds it ready doesn't count.
    m_ReadySeconds = m_ReadySeconds ? *m_ReadySeconds + seconds : 0.0;

    if (*m_ReadySeconds < kShowdownSettleSeconds)
        return ShowdownStep::None;

    m_State = State::Confirming;
    return ShowdownStep::Select;
}

ShowdownStep ShowdownSelector::Confirm(const ShowdownReading& reading, double seconds) {
    if (!reading.anySelected)
        return Finish(ShowdownStep::Unreadable);

    if (*reading.anySelected)
        return Finish(ShowdownStep::SetShowdownState);

    m_SecondsSinceSelect += seconds;
    return m_SecondsSinceSelect < kShowdownConfirmSeconds ? ShowdownStep::None : Finish(ShowdownStep::NotTaken);
}

ShowdownStep ShowdownSelector::Finish(ShowdownStep step) {
    m_State = State::Done;
    return step;
}

std::optional<size_t> OnlyShowdown(std::span<const std::optional<bool>> hot) {
    std::optional<size_t> only;

    for (size_t i = 0; i < hot.size(); ++i) {
        if (!hot[i] || (*hot[i] && only))
            return std::nullopt;

        if (*hot[i])
            only = i;
    }

    return only;
}

} // namespace fr
