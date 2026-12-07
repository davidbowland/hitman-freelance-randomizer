#include "NpcDown.h"

#include <cinttypes>
#include <cstdio>

namespace fr {

const char* DownKindName(DownKind kind) {
    return kind == DownKind::Pacified ? "pacified" : "dead";
}

std::optional<DownKind> DownWatch::Observe(uint64_t key, bool alive) {
    auto it = m_States.find(key);

    if (it == m_States.end()) {
        if (m_States.size() >= kNpcDownMaxWatched) {
            ++m_NotWatched;
            return std::nullopt;
        }

        State state;
        state.alive = alive;
        state.seenAlive = alive;
        m_States.emplace(key, state);

        if (!alive)
            ++m_DeadAtFirstSight;

        return std::nullopt;
    }

    State& state = it->second;

    if (alive) {
        // Alive again (a reused actor, say): watched afresh.
        if (!state.alive && state.seenAlive)
            state = State {};

        state.alive = true;
        state.seenAlive = true;
        return std::nullopt;
    }

    state.alive = false;

    if (!state.seenAlive || state.reportedDead)
        return std::nullopt;

    state.reportedDead = true;
    return DownKind::Dead;
}

bool DownWatch::MarkPacified(uint64_t key) {
    const auto it = m_States.find(key);

    if (it == m_States.end() || !it->second.alive || it->second.reportedPacified)
        return false;

    it->second.reportedPacified = true;
    return true;
}

void DownWatch::Reset() {
    m_States.clear();
    m_DeadAtFirstSight = 0;
    m_NotWatched = 0;
}

bool IsPacifyEventName(std::string_view name) {
    return name == "Pacify";
}

std::optional<Guid> EventRepositoryId(std::span<const GuidValue> values) {
    for (const GuidValue& value : values) {
        if (value.key == "RepositoryId")
            return value.guid;
    }

    return std::nullopt;
}

namespace {

std::string PointText(SpotPoint p) {
    char text[96];
    std::snprintf(text, sizeof(text), "(%.2f, %.2f, %.2f)", p.x, p.y, p.z);
    return text;
}

std::string GuidOrNone(const std::optional<Guid>& guid) {
    return guid ? FormatGuid(*guid) : std::string("<none>");
}

const char* YesNo(const std::optional<bool>& value) {
    return !value ? "unknown" : *value ? "yes" : "no";
}

} // namespace

std::string DownPlaceText(const std::optional<SpotPoint>& at, bool atStale, const std::optional<SpotPoint>& hero) {
    std::string out = "at ";
    out += at ? PointText(*at) + (atStale ? " (stale)" : "") : std::string("(unknown)");
    out += "; 47 at ";

    if (hero) {
        out += PointText(*hero);

        if (at) {
            char away[48];
            std::snprintf(away, sizeof(away), ", %.1f m away", SpotDistance(*at, *hero));
            out += away;
        }
        else {
            out += ", distance unknown";
        }
    }
    else {
        out += "(unknown), distance unknown";
    }

    return out;
}

std::string FormatNpcDown(const NpcDownFacts& facts) {
    std::string out = "npc down: ";
    out += facts.name;
    out += ' ';

    if (facts.id) {
        char id[24];
        std::snprintf(id, sizeof(id), "%016" PRIx64, *facts.id);
        out += id;
    }
    else {
        out += "<no id>";
    }

    out += " [" + facts.actorType + "] repo " + GuidOrNone(facts.repo) + " outfit " + GuidOrNone(facts.outfit);
    out += ' ';
    out += DownPlaceText(facts.at, facts.atStale, facts.hero);
    out += "; ";
    out += DownKindName(facts.kind);
    out += "; target pool ";
    out += YesNo(facts.inPool);
    out += "; contract target ";
    out += YesNo(facts.contractTarget);

    char when[48];
    std::snprintf(when, sizeof(when), "; at %.1f s of play", facts.playSeconds);
    out += when;
    return out;
}

} // namespace fr
