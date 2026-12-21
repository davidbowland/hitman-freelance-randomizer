#pragma once

// An event's "Name" (its top-level key), read guarded without serializing the event: the event detours' listeners
// pick their events by it before reading the JSON.

#include <cstdint>

class ZDynamicObject;

struct EventNameOut {
    char name[64]; // cut to fit; empty when the event has none
};

// Returns 0, or the fault code.
uint32_t SafeEventName(const ZDynamicObject* p_Event, EventNameOut* p_Out);
