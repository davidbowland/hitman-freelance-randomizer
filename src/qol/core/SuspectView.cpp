#include "SuspectView.h"

#include <algorithm>

namespace fr::view {

namespace {

// So periods built from sums of poll times do not miss by rounding.
constexpr double kTimeSlack = 1e-6;

} // namespace

bool InView(Actor p_Suspect, std::span<const Helper> p_Helpers) {
    return p_Suspect && std::any_of(p_Helpers.begin(), p_Helpers.end(), [&](const Helper& p_Helper) {
               return p_Helper.looking && p_Helper.actor == p_Suspect;
           });
}

Actor BoxSuspect(std::span<const Helper> p_Helpers, Actor p_Camera) {
    const auto s_Looking = [](const Helper& p_Helper) { return p_Helper.looking; };

    if (std::count_if(p_Helpers.begin(), p_Helpers.end(), s_Looking) == 1)
        return std::find_if(p_Helpers.begin(), p_Helpers.end(), s_Looking)->actor;

    return InView(p_Camera, p_Helpers) ? p_Camera : nullptr;
}

Actor SteadyBox::Update(double p_Now, Actor p_Read) {
    if (p_Read == m_Shown) {
        m_AwaySince.reset();
        return m_Shown;
    }

    if (!m_AwaySince || p_Read != m_Next) {
        m_Next = p_Read;
        m_NextSince = p_Now;
    }

    if (!m_AwaySince)
        m_AwaySince = p_Now;

    if (p_Now - m_NextSince + kTimeSlack >= kSettleSeconds) {
        m_Shown = m_Next;
        m_AwaySince.reset();
    }
    else if (p_Now - *m_AwaySince + kTimeSlack >= kDropSeconds) {
        m_Shown = nullptr;
    }

    return m_Shown;
}

std::optional<size_t> IndexOf(std::span<const Actor> p_Suspects, Actor p_Actor) {
    const auto s_Found = std::find(p_Suspects.begin(), p_Suspects.end(), p_Actor);

    if (!p_Actor || s_Found == p_Suspects.end())
        return std::nullopt;

    return static_cast<size_t>(s_Found - p_Suspects.begin());
}

} // namespace fr::view
