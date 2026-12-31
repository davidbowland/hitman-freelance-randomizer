#pragma once

// The engine reads behind the camera's own view of the suspects (suspect_look_marks; the pure part is
// qol/core/SuspectView.h, namespace fr::view): which suspects the game has in the camera's view, and the actor the
// camera was last handed for its STATUS box.
//
// The suspects logic (one instance of a template in the map's brick; TellReads finds it) holds 12 tagging helpers. Each
// has a bool, AnyLookAt, true while the camera has the helper's suspect in view, and a stand-in that leads to that
// suspect's actor. The camera item is made during play, so it is not searched for: a provider in it sends the actor
// with the pin OnGetIActor, and is known by its id.
//
// Every read is guarded (Guard.h) and nothing is written.

#include "SuspectTells.h"
#include "../core/SuspectView.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZObject.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

inline constexpr size_t kViewHelpers = 12;

// Game thread only. It holds entity pointers, so its owner drops it whole when the scene goes. All or nothing: a helper
// left out could be the one the box is about, so when any part is missing or faults, it reads nothing for the rest of
// the scene.
class SuspectView {
public:
    using Report = TellReads::Report;
    using Helpers = std::array<fr::view::Helper, kViewHelpers>;

    explicit SuspectView(Report p_Report) : m_Report(std::move(p_Report)) {}

    // Looks up the helpers, for about 1 ms; call it once a frame until it returns true. p_Logic: TellReads::Logic.
    bool FindSlice(const TellReads::SuspectsLogic& p_Logic);

    // Once found: whether every helper can be read, and none has failed since.
    bool Usable() const { return m_Usable; }

    // Who the camera has in view now; the actors only of the helpers looking. None when a read fails.
    std::optional<Helpers> Read();

private:
    // One helper's parts.
    struct Parts {
        ZEntityType** look = nullptr;  // AnyLookAt
        uintptr_t lookAddress = 0;     // of its m_bValue; 0: read through its getter
        ZEntityType** actor = nullptr; // the stand-in
    };

    bool Find(const TellReads::SuspectsLogic& p_Logic, uint64_t p_Id, Parts* p_Out) const;
    std::optional<bool> ReadLook(const Parts& p_Parts) const;

    Report m_Report;
    std::array<Parts, kViewHelpers> m_Parts {};
    size_t m_Found = 0;
    bool m_Usable = false;
};

// What an output pin says of the actor the camera was handed.
struct BoxActorRead {
    bool sent = false;             // the pin is the camera's provider's: actor holds
    ZEntityType** actor = nullptr; // compared only; null: nobody, or not known (why)
    std::string why;
    uint32_t fault = 0; // the pin or its payload faulted
};

// Whether a pin id is the one ReadBoxActor takes. Any thread.
bool IsBoxActorPin(uint32_t p_PinId);

// Any thread, while the pin is sent (the payload's entity is alive then, so its stand-ins are followed now).
BoxActorRead ReadBoxActor(ZEntityRef p_Entity, const ZObjectRef& p_Data);
