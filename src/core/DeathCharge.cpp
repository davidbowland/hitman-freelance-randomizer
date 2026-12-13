#include "DeathCharge.h"

namespace fr {

namespace {

std::string ContextText(int32_t context) {
    switch (static_cast<DeathContext>(context)) {
        case DeathContext::Undefined: return "0 (undefined)";
        case DeathContext::NotHero: return "1 (not 47)";
        case DeathContext::Hidden: return "2 (hidden)";
        case DeathContext::Accident: return "3 (accident)";
        case DeathContext::Murder: return "4 (murder)";
    }

    return std::to_string(context) + " (unknown)";
}

} // namespace

void DeathCharge::OnDeath(uint64_t actor) {
    Reset();
    m_Actor = actor;
}

void DeathCharge::OnContext(std::optional<int32_t> context) {
    if (!context || (m_Context && *m_Context != *context))
        m_Doubt = true;

    if (context)
        m_Context = context;
}

void DeathCharge::OnKillClass(std::optional<std::string_view> killClass) {
    if (!killClass || (m_KillClass && *m_KillClass != *killClass))
        m_Doubt = true;

    if (killClass)
        m_KillClass = std::string(*killClass);
}

DeathRuling DeathCharge::OnCharge() {
    DeathRuling ruling;
    ruling.actor = m_Actor;
    ruling.why = "DeathContext " + (m_Context ? ContextText(*m_Context) : std::string("not seen")) + ", KillClass " +
                 (m_KillClass ? "\"" + *m_KillClass + "\"" : std::string("not seen"));

    if (m_Doubt)
        ruling.why += ", unreadable or contradictory";

    const bool setUp = m_KillClass && (*m_KillClass == "explosion" || *m_KillClass == "poison");
    ruling.waive = m_Actor != 0 && !m_Doubt && !setUp && m_Context == static_cast<int32_t>(DeathContext::NotHero);
    Reset();
    return ruling;
}

void DeathCharge::Reset() {
    m_Actor = 0;
    m_Context.reset();
    m_KillClass.reset();
    m_Doubt = false;
}

} // namespace fr
