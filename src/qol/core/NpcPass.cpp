#include "NpcPass.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace fr {

namespace {

constexpr double kFar = std::numeric_limits<double>::infinity();

// The flat distance; infinite on another floor.
double PassDistance(SpotPoint a, SpotPoint b) {
    if (std::abs(static_cast<double>(a.z) - b.z) > kPassHeight)
        return kFar;

    return std::hypot(static_cast<double>(a.x) - b.x, static_cast<double>(a.y) - b.y);
}

// The nearest NPC of a kind.
struct Nearest {
    uint64_t npc = 0;
    double distance = kFar;

    void Add(uint64_t p_Npc, double p_Distance) {
        if (p_Distance < distance) {
            npc = p_Npc;
            distance = p_Distance;
        }
    }
};

} // namespace

const char* PassReasonText(PassReason reason) {
    switch (reason) {
        case PassReason::Passable: return "47 bumped into them";
        case PassReason::Inside: return "47 is inside them";
        case PassReason::Blocked: return "47 has only just reached them";
        case PassReason::Clear: break;
    }

    return "47 is clear of everyone he bumped into";
}

PassAnswer NpcPass::Tick(double seconds, bool open, SpotPoint hero, std::span<const PassNpc> npcs) {
    m_Unread.reset();
    std::vector<Known> now;
    now.reserve(npcs.size());
    Nearest any;
    Nearest solid; // or touched
    Nearest passable;

    for (const PassNpc& npc : npcs) {
        const double distance = PassDistance(npc.at, hero);
        const auto before =
            std::find_if(m_Known.begin(), m_Known.end(), [&](const Known& known) { return known.id == npc.id; });
        Known known = before == m_Known.end() ? Known {.id = npc.id} : *before;
        known.seconds += seconds;

        if (known.state == State::Touched && known.seconds >= kPassTouchedSeconds) {
            known.state = State::Passable;
            known.seconds = 0.0; // the whole time from here, however long the frame was
        }

        if (known.state == State::Passable && known.seconds >= kPassSeconds && distance >= kPassClear)
            known.state = State::Solid;

        if (known.state == State::Solid && distance <= kPassContact) {
            known.state = State::Touched;
            known.seconds = 0.0;
        }

        any.Add(npc.id, distance);
        (known.state == State::Passable ? passable : solid).Add(npc.id, distance);
        now.push_back(known);
    }

    m_Known = std::move(now);

    const bool blocked = solid.distance <= kPassContact;

    if (!blocked && passable.distance <= kPassReach)
        return {true, PassReason::Passable, passable.npc, passable.distance};

    if (open && any.distance <= kPassInside)
        return {true, PassReason::Inside, any.npc, any.distance};

    if (blocked)
        return {false, PassReason::Blocked, solid.npc, solid.distance};

    return {false, PassReason::Clear, any.npc, any.distance};
}

bool NpcPass::Wait(double seconds) {
    for (Known& known : m_Known)
        known.seconds += seconds;

    m_Unread = m_Unread ? *m_Unread + seconds : 0.0;
    return *m_Unread < kPassUnreadSeconds;
}

} // namespace fr
