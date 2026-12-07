#pragma once

// One game event (ZAchievementManagerSimple::OnEventSent) for its listeners:
// the event itself, and its JSON text, serialized (guarded, ReadDynamicObjectJson)
// the first time a listener asks and shared by every listener after. An event
// no listener reads as text is never serialized. Lives for one call of the
// detour, on its thread.

#include "Guard.h" // ReadDynamicObjectJson

#include <optional>
#include <string>
#include <string_view>

class ZDynamicObject;

class EventText {
public:
    explicit EventText(const ZDynamicObject& p_Event) noexcept : m_Event(p_Event) {}

    EventText(const EventText&) = delete;
    EventText& operator=(const EventText&) = delete;

    const ZDynamicObject& Event() const noexcept { return m_Event; }

    // The event as JSON; empty when serializing it faulted (the listener skips the event).
    std::optional<std::string_view> Json() const {
        if (!m_Read) {
            m_Read = true;
            std::string s_Json;

            if (!ReadDynamicObjectJson(m_Event, &s_Json))
                m_Json = std::move(s_Json);
        }

        return m_Json ? std::optional<std::string_view>(*m_Json) : std::nullopt;
    }

    // Json(), or "" when serializing it faulted.
    std::string_view JsonOrEmpty() const { return Json().value_or(std::string_view()); }

private:
    const ZDynamicObject& m_Event;
    mutable bool m_Read = false;
    mutable std::optional<std::string> m_Json;
};
