#include "TargetPicks.h"

#include "Merces.h"     // JsonEventName, JsonScalarsWithKeyContaining
#include "LootMerces.h" // JsonStringField
#include "RolesProbe.h" // GuidValues

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cmath>
#include <cstdio>

namespace fr {

// --- PoolBook ---

void PoolBook::Reset() {
    m_Read = false;
    m_MissionBrick = 0;
    m_Origins.clear();
}

void PoolBook::Begin(uint64_t missionBrickRid) {
    Reset();
    m_Read = true;
    m_MissionBrick = missionBrickRid;
}

void PoolBook::Set(uint64_t handle, PoolOrigin origin) {
    m_Origins[handle] = std::move(origin);
}

void PoolBook::Remove(uint64_t handle) {
    m_Origins.erase(handle);
}

const PoolOrigin* PoolBook::Find(uint64_t handle) const {
    const auto it = m_Origins.find(handle);
    return it == m_Origins.end() ? nullptr : &it->second;
}

std::vector<uint64_t> PoolBook::Handles() const {
    std::vector<std::pair<size_t, uint64_t>> bySlot;

    for (const auto& [handle, origin] : m_Origins)
        bySlot.emplace_back(origin.slot, handle);

    std::sort(bySlot.begin(), bySlot.end());
    std::vector<uint64_t> out;

    for (const auto& entry : bySlot)
        out.push_back(entry.second);

    return out;
}

std::string PoolBrickText(uint64_t brickRid, uint64_t missionBrickRid) {
    if (brickRid == 0)
        return "brick unknown";

    if (brickRid == missionBrickRid)
        return "mission brick (dedicated target)";

    char text[48];
    std::snprintf(text, sizeof(text), "scene NPC brick %016" PRIX64, brickRid);
    return text;
}

std::string PoolOriginText(const PoolBook& book, uint64_t handle) {
    if (!book.Read())
        return "the mod read no pool this load";

    const PoolOrigin* origin = book.Find(handle);

    if (!origin)
        return "not in the pool as the mod left it";

    const std::string brick = PoolBrickText(origin->brickRid, book.MissionBrick());

    if (!origin->swapped)
        return "vanilla entry [" + std::to_string(origin->slot) + "], " + brick;

    std::string out = "swapped in at [" + std::to_string(origin->slot) + "]";

    if (!origin->source.empty())
        out += " (" + origin->source + ")";

    out += ", replacing " + (origin->replaced.empty() ? std::string("an unnamed entry") : origin->replaced);

    if (!origin->reason.empty())
        out += " (" + origin->reason + ")";

    out += "; " + brick;
    return out;
}

// --- PickWatch ---

std::optional<PickChange> PickWatch::Observe(uint64_t key, bool marked) {
    const auto it = m_Marked.find(key);

    if (it == m_Marked.end()) {
        if (!marked)
            return std::nullopt;

        if (m_Marked.size() >= kTargetMaxWatched) {
            ++m_NotWatched;
            return std::nullopt;
        }

        m_Marked.emplace(key, true);
        return PickChange::Picked;
    }

    if (it->second == marked)
        return std::nullopt;

    it->second = marked;
    return marked ? PickChange::Picked : PickChange::Unpicked;
}

size_t PickWatch::MarkedNow() const {
    size_t count = 0;

    for (const auto& [key, marked] : m_Marked)
        count += marked ? 1 : 0;

    return count;
}

void PickWatch::Reset() {
    m_Marked.clear();
    m_NotWatched = 0;
}

bool PoolFallbackDue(double playSeconds, size_t everMarked, bool poolRead) {
    return poolRead && everMarked == 0 && playSeconds >= kPoolFallbackAfter;
}

// --- TargetDownWatch ---

std::optional<TargetDownCall> TargetDownWatch::Observe(uint64_t key, bool alive, double now) {
    State& state = m_States[key];

    if (m_Alive.Observe(key, alive) && !state.dead && !state.pacified && !state.silent)
        state.clearedAt = now;

    if (alive) {
        state.clearedAt.reset();
        return std::nullopt;
    }

    if (!state.clearedAt || now - *state.clearedAt < kTargetEventWait)
        return std::nullopt;

    const double at = *state.clearedAt;
    state.clearedAt.reset();
    state.silent = true;
    return TargetDownCall {TargetDownKind::DownNoEvent, at};
}

bool TargetDownWatch::OnEvent(uint64_t key, DownKind kind) {
    State& state = m_States[key];

    if (state.dead || (kind == DownKind::Pacified && state.pacified))
        return false;

    (kind == DownKind::Dead ? state.dead : state.pacified) = true;
    state.clearedAt.reset();
    return true;
}

void TargetDownWatch::Reset() {
    m_Alive.Reset();
    m_States.clear();
}

// --- Events ---

namespace {

// The cause's keys, in the order they are logged.
constexpr std::array<std::string_view, 11> kCauseKeys {
    "KillClass", "KillType", "KillContext", "KillMethodBroad", "KillMethodStrict", "Accident",
    "Explosive", "Sniper",   "IsHeadshot",  "IsTarget",        "KillItemCategory",
};

// "5.000000" -> "5", "0.500000" -> "0.5"; anything else as it is.
std::string TrimNumber(std::string_view value) {
    const size_t dot = value.find('.');

    if (dot == std::string_view::npos || value.empty() || value.front() == '"')
        return std::string(value);

    for (size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];

        if (!(c >= '0' && c <= '9') && c != '.' && !(i == 0 && c == '-'))
            return std::string(value);
    }

    std::string out(value);

    while (!out.empty() && out.back() == '0')
        out.pop_back();

    if (!out.empty() && out.back() == '.')
        out.pop_back();

    return out;
}

} // namespace

std::optional<DownEvent> ParseDownEvent(std::string_view json) {
    const std::string_view name = JsonEventName(json);
    DownEvent event;

    if (name == "Kill")
        event.kind = DownKind::Dead;
    else if (IsPacifyEventName(name))
        event.kind = DownKind::Pacified;
    else
        return std::nullopt;

    event.repo = EventRepositoryId(GuidValues(json, 8));

    if (const auto item = JsonStringField(json, "KillItemRepositoryId"))
        event.item = ParseGuid(*item);

    const std::vector<JsonScalar> scalars = JsonScalarsWithKeyContaining(json, kCauseKeys);

    for (const std::string_view key : kCauseKeys) {
        const auto it =
            std::find_if(scalars.begin(), scalars.end(), [&](const JsonScalar& scalar) { return scalar.key == key; });

        if (it != scalars.end())
            event.facts.emplace_back(std::string(key), TrimNumber(it->value));
    }

    return event;
}

std::string DownCauseText(const DownEvent& event, std::string_view itemName) {
    std::string out = event.kind == DownKind::Dead ? "Kill event" : "Pacify event";

    for (size_t i = 0; i < event.facts.size(); ++i) {
        out += i == 0 ? ": " : ", ";
        out += event.facts[i].first + ' ' + event.facts[i].second;
    }

    if (event.item) {
        out += "; item " + FormatGuid(*event.item);

        if (!itemName.empty())
            out += " (\"" + std::string(itemName) + "\")";
    }

    return out;
}

std::optional<float> PlausibleHitPoints(float hitPoints) {
    if (!std::isfinite(hitPoints) || hitPoints < 0.0f || hitPoints > kMaxPlausibleHitPoints)
        return std::nullopt;

    return hitPoints;
}

// --- Lines ---

namespace {

std::string Head(const TargetFacts& facts) {
    std::string out = facts.name + ' ';

    if (facts.id) {
        char id[24];
        std::snprintf(id, sizeof(id), "%016" PRIx64, *facts.id);
        out += id;
    }
    else {
        out += "<no id>";
    }

    out += " [" + facts.actorType + "] repo " + (facts.repo ? FormatGuid(*facts.repo) : std::string("<none>"));
    return out;
}

std::string Seconds(double seconds) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f", seconds);
    return text;
}

std::string Tail(const TargetFacts& facts) {
    return "; " + DownPlaceText(facts.at, facts.atStale, facts.hero) + "; target pool: " + facts.pool;
}

} // namespace

std::string FormatTargetPick(TargetSource source, const TargetFacts& facts, bool alive) {
    const std::string state = alive ? " (alive)" : " (down)";

    if (source == TargetSource::ModPool)
        return "target pool (mod): " + Head(facts) + ": a candidate, watched from " + Seconds(facts.playSeconds) +
               " s of play" + state + Tail(facts);

    return "target picks (game): " + Head(facts) + ": marked a contract target at " + Seconds(facts.playSeconds) +
           " s of play" + state + Tail(facts);
}

std::string FormatTargetUnpick(const TargetFacts& facts, bool alive) {
    return "target picks (game): " + Head(facts) + ": no longer marked a contract target at " +
           Seconds(facts.playSeconds) + " s of play" + (alive ? " (alive)" : " (down)") + Tail(facts);
}

std::string FormatPickSummary(const std::vector<std::string>& names, double playSeconds) {
    std::string out = "target picks (game): " + std::to_string(names.size()) + " actor" +
                      (names.size() == 1 ? "" : "s") + " marked contract target" + (names.size() == 1 ? "" : "s") +
                      " now, at " + Seconds(playSeconds) + " s of play";

    for (size_t i = 0; i < names.size(); ++i)
        out += (i == 0 ? ": " : ", ") + names[i];

    return out;
}

std::string FormatTargetDown(TargetSource source, const TargetFacts& facts, const TargetDownCall& call,
                             std::optional<float> hitPoints, std::string_view cause) {
    std::string out = source == TargetSource::ModPool ? "target down (mod pool): " : "target down (game pick): ";
    out += Head(facts) + ": ";

    switch (call.kind) {
        case TargetDownKind::Dead: out += "dead (Kill event)"; break;
        case TargetDownKind::Pacified: out += "pacified (Pacify event)"; break;
        case TargetDownKind::DownNoEvent:
            out += "down (alive bit cleared; no Kill or Pacify event for it within " + Seconds(kTargetEventWait) +
                   " s: dead or knocked out by something that sent neither)";
            break;
    }

    out += " at " + Seconds(call.downAt) + " s of play";

    if (facts.playSeconds - call.downAt >= 0.05)
        out += " (logged at " + Seconds(facts.playSeconds) + " s)";

    out += "; " + DownPlaceText(facts.at, facts.atStale, facts.hero);

    if (hitPoints) {
        char hp[48];
        std::snprintf(hp, sizeof(hp), "; hit points %.1f", *hitPoints);
        out += hp;
    }
    else {
        out += "; hit points unknown";
    }

    out += "; cause: ";
    out += cause.empty() ? std::string_view("no event read") : cause;
    out += "; target pool: " + facts.pool;
    return out;
}

} // namespace fr
