// The engine reads behind the suspect tell checks (see SuspectTells.h). Every raw engine read follows the guard pattern
// in Guard.h.

#include "SuspectTells.h"

#include "EngineText.h"  // FaultText
#include "EntityReads.h" // ReadEntityRefProperty
#include "EntityWalk.h"
#include "Guard.h"

#include <Glacier/ZScene.h>

#include <algorithm>
#include <chrono>

namespace {

using fr::tells::Act;

constexpr double kSliceSeconds = 0.001; // of a frame the search may take
constexpr int kEntitiesPerCheck = 32;   // sub-entities read between two looks at the clock
constexpr int kMaxBrickFaults = 8;      // sub-entities of a brick whose reads fault before the rest of it is left out

// A template instance's factory is the template's blueprint, so instances are found by these.
constexpr uint64_t kTargetDrama = 0x00CB264D23DC107Full;
constexpr uint64_t kOrganizerDrama = 0x0043C9EEC3BC9009ull;
constexpr uint64_t kSuspectsLogic = 0x00250918889EEEF2ull;

struct BoolId {
    Act act;
    uint64_t id;
    uint64_t role; // the role of the suspect who does it; none in a target drama, which knows its suspect by number
};

constexpr std::array kTargetBools {
    BoolId {Act::Smoker, 0x0dbc44706e23ee26ull, 0},     BoolId {Act::Thirsty, 0xd00d05bebacc5f7dull, 0},
    BoolId {Act::Bookworm, 0x196324718ac6007eull, 0},   BoolId {Act::Hungry, 0x4847c4cf8cdee9d9ull, 0},
    BoolId {Act::SweetTooth, 0x949f8eecdbfa12caull, 0}, BoolId {Act::Nervous, 0xc741677ec4ef8028ull, 0},
    BoolId {Act::Allergic, 0x50936f735d5f62a2ull, 0}, // the sneeze only: a9fa68231a481eae spans the whole drama
};

// Each kind of meeting has its own roles: the organizer, then the one they meet.
constexpr std::array kOrganizerBools {
    BoolId {Act::Business, 0x7379eb7124632685ull, 0xbc9adc77f75692fbull},
    BoolId {Act::Business, 0x71b758ed23dbf5bdull, 0x1803644b40ad7970ull},
    BoolId {Act::Handover, 0x9f2d1345f2c5e07dull, 0xb84d78cc9afa70d6ull},
    BoolId {Act::Handover, 0x909c9ec30370b8f2ull, 0x20e03a45a1d4f12full},
    BoolId {Act::Secret, 0xe2bd5b41fd1454f9ull, 0xcd98590469e06558ull},
    BoolId {Act::Secret, 0x7d3fc1636105e26bull, 0xc262b00497c709f1ull},
};

// The camera's rows are drawn from bytes of this entity, at kRowsOffset from its object's start. The SDK does not have
// them, so fr::tells::ParseRows checks what is read.
constexpr uint64_t kRowsBrick = 0x0093B7139387B988ull;
constexpr uint64_t kRowsProvider = 0x6e5a455ebf3e9d6bull;
constexpr const char* kRowsClass = "ZEvergreenIntelWallDataProvider";
constexpr uintptr_t kRowsOffset = 0xD0;

double Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// --- The loaded bricks ---

struct BrickOut {
    bool past; // no brick at that index
    uint64_t id;
    ZEntityType** root;
};

__declspec(noinline) void BrickOf(const ZEntitySceneContext* p_Context, size_t p_Index, BrickOut* p_Out) {
    const auto& s_Bricks = p_Context->m_aLoadedBricks;

    if (p_Index >= s_Bricks.size()) {
        p_Out->past = true;
        return;
    }

    const auto& s_Brick = s_Bricks[p_Index];
    p_Out->id = s_Brick.m_RuntimeResourceID.GetID();
    p_Out->root = s_Brick.m_EntityRef.m_pObj;
}

__declspec(noinline) DWORD SafeBrick(const ZEntitySceneContext* p_Context, size_t p_Index, BrickOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        BrickOf(p_Context, p_Index, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

} // namespace

// --- The search ---

bool TellReads::SearchSlice() {
    if (m_Search == Search::Done)
        return true;

    const double s_Start = Now();
    const double s_Until = s_Start + kSliceSeconds;

    if (m_Search == Search::Bricks && SearchBricks(s_Until))
        m_Search = Search::Dramas;

    while (m_Search == Search::Dramas && Now() < s_Until) {
        if (m_Resolved < m_Dramas.size())
            Resolve(m_Dramas[m_Resolved++]);
        else
            m_Search = m_Logic.entity ? Search::Done : Search::Logic;
    }

    if (m_Search == Search::Logic && Now() < s_Until && SearchBricks(s_Until))
        m_Search = Search::Done;

    const double s_Cost = Now() - s_Start;
    ++m_Found.slices;
    m_Found.seconds += s_Cost;
    m_Found.worstSlice = std::max(m_Found.worstSlice, s_Cost);
    return m_Search == Search::Done;
}

// The bricks' own sub-entities, through the first brick that holds a drama: both kinds are in the map's, and the
// suspects logic too, as far as seen. If it was not, the bricks after it are searched for the logic alone
// (Search::Logic). A sub-entity whose read faults is skipped, and the rest of its brick after kMaxBrickFaults of them; a
// brick whose factory or count faults is skipped whole. True when the bricks are done, false when the slice is.
bool TellReads::SearchBricks(double p_Until) {
    const ZEntitySceneContext* const s_Context = CurrentSceneContext();

    if (!s_Context) {
        m_Report("searching for the suspects' tells", "found no scene context");
        return true;
    }

    const auto s_NextBrick = [this] {
        ++m_Brick;
        m_Next = 0;
        m_BrickFaults = 0;
    };

    for (;; s_NextBrick()) {
        BrickOut s_Brick {};

        if (const DWORD s_Code = SafeBrick(s_Context, m_Brick, &s_Brick)) {
            m_Report("reading the loaded bricks", FaultText(s_Code));
            return true;
        }

        if (s_Brick.past)
            return true;

        // Another brick in this place since the last slice: from its start.
        if (s_Brick.id != m_BrickId) {
            m_BrickId = s_Brick.id;
            m_Next = 0;
            m_BrickFaults = 0;
        }

        ZEntityBlueprintFactoryBase* s_Factory = nullptr;
        int64_t s_Count = 0;
        uint32_t s_BrickFault = ReadOwnBlueprintFactory(s_Brick.root, &s_Factory);

        if (!s_BrickFault)
            s_BrickFault = ReadSubEntityCount(s_Factory, &s_Count);

        if (s_BrickFault)
            m_Report("searching a brick for the suspects' tells", FaultText(s_BrickFault));

        while (!s_BrickFault && m_Next < s_Count && m_BrickFaults < kMaxBrickFaults) {
            const int s_Index = m_Next++;
            ZEntityType** s_Entity = nullptr;
            ZEntityBlueprintFactoryBase* s_SubFactory = nullptr;
            uint64_t s_Template = 0;
            uint32_t s_Fault = ReadSubEntityAt(s_Factory, s_Brick.root, s_Index, &s_Entity, &s_SubFactory);

            if (!s_Fault && s_Entity && s_SubFactory)
                s_Fault = ReadFactoryRid(s_SubFactory, &s_Template);

            if (!s_Fault && s_Template == kSuspectsLogic)
                m_Logic = {s_Entity, s_SubFactory};

            if (!s_Fault && m_Search == Search::Bricks &&
                (s_Template == kTargetDrama || s_Template == kOrganizerDrama)) {
                // Known already when the brick was started over.
                const bool s_Known = std::any_of(m_Dramas.begin(), m_Dramas.end(),
                                                 [&](const Drama& p_Drama) { return p_Drama.entity == s_Entity; });

                if (!s_Known)
                    m_Dramas.push_back({s_Entity, s_SubFactory, s_Template == kOrganizerDrama});
            }

            if (s_Fault) {
                ++m_BrickFaults;
                m_Report("searching a brick for the suspects' tells", FaultText(s_Fault));
            }

            if (s_Index % kEntitiesPerCheck == kEntitiesPerCheck - 1 && Now() >= p_Until)
                return false;
        }

        if (m_Search == Search::Bricks ? !m_Dramas.empty() : m_Logic.entity != nullptr) {
            // Done with this one: the logic is searched for from the next.
            s_NextBrick();
            return true;
        }

        // Small bricks never reach the check above. This one is done: the next slice starts with the next.
        if (Now() >= p_Until) {
            s_NextBrick();
            return false;
        }
    }
}

// One drama's bools. What faults or is missing is left out.
void TellReads::Resolve(const Drama& p_Drama) {
    int32_t s_Target = 0;

    if (p_Drama.organizer) {
        ++m_Found.organizerDramas;
    }
    else {
        ++m_Found.targetDramas;
        const PropertyLocation s_Id = LocateProperty(p_Drama.entity, "suspectID");
        std::optional<int32_t> s_Number;

        if (s_Id.status == PropertyLocation::Status::HasGetter) {
            s_Number = ReadProperty<int32_t>(ZEntityRef(p_Drama.entity), "suspectID");
        }
        else if (s_Id.status == PropertyLocation::Status::Fault) {
            m_Report("locating a drama's suspectID", FaultText(s_Id.faultCode));
        }
        else if (s_Id.status == PropertyLocation::Status::Ok && s_Id.typeSize == sizeof(int32_t)) {
            int32_t s_Value = 0;

            if (const uint32_t s_Code = ReadEngineBytes(s_Id.address, &s_Value, sizeof(s_Value)))
                m_Report("reading a drama's suspectID", FaultText(s_Code));
            else
                s_Number = s_Value;
        }

        // Nobody's: its bools would say nothing.
        if (!s_Number) {
            ++m_Found.unnumbered;
            return;
        }

        s_Target = *s_Number;
    }

    const auto s_Find = [&](uint64_t p_Id) {
        const SubEntityLookup s_Sub = LookUpSubEntity(p_Drama.entity, p_Drama.factory, p_Id);

        if (s_Sub.faultStep)
            m_Report("looking up a drama's entity", FaultText(s_Sub.faultCode));

        return s_Sub.entity;
    };

    const auto s_Add = [&](const BoolId& p_Id) {
        ZEntityType** const s_Entity = s_Find(p_Id.id);
        ZEntityType** const s_Role = p_Drama.organizer ? s_Find(p_Id.role) : nullptr;

        if (!s_Entity || (p_Drama.organizer && !s_Role)) {
            ++m_Found.missing;
            return;
        }

        const PropertyLocation s_Value = LocateProperty(s_Entity, "m_bValue");
        const bool s_Raw = s_Value.status == PropertyLocation::Status::Ok && s_Value.typeSize == 1;
        const bool s_Getter = s_Value.status == PropertyLocation::Status::HasGetter &&
                              ReadProperty<bool>(ZEntityRef(s_Entity), "m_bValue");

        if (s_Value.status == PropertyLocation::Status::Fault)
            m_Report("locating a tell's bool", FaultText(s_Value.faultCode));

        if (!s_Raw && !s_Getter) {
            ++m_Found.missing;
            return;
        }

        m_Bools.push_back({s_Entity, s_Raw ? s_Value.address : 0, p_Id.act, s_Target, s_Role});
        ++m_Found.bools;
        m_Found.getters += s_Getter ? 1 : 0;
    };

    if (p_Drama.organizer)
        std::for_each(kOrganizerBools.begin(), kOrganizerBools.end(), s_Add);
    else
        std::for_each(kTargetBools.begin(), kTargetBools.end(), s_Add);
}

// --- The poll's reads ---

// False when unreadable.
bool TellReads::IsTrue(const Bool& p_Bool) const {
    // Its fault is logged by ReadProperty.
    if (!p_Bool.address)
        return ReadProperty<bool>(ZEntityRef(p_Bool.entity), "m_bValue").value_or(false);

    uint8_t s_Byte = 0;

    if (const uint32_t s_Code = ReadEngineBytes(p_Bool.address, &s_Byte, 1)) {
        m_Report("reading a tell's bool", FaultText(s_Code));
        return false;
    }

    return s_Byte != 0;
}

fr::tells::ActSet TellReads::Performing(int p_Target, ZEntityType** p_Suspect) const {
    fr::tells::ActSet s_Acts;

    for (const Bool& s_Bool : m_Bools) {
        if (s_Acts.Has(s_Bool.act) || (!s_Bool.role && s_Bool.target != p_Target) || !IsTrue(s_Bool))
            continue;

        // A meeting: whoever the role is cast with. Read only while the bool is true.
        if (s_Bool.role) {
            const RefRead s_Actor = ReadEntityRefProperty(s_Bool.role, "m_rActor");

            if (!s_Actor.why.empty())
                m_Report("reading who a meeting's role is cast with:", s_Actor.why);

            if (!s_Actor.entity || s_Actor.entity != p_Suspect)
                continue;
        }

        s_Acts.Add(s_Bool.act);
    }

    return s_Acts;
}

ZEntityType** TellReads::FindRows() const {
    constexpr const char* kStep = "looking up the camera's rows (no tell checks this scene):";
    const ZEntitySceneContext* const s_Context = CurrentSceneContext();

    if (!s_Context) {
        m_Report(kStep, "no scene context");
        return nullptr;
    }

    for (size_t i = 0;; ++i) {
        BrickOut s_Brick {};

        if (const DWORD s_Code = SafeBrick(s_Context, i, &s_Brick)) {
            m_Report(kStep, FaultText(s_Code));
            return nullptr;
        }

        if (s_Brick.past) {
            m_Report(kStep, "their brick is not loaded");
            return nullptr;
        }

        if (s_Brick.id != kRowsBrick)
            continue;

        const SubEntityLookup s_Found = LookUpSubEntity(s_Brick.root, nullptr, kRowsProvider);
        EntityClassCheck s_Check {};
        uint32_t s_Code = s_Found.entity ? 0 : s_Found.faultCode;

        if (s_Found.entity)
            s_Code = CheckEntityClass(s_Found.entity, kRowsClass, &s_Check);

        if (s_Code) {
            m_Report(kStep, FaultText(s_Code));
            return nullptr;
        }

        if (!s_Check.matches) {
            m_Report(kStep, s_Found.entity ? "their entity is of another class" : "their entity is not there");
            return nullptr;
        }

        return s_Found.entity;
    }
}

std::optional<std::array<int8_t, 7>> TellReads::RowBytes() {
    if (!m_RowsSearched) {
        m_RowsSearched = true;
        m_Rows = FindRows();
    }

    if (!m_Rows)
        return std::nullopt;

    // An entity pointer is to the object's m_pEntityType, one pointer past its start.
    const uintptr_t s_Object = reinterpret_cast<uintptr_t>(m_Rows) - sizeof(void*);
    std::array<int8_t, 7> s_Bytes {};

    if (const uint32_t s_Code = ReadEngineBytes(s_Object + kRowsOffset, s_Bytes.data(), s_Bytes.size())) {
        m_Report("reading the camera's rows", FaultText(s_Code));
        return std::nullopt;
    }

    return s_Bytes;
}
